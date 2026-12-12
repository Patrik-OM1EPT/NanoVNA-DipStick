/*
 * Dude Tested UI drawing layer, see dt_gfx.h
 * GPL v3 or later, same as NanoVNA-D.
 */
#include <string.h>
#include "dt_gfx.h"

#define DT_MAX_PRIMS   150
#define DT_MAX_POINTS  1200                     // Smith chart: grid circles plus a 101-point trace
#define DT_TEXT_POOL  2048

enum { P_RECT, P_TEXT, P_POLY, P_LINE, P_HDASH, P_VDASH, P_BITS };

typedef struct {
  uint8_t  type;
  uint8_t  a, b;               // dash on/off, line thickness
  dt_color_t c;
  int16_t  x, y, w, h;         // bounding box (rect / dash) or text origin
  union {
    struct { const dt_font_t *f; const char *s; } t;
    struct { uint16_t first, n; } p;
    struct { const uint8_t *b; uint8_t n, stride; } m;   // 1-bit image; a = scale
  } u;
} dt_prim_t;

// Display list storage lives in caller-provided memory (on the H4 it borrows the
// classic graph's point cache, so it costs no RAM of its own)
static dt_prim_t *prims;
static int16_t   *points;
static char      *text_pool;
static int        max_prims, max_points, max_text;
static int        n_prims, n_points, n_text, overflow;

void dt_gfx_set_memory(void *mem, uint32_t size) {
  uint8_t *m = (uint8_t *)mem;
  uint32_t pr = DT_MAX_PRIMS * sizeof(dt_prim_t), pt = DT_MAX_POINTS * sizeof(int16_t);
  if (size < pr + pt + 256) { prims = NULL; return; }
  prims  = (dt_prim_t *)m;                  max_prims = DT_MAX_PRIMS;
  points = (int16_t *)(m + pr);             max_points = DT_MAX_POINTS;
  text_pool = (char *)(m + pr + pt);
  max_text = size - pr - pt;
  if (max_text > DT_TEXT_POOL) max_text = DT_TEXT_POOL;
}
static dt_color_t bg_color;

static dt_prim_t *add(uint8_t type, dt_color_t c) {
  if (!prims || n_prims >= max_prims) { overflow = 1; return NULL; }
  dt_prim_t *p = &prims[n_prims++];
  p->type = type;
  p->c = c;
  return p;
}

void dt_gfx_begin(dt_color_t background) {
  n_prims = n_points = n_text = overflow = 0;
  bg_color = background;
}

int dt_gfx_prim_count(void) { return n_prims; }
int dt_gfx_overflow(void)   { return overflow; }

const char *dt_strdup(const char *s) {
  int len = strlen(s) + 1;
  if (!prims || n_text + len > max_text) { overflow = 1; return ""; }
  char *d = &text_pool[n_text];
  memcpy(d, s, len);
  n_text += len;
  return d;
}

// Everything below is stored in real pixels. At one to one DT_PX() changes nothing.
#define DT_THICK(t) (((t) * DT_SCALE2 + 1) >> 1)   // line thickness: 1 -> 2 and 2 -> 3 at one and a half
#define DT_HAIR     ((DT_SCALE2 + 1) >> 1)         // thinnest line that still looks even

static void rect_px(int x, int y, int w, int h, dt_color_t c) {
  if (w <= 0 || h <= 0) return;
  dt_prim_t *p = add(P_RECT, c);
  if (!p) return;
  p->x = x; p->y = y; p->w = w; p->h = h;
}

void dt_rect(int x, int y, int w, int h, dt_color_t c) {
  if (w <= 0 || h <= 0) return;
  // Edges, not sizes, are scaled: boxes that touch on the layout grid still touch on the screen
  int x0 = DT_PX(x), y0 = DT_PX(y), dw = DT_PX(x + w) - x0, dh = DT_PX(y + h) - y0;
  if (dw < DT_HAIR) dw = DT_HAIR;
  if (dh < DT_HAIR) dh = DT_HAIR;
  rect_px(x0, y0, dw, dh, c);
}

void dt_frame(int x, int y, int w, int h, int t, dt_color_t c) {
  int x0 = DT_PX(x), y0 = DT_PX(y), x1 = DT_PX(x + w), y1 = DT_PX(y + h), d = DT_THICK(t);
  rect_px(x0, y0, x1 - x0, d, c);
  rect_px(x0, y1 - d, x1 - x0, d, c);
  rect_px(x0, y0 + d, d, y1 - y0 - 2 * d, c);
  rect_px(x1 - d, y0 + d, d, y1 - y0 - 2 * d, c);
}

void dt_hline(int x, int y, int w, int t, dt_color_t c) { dt_rect(x, y, w, t, c); }
void dt_vline(int x, int y, int h, int t, dt_color_t c) { dt_rect(x, y, t, h, c); }

void dt_hdash(int x, int y, int w, int t, int on, int off, dt_color_t c) {
  dt_prim_t *p = add(P_HDASH, c);
  if (!p) return;
  p->x = DT_PX(x); p->y = DT_PX(y); p->w = DT_PX(x + w) - p->x; p->h = DT_THICK(t);
  p->a = DT_PX(on) ? DT_PX(on) : 1; p->b = DT_PX(off) ? DT_PX(off) : 1;
}

void dt_vdash(int x, int y, int h, int t, int on, int off, dt_color_t c) {
  dt_prim_t *p = add(P_VDASH, c);
  if (!p) return;
  p->x = DT_PX(x); p->y = DT_PX(y); p->w = DT_THICK(t); p->h = DT_PX(y + h) - p->y;
  p->a = DT_PX(on) ? DT_PX(on) : 1; p->b = DT_PX(off) ? DT_PX(off) : 1;
}

static dt_prim_t *add_points(uint8_t type, const int16_t *xy, int n, dt_color_t c) {
  if (n < 2 || n_points + 2 * n > max_points) { overflow = 1; return NULL; }
  dt_prim_t *p = add(type, c);
  if (!p) return NULL;
  int minx = 32767, miny = 32767, maxx = -32768, maxy = -32768;
  for (int i = 0; i < n; i++) {
    int x = DT_PX(xy[2 * i]), y = DT_PX(xy[2 * i + 1]);
    points[n_points + 2 * i] = x; points[n_points + 2 * i + 1] = y;
    if (x < minx) minx = x;
    if (x > maxx) maxx = x;
    if (y < miny) miny = y;
    if (y > maxy) maxy = y;
  }
  p->u.p.first = n_points; p->u.p.n = n;
  n_points += 2 * n;
  p->x = minx; p->y = miny; p->w = maxx - minx + 1; p->h = maxy - miny + 1;
  return p;
}

void dt_poly(const int16_t *xy, int n, dt_color_t c) { add_points(P_POLY, xy, n, c); }

void dt_bits(int x, int y, const uint8_t *bits, int n, int stride, int scale, dt_color_t c) {
  if (n <= 0 || scale <= 0) return;
  dt_prim_t *p = add(P_BITS, c);
  if (!p) return;
  p->x = DT_PX(x); p->y = DT_PX(y); p->w = p->h = DT_PX(n * scale); p->a = scale;   // a stays in layout pixels
  p->u.m.b = bits; p->u.m.n = n; p->u.m.stride = stride;
}

void dt_polyline(const int16_t *xy, int n, int thick, dt_color_t c) {
  dt_prim_t *p = add_points(P_LINE, xy, n, c);
  if (!p) return;
  thick = DT_THICK(thick);
  p->a = thick;
  p->x -= thick; p->y -= thick; p->w += 2 * thick; p->h += 2 * thick;
}

static const dt_glyph_t *glyph(const dt_font_t *f, uint8_t ch) {
  if (ch < f->first || ch > f->last) ch = '?';
  if (ch < f->first || ch > f->last) return NULL;
  return &f->g[ch - f->first];
}

// Slovak letters come as UTF-8 (two bytes, U+0080 to U+07FF) and live in a companion
// of each font (dt_fonts_sk.c, made by tools/dtfont_sk.py). Single bytes 0x80 and up
// that do not start a UTF-8 pair are the fonts' own symbols (Ohm, middle dot...).
#define DT_SK_N 35                 // the Slovak letters and the micro sign (tools/dtfont_sk.py)
extern const uint16_t dt_sk_codes[DT_SK_N];
const dt_font_t *dt_font_sk(const dt_font_t *f);
uint16_t dt_gfx_sk_missing;     // letters asked for that no font has (the simulator checks it)

// The glyph at *sp, moving *sp past it; *fp becomes the font that holds it
static const dt_glyph_t *next_glyph(const dt_font_t **fp, const char **sp) {
  const uint8_t *s = (const uint8_t *)*sp;
  uint8_t c = *s++;
  if (c >= 0xC2 && c <= 0xDF && (*s & 0xC0) == 0x80) {
    uint16_t u = (uint16_t)(((c & 0x1F) << 6) | (*s++ & 0x3F));
    *sp = (const char *)s;
    const dt_font_t *sk = dt_font_sk(*fp);
    for (int i = 0; sk && i < DT_SK_N; i++)
      if (dt_sk_codes[i] == u) {
        if (!sk->g[i].adv) break;
        *fp = sk;
        return &sk->g[i];
      }
    dt_gfx_sk_missing++;
    return glyph(*fp, '?');
  }
  *sp = (const char *)s;
  return glyph(*fp, c);
}

// The same, for text drawn outside the display list (the LiteVNA's start-up screens, LITEVNA_64/hw.c)
const dt_glyph_t *dt_glyph_next(const dt_font_t **fp, const char **sp) { return next_glyph(fp, sp); }

static int text_width_px(const dt_font_t *f, const char *s) {
  int w = 0;
  while (*s) {
    const dt_font_t *gf = f;
    const dt_glyph_t *g = next_glyph(&gf, &s);
    if (g) w += g->adv;
  }
  return w;
}

// In layout pixels, rounded up, so anything laid out beside the text clears it
int dt_text_width(const dt_font_t *f, const char *s) {
  return (text_width_px(f, s) * 2 + DT_SCALE2 - 1) / DT_SCALE2;
}

void dt_text(int x, int y, const dt_font_t *f, dt_color_t c, int align, const char *s) {
  if (!s || !*s) return;
  int w = text_width_px(f, s);
  x = DT_PX(x);
  if (align == DT_CENTER) x -= w / 2;
  else if (align == DT_RIGHT) x -= w;
  dt_prim_t *p = add(P_TEXT, c);
  if (!p) return;
  // A font's height is in layout pixels; scaled glyphs can round a pixel or two past it
  p->x = x; p->y = DT_PX(y); p->w = w; p->h = DT_SCALE2 == 2 ? f->height : DT_PX(f->height) + 2;
  p->u.t.f = f; p->u.t.s = s;
}

//------------------------------------------------------------------------------
// Rendering
//------------------------------------------------------------------------------
static uint16_t *band;          // current band buffer
static int band_y, band_h;

#define SWAP16(v) ((uint16_t)(((v) >> 8) | ((v) << 8)))

static inline void put(int x, int y, dt_color_t c) {
  if ((unsigned)x >= DT_DW) return;
  y -= band_y;
  if ((unsigned)y >= (unsigned)band_h) return;
  band[y * DT_DW + x] = SWAP16(c);
}

static void fill(int x, int y, int w, int h, dt_color_t c) {
  int x1 = x + w, y1 = y + h;
  if (x < 0) x = 0;
  if (x1 > DT_DW) x1 = DT_DW;
  if (y < band_y) y = band_y;
  if (y1 > band_y + band_h) y1 = band_y + band_h;
  uint16_t v = SWAP16(c);
  for (; y < y1; y++) {
    uint16_t *row = &band[(y - band_y) * DT_DW];
    for (int i = x; i < x1; i++) row[i] = v;
  }
}

// Blend color c over the band pixel with alpha a (0..15)
static inline void blend(int x, int y, dt_color_t c, int a) {
  if (a <= 0 || (unsigned)x >= DT_DW) return;
  y -= band_y;
  if ((unsigned)y >= (unsigned)band_h) return;
  uint16_t *d = &band[y * DT_DW + x];
  if (a >= 15) { *d = SWAP16(c); return; }
  uint16_t b = SWAP16(*d);
  int br = b >> 11, bg = (b >> 5) & 63, bb = b & 31;
  int fr = c >> 11, fg = (c >> 5) & 63, fb = c & 31;
  int r = (fr * a + br * (15 - a) + 7) / 15;
  int g = (fg * a + bg * (15 - a) + 7) / 15;
  int bl = (fb * a + bb * (15 - a) + 7) / 15;
  *d = SWAP16((uint16_t)((r << 11) | (g << 5) | bl));
}

static void draw_glyph(int gx, int gy, const dt_font_t *f, const dt_glyph_t *g, dt_color_t c) {
  int w = g->w, h = g->h;
  if (w == 0 || h == 0) return;
  int r0 = band_y - gy, r1 = band_y + band_h - gy;    // rows inside this band
  if (r0 < 0) r0 = 0;
  if (r1 > h) r1 = h;
  if (r0 >= r1) return;
  const uint8_t *d = f->bits + g->off;
  if (!f->rle) {
    for (int r = r0; r < r1; r++)
      for (int col = 0; col < w; col++) {
        int i = r * w + col;
        int a = (i & 1) ? (d[i >> 1] & 15) : (d[i >> 1] >> 4);
        if (a) blend(gx + col, gy + r, c, a);
      }
    return;
  }
  // Run-length: byte = value << 4 | (run - 1); decode from the start, skip rows above the band
  int pos = 0, end = r1 * w, start = r0 * w;
  while (pos < end) {
    uint8_t v = *d++;
    int a = v >> 4, n = (v & 15) + 1;
    if (a && pos + n > start) {
      for (int k = 0; k < n; k++) {
        int i = pos + k;
        if (i < start || i >= end) continue;
        blend(gx + i % w, gy + i / w, c, a);
      }
    }
    pos += n;
  }
}

static void draw_text(const dt_prim_t *p) {
  int x = p->x;
  for (const char *s = p->u.t.s; *s;) {
    const dt_font_t *f = p->u.t.f;
    const dt_glyph_t *g = next_glyph(&f, &s);
    if (!g) continue;
    draw_glyph(x + g->xo, p->y + g->yo, f, g, p->c);
    x += g->adv;
  }
}

// Even-odd scanline fill, sampling each row at its center
static void draw_poly(const dt_prim_t *p) {
  const int16_t *xy = &points[p->u.p.first];
  int n = p->u.p.n;
  int ya = p->y > band_y ? p->y : band_y;
  int yb = p->y + p->h < band_y + band_h ? p->y + p->h : band_y + band_h;
  for (int y = ya; y < yb; y++) {
    float sy = y + 0.5f, xs[16];
    int k = 0;
    for (int i = 0; i < n && k < 16; i++) {
      float x0 = xy[2 * i], y0 = xy[2 * i + 1];
      float x1 = xy[2 * ((i + 1) % n)], y1 = xy[2 * ((i + 1) % n) + 1];
      if ((y0 <= sy && y1 > sy) || (y1 <= sy && y0 > sy))
        xs[k++] = x0 + (sy - y0) * (x1 - x0) / (y1 - y0);
    }
    for (int i = 1; i < k; i++)                         // sort (k is tiny)
      for (int j = i; j > 0 && xs[j] < xs[j - 1]; j--) { float t = xs[j]; xs[j] = xs[j - 1]; xs[j - 1] = t; }
    for (int i = 0; i + 1 < k; i += 2) {
      int xa = (int)(xs[i] + 0.5f), xb = (int)(xs[i + 1] + 0.5f);
      fill(xa, y, xb - xa, 1, p->c);
    }
  }
}

// Thick line: step along the major axis, square brush
static void draw_line(const dt_prim_t *p) {
  const int16_t *xy = &points[p->u.p.first];
  int t = p->a, h0 = t / 2;
  for (int i = 0; i + 1 < p->u.p.n; i++) {
    int x0 = xy[2 * i], y0 = xy[2 * i + 1], x1 = xy[2 * i + 2], y1 = xy[2 * i + 3];
    int ymin = (y0 < y1 ? y0 : y1) - t, ymax = (y0 > y1 ? y0 : y1) + t;
    if (ymax < band_y || ymin >= band_y + band_h) continue;
    int dx = x1 - x0, dy = y1 - y0;
    int steps = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy);
    if (steps == 0) steps = 1;
    for (int s = 0; s <= steps; s++) {
      int x = x0 + (dx * s + (dx >= 0 ? steps / 2 : -steps / 2)) / steps;
      int y = y0 + (dy * s + (dy >= 0 ? steps / 2 : -steps / 2)) / steps;
      fill(x - h0, y - h0, t, t, p->c);
    }
  }
}

static void draw_dash(const dt_prim_t *p) {
  int period = p->a + p->b;
  if (p->type == P_HDASH) {
    for (int x = 0; x < p->w; x++)
      if (x % period < p->a) fill(p->x + x, p->y, 1, p->h, p->c);
  } else {
    int ya = p->y > band_y ? p->y : band_y;
    int yb = p->y + p->h < band_y + band_h ? p->y + p->h : band_y + band_h;
    for (int y = ya; y < yb; y++)
      if ((y - p->y) % period < p->a) fill(p->x, y, p->w, 1, p->c);
  }
}

// 1-bit image: runs of set modules in the rows that cross this band
static void draw_bits(const dt_prim_t *p) {
  int s = p->a, n = p->u.m.n;
  for (int r = 0; r < n; r++) {
    int y = p->y + DT_PX(r * s), sy = DT_PX((r + 1) * s) - DT_PX(r * s);
    if (y >= band_y + band_h || y + sy <= band_y) continue;
    const uint8_t *row = p->u.m.b + r * p->u.m.stride;
    for (int c = 0; c < n;) {
      if (!(row[c >> 3] & (0x80 >> (c & 7)))) { c++; continue; }
      int e = c;
      while (e < n && (row[e >> 3] & (0x80 >> (e & 7)))) e++;
      fill(p->x + DT_PX(c * s), y, DT_PX(e * s) - DT_PX(c * s), sy, p->c);
      c = e;
    }
  }
}

void dt_gfx_render(int y0, int y1, uint16_t *buf, int buf_pixels, dt_flush_t flush) {
  int bh = buf_pixels / DT_DW;
  if (bh < 1 || !prims) return;
  if (y0 < 0) y0 = 0;
  if (y1 > DT_H) y1 = DT_H;
  y0 = DT_PX(y0); y1 = DT_PX(y1);
  band = buf;
  for (band_y = y0; band_y < y1; band_y += bh) {
    band_h = (band_y + bh <= y1) ? bh : y1 - band_y;
    fill(0, band_y, DT_DW, band_h, bg_color);
    for (int i = 0; i < n_prims; i++) {
      const dt_prim_t *p = &prims[i];
      if (p->y >= band_y + band_h || p->y + p->h <= band_y) continue;   // not in this band
      switch (p->type) {
        case P_RECT:  fill(p->x, p->y, p->w, p->h, p->c); break;
        case P_TEXT:  draw_text(p); break;
        case P_POLY:  draw_poly(p); break;
        case P_LINE:  draw_line(p); break;
        case P_HDASH:
        case P_VDASH: draw_dash(p); break;
        case P_BITS:  draw_bits(p); break;
      }
    }
    flush(band_y, band_h, buf);
  }
}
