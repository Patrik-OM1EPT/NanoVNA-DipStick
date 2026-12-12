/*
 * LiteVNA 64 tools, under Advanced: they answer "what do I change?" for things other
 * than a whole antenna. Included by dt_ui.c in the LiteVNA build only (DT_LITEVNA).
 *
 *   Matching      the L-network (a coil and a capacitor, and their values) that brings an
 *                 antenna to 1:1 at one frequency, drawn as a picture
 *   Stub          how long to cut a quarter- or half-wave piece of coax, then measures the
 *                 piece and says how much more to cut
 *   Choke test    a common-mode choke's impedance across HF, rated per band
 *   Dip meter     a coupling loop on PORT 1 finds the resonance of a trap or tuned circuit
 *   Coil / cap    a coil's L or a capacitor's C at one frequency
 *
 * Every tool runs live: the main loop keeps sweeping what the tool set up, and each finished
 * sweep updates the screen. dt_screens.c draws them all with build_tool().
 *
 * GPL v3 or later, same as NanoVNA-D.
 */
enum { T_MATCH, T_STUB, T_CHOKE, T_DIP, T_LC, T_S21, T_COUNT };

#define DT_2PI 6.2831853f

static struct {
  uint8_t tool;              // the tool on screen
  uint8_t have;              // a reading since the last change
  uint8_t kp;                // the frequency keypad was opened from a tool
  int8_t slot;               // calibration in use, -1 none
  freq_t f[T_COUNT];         // the frequency each tool works at (Matching, Stub, Coil / cap)
  // Matching, Coil / cap: one frequency, averaged
  float r, x;
  uint8_t sol;               // L-network shown, of those that work
  // Stub
  uint8_t s_type;            // DT_STUB_*
  float s_fr;                // where the piece resonates now (0: not found)
  int8_t s_edge;             // -1: below the sweep, 1: above it, 0: found inside
  // Choke, dip meter: one value per chart sample
  float v[DT_CHART_MAX];
  uint8_t n;
  int16_t mk; uint8_t mk_set;
  // Dip meter
  uint8_t d_range, d_zoom;
  freq_t d_lo, d_hi, d_f;    // sweep, dip
  float d_depth, d_q;
  // Filter / Loss (port 2): the range, as the dip meter's
  uint8_t p_range, p_zoom, p_busy, p_save_bad, p_picked;
  freq_t p_lo, p_hi;
} TL;

static const freq_t dt_lc_presets[] = {1000000, 1800000, 3500000, 7000000, 10100000, 14000000, 21000000, 28000000, 50000000, 144000000};
#define DT_LC_PRESETS ((int)(sizeof dt_lc_presets / sizeof dt_lc_presets[0]))

//------------------------------------------------------------------------------
// Numbers
//------------------------------------------------------------------------------
// 3 significant digits, as "1.23", "12.3" or "123"
static char *dt_fmt3(char *p, float v) {
  return dt_fmt_fixed(p, v, v < 9.995f ? 2 : v < 99.95f ? 1 : 0);
}
// A coil in henries: "1.20 µH" / "330 nH"
static char *dt_fmt_l(char *p, float h) {
  if (h < 1e-6f) { p = dt_fmt3(p, h * 1e9f); return dt_cat(p, " nH"); }
  if (h < 1e-3f) { p = dt_fmt3(p, h * 1e6f); return dt_cat(p, " " DT_UMICRO "H"); }
  p = dt_fmt3(p, h * 1e3f); return dt_cat(p, " mH");
}
// A capacitor in farads: "245 pF" / "1.50 nF" / "2.20 µF"
static char *dt_fmt_c(char *p, float c) {
  if (c < 1e-9f) { p = dt_fmt3(p, c * 1e12f); return dt_cat(p, " pF"); }
  if (c < 1e-6f) { p = dt_fmt3(p, c * 1e9f);  return dt_cat(p, " nF"); }
  p = dt_fmt3(p, c * 1e6f); return dt_cat(p, " " DT_UMICRO "F");
}
// An impedance size: "450 Ω", "3.4 kΩ"
static char *dt_fmt_ohm(char *p, float z) {
  if (z < 999.5f) { p = dt_fmt_fixed(p, z, z < 9.95f ? 1 : 0); return dt_cat(p, " " OHM); }
  p = dt_fmt_fixed(p, z / 1000, z < 9950 ? 1 : 0); return dt_cat(p, " k" OHM);
}
// R + jX
static char *dt_fmt_z(char *p, float r, float x) {
  p = dt_fmt_fixed(p, r, r < 99.95f ? 1 : 0);
  p = dt_cat(p, x < 0 ? " " MINUS " j" : " + j");
  p = dt_fmt_fixed(p, x < 0 ? -x : x, (x < 0 ? -x : x) < 99.95f ? 1 : 0);
  return dt_cat(p, " " OHM);
}
// A length to cut, in the Cable Check units: the number (for the big digits) and its unit
static const char *dt_fmt_cut(char *p, float m) {
  if (DT_CFG_FLAGS & DT_FLAG_METRES) {
    if (m < 0.995f) { dt_fmt_fixed(p, m * 100, 1); return "cm"; }
    dt_fmt_fixed(p, m, 2); return "m";
  }
  float in = m * 39.3701f;
  if (in < 99.95f) { dt_fmt_fixed(p, in, 1); return "in"; }
  dt_fmt_fixed(p, in / 12, 2); return "ft";
}
static char *dt_fmt_cut_text(char *p, float m) {
  char n[16];
  const char *u = dt_fmt_cut(n, m);
  p = dt_cat(p, n); p = dt_cat(p, " "); return dt_cat(p, u);
}

//------------------------------------------------------------------------------
// Matching: L-networks from the antenna's R + jX to the reference (50 or 75 ohm).
// Two layouts: the part to ground across the antenna (works when the antenna's conductance
// is low enough), or across the radio (when its resistance is below the reference).
// Each has two signs, so up to four; a low-pass one (coil in line, capacitor to ground)
// comes first, as it also cuts harmonics.
//------------------------------------------------------------------------------
typedef struct { uint8_t sch, ser_kind, sh_kind; float ser, sh; } dt_lnet_t;   // ser, sh: henries or farads

static void dt_lnet_part(float xs, float bs, float w, dt_lnet_t *n) {
  n->ser_kind = n->sh_kind = 0; n->ser = n->sh = 0;
  if (xs > 0.5f)        { n->ser_kind = 1; n->ser = xs / w; }
  else if (xs < -0.5f)  { n->ser_kind = 2; n->ser = -1 / (w * xs); }
  if (bs > 1e-5f)       { n->sh_kind = 2; n->sh = bs / w; }
  else if (bs < -1e-5f) { n->sh_kind = 1; n->sh = -1 / (w * bs); }
}

static int dt_lnets(float rl, float xl, float r0, freq_t f, dt_lnet_t out[4]) {
  int n = 0;
  float w = DT_2PI * f, d = rl * rl + xl * xl;
  if (rl < 0.1f || d < 1e-6f) return 0;
  float gl = rl / d, bl = -xl / d;
  float disc = gl / r0 - gl * gl;                  // part to ground across the antenna
  if (disc >= 0)
    for (int k = 0; k < 2; k++) {
      float s = k ? -sqrtf(disc) : sqrtf(disc);
      if (k && s > -1e-9f) break;                  // the same one twice
      dt_lnet_t *o = &out[n++];
      o->sch = 1;
      dt_lnet_part(s / (gl * gl + s * s), s - bl, w, o);
    }
  disc = rl * (r0 - rl);                           // part to ground across the radio
  if (disc >= 0)
    for (int k = 0; k < 2; k++) {
      float s = k ? -sqrtf(disc) : sqrtf(disc);
      if (k && s > -1e-9f) break;
      dt_lnet_t *o = &out[n++];
      o->sch = 2;
      dt_lnet_part(s - xl, s / (rl * rl + s * s), w, o);
    }
  // low-pass first, then the rest as found
  for (int i = 1; i < n; i++) {
    bool lp = (out[i].ser_kind != 2) && (out[i].sh_kind != 1);
    bool lp0 = (out[0].ser_kind != 2) && (out[0].sh_kind != 1);
    if (lp && !lp0) { dt_lnet_t t = out[0]; out[0] = out[i]; out[i] = t; }
  }
  return n;
}

//------------------------------------------------------------------------------
// Stub: 1/4 or 1/2 wave of coax, far end open or shorted. At its frequency the piece reads
// as a short (1/4 open, 1/2 shorted) or as an open (1/4 shorted, 1/2 open).
//------------------------------------------------------------------------------
enum { DT_STUB_Q_OPEN, DT_STUB_Q_SHORT, DT_STUB_H_OPEN, DT_STUB_H_SHORT, DT_STUB_TYPES };
static int dt_stub_quarters(void) { return TL.s_type >= DT_STUB_H_OPEN ? 2 : 1; }
static bool dt_stub_low_z(void) { return TL.s_type == DT_STUB_Q_OPEN || TL.s_type == DT_STUB_H_SHORT; }
static float dt_stub_vf(void) { return dt_vf_on() ? dt_vf_hh() / 100.0f : dt_coax[DT_COAX_IDX].vf; }
static float dt_stub_len(freq_t f) { return f ? dt_stub_quarters() * DT_C_MPS * dt_stub_vf() / (4.0f * f) : 0; }

static void dt_stub_window(freq_t f, freq_t *lo, freq_t *hi) {
  *lo = (freq_t)(f * 0.6f); *hi = (freq_t)(f * 1.4f);
  if (*lo < FREQUENCY_MIN) *lo = FREQUENCY_MIN;
  if (*hi > FREQUENCY_MAX) *hi = FREQUENCY_MAX;
}

// Where |Z| is lowest (or highest), between sweep points by a parabola through log |Z|
static void dt_stub_find(void) {
  int n = sweep_points, best = -1;
  float bv = 0, lz[SWEEP_POINTS_MAX];
  bool low = dt_stub_low_z();
  for (int i = 0; i < n; i++) {
    float gr, gi, r, x;
    dt_point(i, &gr, &gi, &r, &x);
    float z = sqrtf(r * r + x * x);
    lz[i] = logf(z > 1e-3f ? z : 1e-3f);
    if (best < 0 || (low ? lz[i] < bv : lz[i] > bv)) { bv = lz[i]; best = i; }
  }
  TL.s_fr = 0; TL.s_edge = 0;
  if (best <= 0) { TL.s_edge = -1; return; }
  if (best >= n - 1) { TL.s_edge = 1; return; }
  float a = lz[best - 1], b = lz[best], c = lz[best + 1], den = a - 2 * b + c, off = 0;
  if (den != 0) off = 0.5f * (a - c) / den;
  if (off < -0.5f) off = -0.5f;
  if (off > 0.5f) off = 0.5f;
  float step = (float)(frequency1 - frequency0) / (n - 1);
  TL.s_fr = frequency0 + (best + off) * step;
}

//------------------------------------------------------------------------------
// Choke: |Z| across HF, wired from PORT 1's centre pin to its shell
//------------------------------------------------------------------------------
#define DT_CHOKE_LO   1800000
#define DT_CHOKE_HI  30000000
#define DT_CHOKE_MAX  10000.0f                    // past this, a one-port reading can't tell
static float dt_choke_z_at(freq_t f) {
  float s, r, x;
  dt_at_freq(f, &s, &r, &x);
  float z = sqrtf(r * r + x * x);
  return z < DT_CHOKE_MAX ? z : DT_CHOKE_MAX;      // also an open's infinity (or NaN)
}

//------------------------------------------------------------------------------
// Dip meter: a loop on PORT 1 near a tuned circuit. At its resonance the circuit takes a
// little energy from the loop, so the reflection dips by a fraction of a dB to a few dB.
// The slow change of the loop's own reading is taken away: each point against the mean
// of the points a little further out on both sides.
//------------------------------------------------------------------------------
#define DT_DIP_K 20                               // points out on each side for the baseline
static void dt_dip_find(void) {
  int n = sweep_points;
  float db[SWEEP_POINTS_MAX], dev[SWEEP_POINTS_MAX];
  for (int i = 0; i < n; i++) {
    float g = sqrtf(measured[0][i][0] * measured[0][i][0] + measured[0][i][1] * measured[0][i][1]);
    db[i] = 20.0f * log10f(g > 1e-4f ? g : 1e-4f);
  }
  int best = -1;
  for (int i = 0; i < n; i++) {
    float sum = 0; int k = 0;
    for (int j = i - DT_DIP_K; j <= i - DT_DIP_K / 2; j++) if (j >= 0) { sum += db[j]; k++; }
    for (int j = i + DT_DIP_K / 2; j <= i + DT_DIP_K; j++) if (j < n) { sum += db[j]; k++; }
    dev[i] = k ? db[i] - sum / k : 0;
    if (best < 0 || dev[i] < dev[best]) best = i;
  }
  // the chart: the lowest point of each sample's share, so a narrow dip still shows
  TL.n = n < DT_CHART_MAX ? n : DT_CHART_MAX;
  for (int c = 0; c < TL.n; c++) {
    int a = c * n / TL.n, b = (c + 1) * n / TL.n;
    float m = dev[a];
    for (int j = a + 1; j < b; j++) if (dev[j] < m) m = dev[j];
    TL.v[c] = m;
  }
  TL.d_depth = best >= 0 ? -dev[best] : 0;
  TL.d_f = 0; TL.d_q = 0;
  if (best < 0 || TL.d_depth < 0.2f) return;      // under 0.2 dB: noise
  float step = (float)(frequency1 - frequency0) / (n - 1);
  TL.d_f = getFrequency(best);
  // Q from the width at half the depth
  int l = best, r = best;
  while (l > 0 && dev[l] < dev[best] / 2) l--;
  while (r < n - 1 && dev[r] < dev[best] / 2) r++;
  float wdt = (r - l) * step;
  if (l > 0 && r < n - 1 && wdt > 0) TL.d_q = TL.d_f / wdt;
  if (!TL.mk_set) TL.mk = (int16_t)(best * TL.n / n);
}

//------------------------------------------------------------------------------
// Setting up the sweep each tool needs
//------------------------------------------------------------------------------
// A sweep from lo to hi on the calibration that covers it (or covers f, the sweep then kept
// inside it); with none, the raw reading
static void dt_tool_range(freq_t lo, freq_t hi, freq_t f, uint16_t points) {
  int slot = dt_cal_slot_for(lo, hi);
  if (slot < 0 && f) {
    slot = dt_cal_slot_for(f, f);
    if (slot >= 0) {
      const properties_t *p = get_properties(slot);
      if (lo < p->_cal_frequency0) lo = p->_cal_frequency0;
      if (hi > p->_cal_frequency1) hi = p->_cal_frequency1;
    }
  }
  if (slot >= 0) load_properties(slot);
  else cal_status &= ~CALSTAT_APPLY;
  TL.slot = (int8_t)slot;
  set_sweep_points(points);
  set_sweep_frequency(ST_START, lo);
  set_sweep_frequency(ST_STOP, hi);
}

static void dt_dip_range(void) {
  if (!TL.d_zoom) { TL.d_lo = dt_cal_ranges[TL.d_range].lo; TL.d_hi = dt_cal_ranges[TL.d_range].hi; }
  dt_tool_range(TL.d_lo, TL.d_hi, 0, SWEEP_POINTS_MAX);
}

// Filter / Loss: a calibration range, or a zoom into it
static void dt_s21_range(void) {
  if (!TL.p_picked) {                              // first time: the first range with a calibration
    TL.p_picked = 1;
    for (int i = 0; i < DT_CAL_PRESETS; i++) if (dt_cal_slot_for(dt_cal_ranges[i].lo, dt_cal_ranges[i].hi) >= 0) { TL.p_range = (uint8_t)i; break; }
  }
  if (!TL.p_zoom) { TL.p_lo = dt_cal_ranges[TL.p_range].lo; TL.p_hi = dt_cal_ranges[TL.p_range].hi; }
  dt_tool_range(TL.p_lo, TL.p_hi, 0, SWEEP_POINTS_MAX);
}
// The sweep measures port 2 only while this tool is on screen
static bool dt_want_s21(void) { return U.view == V_TOOL && TL.tool == T_S21; }
static float dt_s21_db(const float *v) {
  float p = v[0] * v[0] + v[1] * v[1];
  return p > 1e-10f ? 10.0f * log10f(p) : -100.0f;
}

static void dt_tool_apply(void) {
  TL.have = 0; TL.n = 0; TL.mk_set = 0; TL.mk = -1;
  dt_enter();
  switch (TL.tool) {
    case T_MATCH: case T_LC:
      dt_tune_reset();
      TL.slot = (int8_t)dt_tune_set(TL.f[TL.tool]);
      break;
    case T_STUB: {
      freq_t lo, hi;
      dt_stub_window(TL.f[T_STUB], &lo, &hi);
      dt_tool_range(lo, hi, TL.f[T_STUB], SWEEP_POINTS_MAX);
      break;
    }
    case T_CHOKE: dt_tool_range(DT_CHOKE_LO, DT_CHOKE_HI, 0, DT_CHART_MAX); break;
    case T_DIP:   dt_dip_range(); break;
    case T_S21:   dt_s21_range(); break;
  }
  U.dirty = true;
}

// A finished sweep
static void dt_tool_swept(void) {
  switch (TL.tool) {
    case T_MATCH: case T_LC: { float s; dt_tune_read(&s, &TL.r, &TL.x); break; }
    case T_STUB: if (TL.slot >= 0) dt_stub_find(); break;
    case T_CHOKE:
      TL.n = sweep_points < DT_CHART_MAX ? sweep_points : DT_CHART_MAX;
      for (int i = 0; i < TL.n; i++) {
        float gr, gi, r, x;
        dt_point(i * (sweep_points - 1) / (TL.n - 1), &gr, &gi, &r, &x);
        float z = sqrtf(r * r + x * x);
        TL.v[i] = z < DT_CHOKE_MAX ? z : DT_CHOKE_MAX;
      }
      if (!TL.mk_set) {                            // the marker on the lowest reading in the HF bands
        float lo = INFINITY;
        for (int i = 0; i < TL.n; i++) {
          freq_t f = getFrequency(i * (sweep_points - 1) / (TL.n - 1));
          for (int b = DT_BAND_HF_FIRST; b < DT_BAND_VU_FIRST; b++)
            if (f >= dt_band_lo(b) && f <= dt_band_hi(b) && TL.v[i] < lo) { lo = TL.v[i]; TL.mk = (int16_t)i; }
        }
      }
      break;
    case T_DIP: dt_dip_find(); break;
    case T_S21: {
      TL.n = sweep_points < DT_CHART_MAX ? sweep_points : DT_CHART_MAX;
      for (int i = 0; i < TL.n; i++) TL.v[i] = dt_s21_db(measured[1][i * (sweep_points - 1) / (TL.n - 1)]);
      int best = 0, mid = TL.n / 2;               // the marker on the least loss; flat (a cable): the middle
      for (int i = 1; i < TL.n; i++) if (TL.v[i] > TL.v[best]) best = i;
      if (TL.v[best] - TL.v[mid] < 0.05f) best = mid;
      if (!TL.mk_set) TL.mk = (int16_t)best;
      break;
    }
  }
  TL.have = 1;
}

static void dt_tool_open(int tool) {
  TL.tool = (uint8_t)tool;
  if (!TL.f[T_MATCH]) TL.f[T_MATCH] = 14200000;
  if (!TL.f[T_STUB]) TL.f[T_STUB] = 14200000;
  if (!TL.f[T_LC]) TL.f[T_LC] = 7000000;
  if (tool == T_MATCH && dt_band >= 0)             // the Antenna Check target
    TL.f[T_MATCH] = dt_target_freq ? dt_target_freq : dt_band_center(dt_band);
  TL.sol = 0;
  TL.d_zoom = 0; TL.p_zoom = 0; TL.p_save_bad = 0;
  dt_go(V_TOOL, 0);
  dt_tool_apply();
}

// Back to a full sweep: the band in use, or the first calibration (as Tune Mode does)
static void dt_tool_leave(void) { dt_tune_leave(); }

//------------------------------------------------------------------------------
// The screen
//------------------------------------------------------------------------------
static void dt_trow(const char *label, const char *value, uint8_t color) {
  dt_tool_model_t *t = &M.tl;
  if (t->n_rows >= DT_TOOL_ROWS) return;
  t->rows[t->n_rows].label = label; t->rows[t->n_rows].value = value; t->rows[t->n_rows].color = color;
  t->n_rows++;
}

static const char *dt_tool_title(int tool) {
  static const char *const t[2][T_COUNT] = {{"MATCHING", "CUT A STUB", "CHOKE TEST", "DIP METER", "COIL / CAPACITOR", "FILTER / LOSS"},
                                            {"PRISPÔSOBENIE", "REZANIE ÚSEKU", "TEST TLMIVKY", "DIPMETER", "CIEVKA / KONDENZÁTOR", "FILTER / ÚTLM"}};
  return t[dt_lang][tool];
}

static void dt_model_match(void) {
  dt_tool_model_t *t = &M.tl;
  static char fq[20], zt[32], sw[8], ser[32], sh[32], lbl[40], sol[24];
  dt_fmt_freq(fq, TL.f[T_MATCH]);
  char *p = dt_cat(lbl, TR("SWR NOW AT ", "SWR TERAZ NA ")); dt_cat(p, fq);
  t->card_label = lbl;
  dt_set_keys(TR("FREQ", "FREKV."), TR("OTHER", "INÉ"), "MENU", NULL);
  if (TL.slot < 0) {
    t->card_text = TR("Calibrate first", "Najprv kalibrujte"); t->card_color = DT_TC_WARN;
    t->card_sub = TR("No calibration covers this frequency.", "Táto frekvencia nemá kalibráciu.");
    dt_trow(TR("FREQUENCY", "FREKVENCIA"), fq, DT_TC_ACCENT);
    t->note = TR("Calibrate the range with this frequency (Calibrate in the main menu), or press FREQ for another one.",
                 "Kalibrujte rozsah s touto frekvenciou (Kalibrácia v hlavnom menu) alebo stlačte FREKV. pre inú.");
    return;
  }
  if (!TL.have) { t->card_text = TR("Measuring...", "Meriam..."); t->card_color = DT_TC_MUTED; dt_trow(TR("FREQUENCY", "FREKVENCIA"), fq, DT_TC_ACCENT); return; }
  float r0 = dt_port_z(), d = (TL.r + r0) * (TL.r + r0) + TL.x * TL.x;
  float gr = ((TL.r - r0) * (TL.r + r0) + TL.x * TL.x) / d, gi = 2 * TL.x * r0 / d, g = sqrtf(gr * gr + gi * gi);
  float s = g < 0.999f ? (1 + g) / (1 - g) : 999;
  dt_fmt_z(zt, TL.r, TL.x);
  dt_trow(TR("ANTENNA NOW", "ANTÉNA TERAZ"), zt, DT_TC_TEXT);
  dt_trow(TR("FREQUENCY", "FREKVENCIA"), fq, DT_TC_ACCENT);
  if (s < 9.995f) dt_fmt_fixed(sw, s, 2); else strcpy(sw, "HI");
  t->card_value = sw; t->card_color = DT_TC_STRONG;
  if (g > 0.97f || TL.r < 0.5f) {
    t->card_value = NULL;
    t->card_text = TR("Can't match", "Nedá sa"); t->card_color = DT_TC_WARN;
    t->card_sub = TR("Nothing connected, or a short?", "Nič nepripojené alebo skrat?");
    t->note = TR("The reading is all reflection: check the antenna, coax and connector, then try again.",
                 "Takmer všetko sa odráža: skontrolujte anténu, kábel a konektor a skúste znova.");
    return;
  }
  if (s <= 1.1f) {
    t->verdict = TR("MATCHED", "SEDÍ"); t->verdict_color = DT_TC_GOOD;
    t->verdict_sub = TR("nothing to add", "netreba nič");
    t->note = TR("SWR is 1.1 or better here already: no matching parts needed.",
                 "SWR je tu už 1.1 alebo lepšie: prispôsobenie netreba.");
    return;
  }
  dt_lnet_t nets[4];
  int n = dt_lnets(TL.r, TL.x, r0, TL.f[T_MATCH], nets);
  if (!n) { t->verdict = TR("NO MATCH", "NEDÁ SA"); t->verdict_color = DT_TC_WARN; return; }
  if (TL.sol >= n) TL.sol = 0;
  const dt_lnet_t *o = &nets[TL.sol];
  int parts = (o->ser_kind != 0) + (o->sh_kind != 0);
  t->verdict = parts == 1 ? TR("ADD 1 PART", "1 DIEL") : TR("ADD 2 PARTS", "2 DIELY"); t->verdict_color = DT_TC_ACCENT;
  p = dt_cat(sol, TR("option ", "možnosť ")); p = dt_fmt_uint(p, TL.sol + 1); p = dt_cat(p, TR(" of ", " z ")); dt_fmt_uint(p, n);
  t->verdict_sub = sol;
  t->sch = o->sch; t->ser_kind = o->ser_kind; t->sh_kind = o->sh_kind;
  if (o->ser_kind) { p = dt_cat(ser, o->ser_kind == 1 ? TR("coil ", "cievka ") : TR("capacitor ", "kondenzátor ")); (o->ser_kind == 1 ? dt_fmt_l : dt_fmt_c)(p, o->ser); t->ser_val = ser; }
  if (o->sh_kind) { p = dt_cat(sh, o->sh_kind == 1 ? TR("coil ", "cievka ") : TR("capacitor ", "kondenzátor ")); (o->sh_kind == 1 ? dt_fmt_l : dt_fmt_c)(p, o->sh); t->sh_val = sh; }
  bool lp = o->ser_kind != 2 && o->sh_kind != 1;
  t->note = lp ? TR("Coil in line, capacitor to ground: this one also cuts harmonics. Values are for this frequency only. OTHER shows other ways.",
                    "Cievka v sérii, kondenzátor na zem: toto zapojenie aj tlmí harmonické. Hodnoty platia len pre túto frekvenciu. INÉ ukáže iné zapojenia.")
               : TR("Values are for this frequency only. Use parts rated for your power. OTHER shows other ways, if there are any.",
                    "Hodnoty platia len pre túto frekvenciu. Použite diely na váš výkon. INÉ ukáže iné zapojenia, ak sú.");
}

static void dt_model_stub(void) {
  dt_tool_model_t *t = &M.tl;
  static const char *const types[2][DT_STUB_TYPES] = {
    {"1/4 wave, open end", "1/4 wave, shorted", "1/2 wave, open end", "1/2 wave, shorted"},
    {"1/4 vlny, voľný koniec", "1/4 vlny, skrat", "1/2 vlny, voľný koniec", "1/2 vlny, skrat"}};
  static char fq[20], len[20], val[16], cab[24], now[20], sub[64], vs[32];
  freq_t f = TL.f[T_STUB];
  float lt = dt_stub_len(f), vf = dt_stub_vf();
  dt_fmt_freq(fq, f);
  dt_fmt_cut_text(len, lt);
  { char *p = dt_cat(cab, dt_vf_on() ? TR("Custom", "Vlastný") : dt_coax[DT_COAX_IDX].name); p = dt_cat(p, "  VF "); dt_fmt_fixed(p, vf, 2); }
  bool feet = !(DT_CFG_FLAGS & DT_FLAG_METRES);
  dt_set_keys(TR("FREQ", "FREKV."), TR("TYPE", "TYP"), TR("COAX", "KÁBEL"), feet ? "M" : "FT");
  M.keys[4] = "MENU";
  dt_trow(TR("FREQUENCY", "FREKVENCIA"), fq, DT_TC_ACCENT);
  dt_trow(TR("TYPE", "TYP"), types[dt_lang][TL.s_type], DT_TC_TEXT);
  dt_trow(TR("COAX", "KÁBEL"), cab, DT_TC_TEXT);
  dt_trow(TR("FULL LENGTH", "CELÁ DĹŽKA"), len, DT_TC_TEXT);
  // Before a reading (or with no calibration): the length to cut a new piece to
  t->card_label = TR("CUT A NEW PIECE TO", "NOVÝ KUS ODREŽTE NA");
  t->card_unit = dt_fmt_cut(val, lt); t->card_value = val; t->card_color = DT_TC_STRONG;
  t->note = TR("Cut it a little long, connect it to PORT 1 with the far end as chosen, and trim until it says ON FREQUENCY. It updates live.",
               "Odrežte ho trochu dlhší, pripojte na PORT 1 s koncom podľa typu a skracujte, kým neukáže NA FREKVENCII. Meria sa naživo.");
  if (TL.slot < 0) {
    dt_trow(TR("RESONANT NOW AT", "TERAZ REZONUJE NA"), "-", DT_TC_MUTED);
    t->verdict_sub = TR("no calibration here", "tu chýba kalibrácia");
    t->note = TR("This length is worked out from the VF. To measure the piece, calibrate a range around this frequency first.",
                 "Dĺžka je vypočítaná z VF. Ak chcete kus zmerať, najprv kalibrujte rozsah okolo tejto frekvencie.");
    return;
  }
  if (!TL.have) { dt_trow(TR("RESONANT NOW AT", "TERAZ REZONUJE NA"), TR("measuring...", "meriam..."), DT_TC_MUTED); return; }
  if (TL.s_edge) {                                 // outside the sweep: 40 % or more out (or nothing on PORT 1)
    dt_trow(TR("RESONANT NOW AT", "TERAZ REZONUJE NA"), TL.s_edge < 0 ? TR("below the sweep", "pod rozsahom") : TR("above the sweep", "nad rozsahom"), DT_TC_WARN);
    t->card_value = NULL; t->card_label = TR("THE PIECE", "KUS");
    t->card_text = TL.s_edge < 0 ? TR("Far too long", "Oveľa dlhší") : TR("Far too short", "Oveľa kratší"); t->card_color = DT_TC_WARN;
    char *p = dt_cat(sub, TL.s_edge < 0 ? TR("Or nothing on PORT 1. Cut it to ", "Alebo nič na PORT 1. Skráťte na ")
                                        : TR("Or nothing on PORT 1. New piece: ", "Alebo nič na PORT 1. Nový kus: "));
    dt_fmt_cut_text(p, lt);
    t->card_sub = sub;
    return;
  }
  dt_fmt_freq(now, (freq_t)TL.s_fr);
  float err = (TL.s_fr - f) / f;
  dt_trow(TR("RESONANT NOW AT", "TERAZ REZONUJE NA"), now, err > -0.003f && err < 0.003f ? DT_TC_GOOD : DT_TC_TEXT);
  float lnow = dt_stub_len((freq_t)TL.s_fr), cut = lnow - lt;
  if (err > -0.003f && err < 0.003f) {
    t->card_value = NULL; t->card_label = TR("THE PIECE", "KUS");
    t->card_text = TR("On frequency", "Na frekvencii"); t->card_color = DT_TC_GOOD;
    t->card_sub = TR("Within 0.3 %. Done: don't cut more.", "Do 0.3 %. Hotovo, už nerežte.");
    return;
  }
  if (cut > 0) {                                   // resonates low: too long
    t->card_label = TR("CUT OFF", "ODREŽTE");
    t->card_unit = dt_fmt_cut(val, cut); t->card_value = val; t->card_color = DT_TC_ACCENT;
    t->verdict = TR("TOO LONG", "DLHÝ"); t->verdict_color = DT_TC_WARN;
    char *p = dt_cat(vs, TR("now ", "teraz ")); dt_fmt_cut_text(p, lnow); t->verdict_sub = vs;
    return;
  }
  t->card_value = NULL; t->card_label = TR("THE PIECE", "KUS");
  t->card_text = TR("Too short", "Príliš krátky"); t->card_color = DT_TC_WARN;
  { char *p = dt_cat(sub, TR("Short by ", "Chýba ")); p = dt_fmt_cut_text(p, -cut); dt_cat(p, TR(": cut a new piece.", ": odrežte nový kus.")); }
  t->card_sub = sub;
}

static void dt_model_choke(void) {
  dt_tool_model_t *t = &M.tl;
  static char val[12], mk[32], sub[16], grid[DT_BAND_VU_FIRST - DT_BAND_HF_FIRST][12];
  M.key_wide_last = 0;
  dt_set_keys("MENU", NULL, NULL, NULL);
  t->card_label = TR("LOWEST ON THE HF BANDS", "NAJNIŽŠIA NA PÁSMACH HF");
  if (TL.slot < 0) {
    t->card_text = TR("Calibrate HF first", "Najprv kalibrujte HF"); t->card_color = DT_TC_WARN;
    t->card_sub = TR("Calibrate > HF all bands", "Kalibrácia > HF všetky pásma");
    t->note = TR("The choke test sweeps 1.8 to 30 MHz on the HF calibration.", "Test tlmivky meria od 1.8 do 30 MHz s kalibráciou HF.");
    return;
  }
  if (!TL.have || TL.n < 2) { t->card_text = TR("Measuring...", "Meriam..."); t->card_color = DT_TC_MUTED; return; }
  // each HF band, at its centre
  float worst = INFINITY, top = 0; int wb = -1;
  for (int b = DT_BAND_HF_FIRST; b < DT_BAND_VU_FIRST; b++) { float z = dt_choke_z_at(dt_band_center(b)); if (z < worst) worst = z; }
  if (worst >= DT_CHOKE_MAX) {                     // an open reads like a perfect choke everywhere
    t->card_text = TR("Nothing connected?", "Nič nepripojené?"); t->card_color = DT_TC_WARN;
    t->card_sub = TR("Every band reads over 10 k" OHM ".", "Každé pásmo ukazuje viac ako 10 k" OHM ".");
    t->note = TR("Wire the choke from PORT 1's centre pin to its outer shell (see the help page).",
                 "Tlmivku zapojte od stredu PORT 1 na jeho plášť (pozrite pomoc).");
    return;
  }
  worst = INFINITY;
  for (int b = DT_BAND_HF_FIRST; b < DT_BAND_VU_FIRST; b++) {
    int i = b - DT_BAND_HF_FIRST;
    float z = dt_choke_z_at(dt_band_center(b));
    if (z > top) top = z;
    if (z < worst) { worst = z; wb = b; }
    t->grid_lbl[i] = dt_bname(b);
    if (z >= DT_CHOKE_MAX) strcpy(grid[i], ">10 k" OHM); else dt_fmt_ohm(grid[i], z);
    t->grid_val[i] = grid[i];
    t->grid_color[i] = z >= 1000 ? DT_TC_GOOD : z >= 500 ? DT_TC_TEXT : DT_TC_WARN;
  }
  t->grid_n = DT_BAND_VU_FIRST - DT_BAND_HF_FIRST;
  // the chart, |Z| on a log scale
  t->n = TL.n; t->log = 1; t->lo = 10; t->hi = 20000; t->line = 1000; t->line_label = TR("1 k" OHM ": good", "1 k" OHM ": dobrá");
  for (int i = 0; i < TL.n; i++) t->v[i] = TL.v[i];
  t->mk = TL.mk; t->f0 = frequency0; t->f1 = frequency1;
  if (TL.mk >= 0 && TL.mk < TL.n) {
    char *p = dt_fmt_freq(mk, getFrequency(TL.mk * (sweep_points - 1) / (TL.n - 1))); p = dt_cat(p, "   ");
    if (TL.v[TL.mk] >= DT_CHOKE_MAX) dt_cat(p, ">10 k" OHM); else dt_fmt_ohm(p, TL.v[TL.mk]);
    dt_trow(TR("MARKER", "ZNAČKA"), mk, DT_TC_TEXT);
  }
  if (worst >= 999.5f) { dt_fmt_fixed(val, worst / 1000, worst < 9950 ? 1 : 0); t->card_unit = "k" OHM; }
  else { dt_fmt_fixed(val, worst, 0); t->card_unit = OHM; }
  t->card_value = val; t->card_color = DT_TC_STRONG;
  if (worst >= 1000)     { t->verdict = TR("GOOD", "DOBRÁ"); t->verdict_color = DT_TC_GOOD; }
  else if (worst >= 500) { t->verdict = "OK"; t->verdict_color = DT_TC_TEXT; }
  else                   { t->verdict = TR("WEAK", "SLABÁ"); t->verdict_color = DT_TC_WARN; }
  { char *p = dt_cat(sub, TR("on ", "na ")); dt_cat(p, dt_bname(wb)); t->verdict_sub = sub; }
}

static void dt_model_dip(void) {
  dt_tool_model_t *t = &M.tl;
  static char val[12], rng[32], q[16], mk[32], dep[12];
  dt_set_keys(TR("RANGE", "ROZSAH"), TL.d_zoom ? TR("WIDE", "CELÉ") : "ZOOM", "MENU", NULL);
  { char *p = dt_fmt_freq(rng, TL.d_lo); p = dt_cat(p, " \x83 "); dt_fmt_freq(p, TL.d_hi); }
  dt_trow(TR("RANGE", "ROZSAH"), rng, DT_TC_ACCENT);
  t->card_label = TR("RESONANCE", "REZONANCIA");
  if (!TL.have || TL.n < 2) { t->card_text = TR("Measuring...", "Meriam..."); t->card_color = DT_TC_MUTED; return; }
  t->n = TL.n; t->log = 0; t->hi = 0.3f; t->lo = -1;
  for (int i = 0; i < TL.n; i++) { t->v[i] = TL.v[i]; if (TL.v[i] * 1.15f < t->lo) t->lo = TL.v[i] * 1.15f; }
  t->line = 0; t->line_label = "0 dB";
  t->mk = TL.mk; t->f0 = frequency0; t->f1 = frequency1;
  if (TL.mk >= 0 && TL.mk < TL.n) {
    char *p = dt_fmt_freq(mk, getFrequency(TL.mk * (sweep_points - 1) / (TL.n - 1))); p = dt_cat(p, "   ");
    p = dt_fmt_fixed(p, TL.v[TL.mk], 1); dt_cat(p, " dB");
    dt_trow(TR("MARKER", "ZNAČKA"), mk, DT_TC_TEXT);
  }
  t->note = TL.slot < 0 ? TR("No calibration for this range: fine for a dip meter, the dip shows anyway.",
                             "Tento rozsah nemá kalibráciu: dipmetru to nevadí, dip sa ukáže aj tak.") : NULL;
  if (!TL.d_f) {
    t->card_text = TR("No dip found", "Žiadny dip"); t->card_color = DT_TC_WARN;
    t->card_sub = TR("Bring the loop closer, or change RANGE.", "Priblížte slučku alebo zmeňte ROZSAH.");
    return;
  }
  dt_fmt_fixed(val, TL.d_f / 1e6f, TL.d_f >= 100000000 ? 2 : 3);
  t->card_value = val; t->card_unit = "MHz"; t->card_color = DT_TC_STRONG;
  dt_cat(dt_fmt_fixed(dep, TL.d_depth, 1), " dB");
  dt_trow(TR("DIP DEPTH", "HĹBKA DIPU"), dep, TL.d_depth >= 1 ? DT_TC_GOOD : DT_TC_TEXT);
  if (TL.d_q > 0) { char *p = dt_cat(q, TR("about ", "asi ")); dt_fmt_uint(p, (uint32_t)(TL.d_q + 0.5f)); }
  dt_trow(TR("Q (ROUGH)", "Q (PRIBLIŽNE)"), TL.d_q > 0 ? q : "-", DT_TC_TEXT);
}

static void dt_model_lc(void) {
  dt_tool_model_t *t = &M.tl;
  static char fq[20], lbl[40], val[12], xs[24], rs[24], qs[12];
  freq_t f = TL.f[T_LC];
  dt_fmt_freq(fq, f);
  dt_set_keys(MINUS, "+", TR("FREQ", "FREKV."), "MENU");
  dt_trow(TR("FREQUENCY", "FREKVENCIA"), fq, DT_TC_ACCENT);
  if (TL.slot < 0) {
    t->card_text = TR("Calibrate first", "Najprv kalibrujte"); t->card_color = DT_TC_WARN;
    t->card_sub = TR("No calibration covers this frequency.", "Táto frekvencia nemá kalibráciu.");
    return;
  }
  if (!TL.have) { t->card_text = TR("Measuring...", "Meriam..."); t->card_color = DT_TC_MUTED; return; }
  float r = TL.r, x = TL.x, ax = x < 0 ? -x : x, z = sqrtf(r * r + x * x), w = DT_2PI * f;
  { char *p = dt_cat(xs, x < 0 ? MINUS : "+"); dt_fmt_ohm(p, ax); }
  dt_fmt_ohm(rs, r < 0 ? 0 : r);
  dt_trow(TR("REACTANCE X", "REAKTANCIA X"), xs, DT_TC_TEXT);
  dt_trow(TR("LOSS R", "STRATY R"), rs, DT_TC_TEXT);
  t->note = TR("Connect the part straight across PORT 1, with short leads. Pick a frequency well below its self-resonance.",
               "Diel pripojte priamo na PORT 1, krátkymi vývodmi. Frekvenciu zvoľte hlboko pod jeho vlastnou rezonanciou.");
  if (z > 3000 || z < 2) {
    bool coil = x > 0;
    t->card_text = z > 3000 ? TR("Too large to read", "Príliš veľké") : TR("Too small to read", "Príliš malé");
    t->card_color = DT_TC_WARN;
    t->card_sub = (z > 3000) == coil ? TR("Use a lower frequency (" MINUS " or FREQ).", "Zvoľte nižšiu frekvenciu (" MINUS " alebo FREKV.).")
                                     : TR("Use a higher frequency (+ or FREQ).", "Zvoľte vyššiu frekvenciu (+ alebo FREKV.).");
    if (z > 3000 && ax < 3000 * 0.2f) t->card_sub = TR("Nothing connected?", "Nič nepripojené?");
    return;
  }
  char *p;
  if (x > 0) { p = dt_cat(lbl, TR("COIL, AT ", "CIEVKA, PRI ")); dt_fmt_l(val, x / w); }
  else       { p = dt_cat(lbl, TR("CAPACITOR, AT ", "KONDENZÁTOR, PRI ")); dt_fmt_c(val, -1 / (w * x)); }
  dt_cat(p, fq);
  t->card_label = lbl;
  // split "1.20 µH" into the digits and the unit
  { char *sp = strchr(val, ' '); if (sp) { *sp = 0; t->card_unit = sp + 1; } }
  t->card_value = val; t->card_color = DT_TC_STRONG;
  float q = r > 0.01f ? ax / r : 999;
  { char *qp = dt_cat(qs, "Q "); dt_fmt_uint(qp, (uint32_t)(q > 999 ? 999 : q + 0.5f)); }
  t->verdict = qs; t->verdict_color = q >= 5 ? DT_TC_TEXT : DT_TC_WARN;
  t->verdict_sub = q >= 5 ? TR("X / R", "X / R") : TR("mostly loss", "hlavne straty");
  if (q < 1) t->note = TR("The reading is mostly resistance: this may be near the part's self-resonance, or it is not a clean coil or capacitor.",
                          "Meranie je hlavne odpor: diel môže byť blízko vlastnej rezonancie, alebo to nie je čistá cievka či kondenzátor.");
}

// Filter / Loss: S21 from PORT 1 to PORT 2, after a THRU on this range's calibration
static void dt_model_s21(void) {
  dt_tool_model_t *t = &M.tl;
  static char val[12], rng[32], mk[32], best[32], wid[32], swr_s[12];
  dt_set_keys(TR("RANGE", "ROZSAH"), TL.p_zoom ? TR("WIDE", "CELÉ") : "ZOOM", "THRU", "MENU");
  { char *p = dt_fmt_freq(rng, TL.p_lo); p = dt_cat(p, " \x83 "); dt_fmt_freq(p, TL.p_hi); }
  dt_trow(TR("RANGE", "ROZSAH"), rng, DT_TC_ACCENT);
  t->card_label = TR("PORT 1 TO PORT 2", "Z PORT 1 DO PORT 2");
  if (TL.p_busy) { t->card_text = TR("Measuring THRU...", "Meriam THRU..."); t->card_color = DT_TC_MUTED; return; }
  if (TL.slot < 0) {
    t->card_text = TR("Calibrate first", "Najprv kalibrujte"); t->card_color = DT_TC_WARN;
    t->card_sub = TR("OPEN, SHORT, LOAD on PORT 1, then THRU", "OPEN, SHORT, LOAD na PORT 1, potom THRU");
    t->note = TR("Calibrate > the range shown, then come back here for the THRU. RANGE picks another one.",
                 "Kalibrácia > ukázaný rozsah, potom sa sem vráťte pre THRU. ROZSAH vyberie iný.");
    return;
  }
  if (TL.p_save_bad) { t->card_text = TR("THRU not saved", "THRU sa neuložilo"); t->card_color = DT_TC_WARN;
                       t->card_sub = TR("The flash did not take it. Press THRU again.", "Pamäť ho neprijala. Stlačte THRU znova."); return; }
  if (!(cal_status & CALSTAT_ET)) {
    t->card_text = TR("THRU needed", "Treba THRU"); t->card_color = DT_TC_WARN;
    t->card_sub = TR("Join PORT 1 to PORT 2, press THRU", "Spojte PORT 1 a PORT 2, stlačte THRU");
    t->note = TR("Use the cables you will measure with, their ends joined with a barrel. The part then goes where the join was.",
                 "Použite káble, s ktorými budete merať, konce spojené spojkou. Diel potom pôjde namiesto spojky.");
    return;
  }
  if (!TL.have || TL.n < 2) { t->card_text = TR("Measuring...", "Meriam..."); t->card_color = DT_TC_MUTED; return; }
  // the chart: dB, with a line 3 dB under the least loss
  int bi = 0; float lo = 0, hi = -100;
  for (int i = 0; i < TL.n; i++) { if (TL.v[i] < lo) lo = TL.v[i]; if (TL.v[i] > hi) { hi = TL.v[i]; bi = i; } }
  t->n = TL.n; t->log = 0;
  t->lo = lo < -80 ? -100 : lo < -60 ? -80 : lo < -40 ? -60 : lo < -20 ? -40 : -20;
  t->hi = hi > 0 ? hi + 3 : 3;
  for (int i = 0; i < TL.n; i++) t->v[i] = TL.v[i];
  t->line = hi - 3; t->line_label = TR(MINUS "3 dB", MINUS "3 dB");
  t->mk = TL.mk; t->f0 = frequency0; t->f1 = frequency1;
  int m = TL.mk >= 0 && TL.mk < TL.n ? TL.mk : bi, mi = m * (sweep_points - 1) / (TL.n - 1);
  float db = TL.v[m];
  { char *p = dt_fmt_freq(mk, getFrequency(mi)); p = dt_cat(p, "   "); p = dt_fmt_fixed(p, db, 1); dt_cat(p, " dB"); }
  dt_trow(TR("MARKER", "ZNAČKA"), mk, DT_TC_TEXT);
  // least loss, and the -3 dB width around it, on every point of the sweep
  int n = sweep_points, b = 0;
  for (int i = 1; i < n; i++) if (dt_s21_db(measured[1][i]) > dt_s21_db(measured[1][b])) b = i;
  float bdb = dt_s21_db(measured[1][b]);
  { char *p = dt_fmt_fixed(best, -bdb, 1); p = dt_cat(p, TR(" dB at ", " dB na ")); dt_fmt_freq(p, getFrequency(b)); }
  dt_trow(TR("LEAST LOSS", "NAJMENŠÍ ÚTLM"), best, DT_TC_TEXT);
  int l = b, h = b;
  while (l > 0 && dt_s21_db(measured[1][l]) > bdb - 3) l--;
  while (h < n - 1 && dt_s21_db(measured[1][h]) > bdb - 3) h++;
  bool edges = dt_s21_db(measured[1][l]) <= bdb - 3 && dt_s21_db(measured[1][h]) <= bdb - 3;
  if (edges) dt_fmt_freq(wid, getFrequency(h) - getFrequency(l));
  else strcpy(wid, TR("wider than the range", "širšie ako rozsah"));
  dt_trow(TR(MINUS "3 dB WIDTH", MINUS "3 dB ŠÍRKA"), wid, DT_TC_TEXT);
  { float sw = swr(0, measured[0][mi]); if (vna_isinff(sw) || sw > 99) strcpy(swr_s, "> 99"); else dt_fmt_fixed(swr_s, sw, 2); }
  dt_trow(TR("INPUT SWR", "SWR NA VSTUPE"), swr_s, DT_TC_TEXT);
  // the big number: loss at the marker (or gain, for an amplifier)
  dt_fmt_fixed(val, db > 0 ? db : -db, 1);
  t->card_label = db > 0.05f ? TR("GAIN AT THE MARKER", "ZISK NA ZNAČKE") : TR("LOSS AT THE MARKER", "ÚTLM NA ZNAČKE");
  t->card_value = val; t->card_unit = "dB"; t->card_color = DT_TC_STRONG;
  if (lo < -50) t->note = TR("Readings far down (a filter's stop band) are rough: leakage between the ports is not taken out.",
                             "Hodnoty hlboko dole (nepriepustné pásmo filtra) sú len približné: presluch medzi portmi sa neodpočíta.");
}

static void dt_tool_model(void) {
  M.screen = DT_SCR_TOOL; M.title = dt_tool_title(TL.tool);
  M.cal = TL.slot >= 0;
  M.key_wide_last = 0;
  M.tl.mk = -1;
  switch (TL.tool) {
    case T_MATCH: dt_model_match(); break;
    case T_STUB:  dt_model_stub(); break;
    case T_CHOKE: dt_model_choke(); break;
    case T_DIP:   dt_model_dip(); M.cal = TL.slot >= 0 ? 1 : -1; break;
    case T_LC:    dt_model_lc(); break;
    case T_S21:   dt_model_s21(); break;
  }
}

//------------------------------------------------------------------------------
// Input
//------------------------------------------------------------------------------
static bool dt_tool_has_freq(void) { return TL.tool == T_MATCH || TL.tool == T_STUB || TL.tool == T_LC; }

static void dt_tool_kp_open(void) {
  if (!dt_tool_has_freq()) return;
  TL.kp = 1;
  U.kp[0] = 0; U.kp_err = NULL;
  dt_go(V_KEYPAD, 0);
}
// The keypad gave f (0: nothing typed): back to the tool
static void dt_tool_kp_done(freq_t f) {
  TL.kp = 0;
  dt_go(V_TOOL, 0);
  if (f) { TL.f[TL.tool] = f; TL.sol = 0; }
  dt_tool_apply();
}

static void dt_tool_back(void) { dt_go(V_ADV, A_MATCH + TL.tool); }

static void dt_lc_step(int dir) {
  freq_t f = TL.f[T_LC];
  int i = 0;
  if (dir > 0) { while (i < DT_LC_PRESETS - 1 && dt_lc_presets[i] <= f) i++; }
  else { i = DT_LC_PRESETS - 1; while (i > 0 && dt_lc_presets[i] >= f) i--; }
  if (dt_lc_presets[i] != f) { TL.f[T_LC] = dt_lc_presets[i]; dt_tool_apply(); }
}

static void dt_dip_zoom(void) {
  if (TL.d_zoom) { TL.d_zoom = 0; dt_tool_apply(); return; }
  if (!TL.d_f) return;
  // a tenth of the range around the dip, but at least 4 times the dip's width
  freq_t span = (TL.d_hi - TL.d_lo) / 10, w = TL.d_q > 0 ? (freq_t)(4.0f * TL.d_f / TL.d_q) : 0;
  if (w > span) span = w;
  freq_t lo = TL.d_f > span / 2 + TL.d_lo ? TL.d_f - span / 2 : TL.d_lo, hi = lo + span;
  if (hi > TL.d_hi) { hi = TL.d_hi; lo = hi - span; }
  TL.d_lo = lo; TL.d_hi = hi; TL.d_zoom = 1;
  dt_tool_apply();
}

// THRU: on the calibration this range uses, then saved into its slot
static void dt_s21_thru(void) {
  if (TL.slot < 0 || TL.p_busy) return;
  TL.p_busy = 1; TL.p_save_bad = 0; U.dirty = true;
  dt_render();                                     // "Measuring THRU..." first
  cal_collect_thru();
  TL.p_save_bad = caldata_save(TL.slot) != 0;
  TL.p_busy = 0;
  dt_tool_apply();
}
static void dt_s21_zoom(void) {
  if (TL.p_zoom) { TL.p_zoom = 0; TL.mk_set = 0; dt_tool_apply(); return; }
  if (TL.n < 2) return;
  int m = TL.mk >= 0 ? TL.mk : 0;
  freq_t fm = getFrequency(m * (sweep_points - 1) / (TL.n - 1)), span = (TL.p_hi - TL.p_lo) / 10;
  freq_t lo = fm > span / 2 + TL.p_lo ? fm - span / 2 : TL.p_lo, hi = lo + span;
  if (hi > TL.p_hi) { hi = TL.p_hi; lo = hi - span; }
  TL.p_lo = lo; TL.p_hi = hi; TL.p_zoom = 1; TL.mk_set = 0;
  dt_tool_apply();
}

static void dt_tool_key(int k) {
  switch (TL.tool) {
    case T_MATCH:
      if (k == 0) dt_tool_kp_open();
      if (k == 1) { TL.sol++; U.dirty = true; }      // wraps in the model
      if (k == 2) dt_tool_back();
      break;
    case T_STUB:
      if (k == 0) dt_tool_kp_open();
      if (k == 1) { TL.s_type = (TL.s_type + 1) % DT_STUB_TYPES; TL.have = 0; U.dirty = true; }
      if (k == 2) { dt_coax_set((DT_COAX_IDX + (dt_vf_on() ? 0 : 1)) % DT_COAX_COUNT); U.dirty = true; }
      if (k == 3) { DT_CFG_FLAGS ^= DT_FLAG_METRES; dt_save_config(); U.dirty = true; }
      if (k == 4) dt_tool_back();
      break;
    case T_CHOKE:
      dt_tool_back();
      break;
    case T_DIP:
      if (k == 0) { TL.d_range = (TL.d_range + 1) % DT_CAL_PRESETS; TL.d_zoom = 0; dt_tool_apply(); }
      if (k == 1) dt_dip_zoom();
      if (k == 2) dt_tool_back();
      break;
    case T_LC:
      if (k == 0) dt_lc_step(-1);
      if (k == 1) dt_lc_step(1);
      if (k == 2) dt_tool_kp_open();
      if (k == 3) dt_tool_back();
      break;
    case T_S21:
      if (k == 0) { TL.p_range = (TL.p_range + 1) % DT_CAL_PRESETS; TL.p_zoom = 0; TL.p_save_bad = 0; dt_tool_apply(); }
      if (k == 1) dt_s21_zoom();
      if (k == 2) dt_s21_thru();
      if (k == 3) dt_tool_back();
      break;
  }
}

// Jog: the next solution, coax, marker or frequency
static void dt_tool_move(int dir) {
  switch (TL.tool) {
    case T_MATCH: TL.sol = (uint8_t)(TL.sol + (dir > 0 ? 1 : 3)); TL.sol %= 4; U.dirty = true; break;   // the model wraps it to the count
    case T_STUB:
      if (dt_vf_on()) dt_vf_nudge(dir);
      else dt_coax_set((DT_COAX_IDX + (dir > 0 ? 1 : DT_COAX_COUNT - 1)) % DT_COAX_COUNT);
      U.dirty = true;
      break;
    case T_CHOKE: case T_DIP: case T_S21: {
      if (TL.n < 2) break;
      int mk = (TL.mk < 0 ? 0 : TL.mk) + dir;
      if (mk >= 0 && mk < TL.n) TL.mk = (int16_t)mk;
      TL.mk_set = 1; U.dirty = true;
      break;
    }
    case T_LC: dt_lc_step(dir); break;
  }
}

// Holding the jog right (the H4's push): the frequency keypad, or ZOOM on the dip meter
static void dt_tool_select(void) {
  if (dt_tool_has_freq()) dt_tool_kp_open();
  else if (TL.tool == T_DIP) dt_dip_zoom();
  else if (TL.tool == T_S21) dt_s21_zoom();
}

static void dt_tool_touch(int x, int y) {
  // the FREQUENCY row opens the keypad (the second row on Matching, the first elsewhere)
  int fr = TL.tool == T_MATCH ? 1 : 0;
  int ry = DT_TOOL_ROWS_Y + fr * DT_CHECK_ROW_H;
  if (dt_tool_has_freq() && y >= ry && y < ry + DT_CHECK_ROW_H) { dt_tool_kp_open(); return; }
  if (TL.tool == T_CHOKE || TL.tool == T_DIP || TL.tool == T_S21) {     // tap the chart: the marker there
    dt_build_model();                               // the chart sits where the last frame drew it
    int i = dt_tool_chart_hit(&M, x, y);
    if (i >= 0) { TL.mk = (int16_t)i; TL.mk_set = 1; U.dirty = true; }
  }
}

//------------------------------------------------------------------------------
// Help (a paragraph under 200 characters; the simulator checks each page fits)
//------------------------------------------------------------------------------
static const char *dt_tool_help(void) {
  switch (TL.tool) {
  case T_MATCH: return TR(
    "#MATCHING\nShows the coil and capacitor that bring the antenna to 1:1 at one frequency, and where they go: in line, and from the line to ground.\n"
    "FREQ (or tap the frequency) sets it; it starts at the Antenna Check target. The jog or OTHER shows other ways to do it.\n"
    "The values are for that frequency only. Build it, then check with Antenna Check.",
    "#PRISPÔSOBENIE\nUkáže cievku a kondenzátor, ktoré anténu na jednej frekvencii prispôsobia na 1:1, a kam patria: do série a z vedenia na zem.\n"
    "FREKV. (alebo ťuknutie na frekvenciu) ju zadá, začína na cieli z Kontroly antény. Koliesko alebo INÉ ukážu iné zapojenia.\n"
    "Hodnoty platia len pre túto frekvenciu. Postavte ho a skontrolujte v Kontrole antény.");
  case T_STUB: return TR(
    "#CUT A STUB\nA quarter or half wave of coax, for a filter, a trap or a phasing line. It shows how long to cut it from the coax's VF (pick the coax with the jog or COAX).\n"
    "Then connect the piece to PORT 1, far end open or shorted as chosen under TYPE. It shows where the piece is now and how much to cut off.\n"
    "The connector counts as length too: cut a little long and trim.",
    "#REZANIE ÚSEKU\nŠtvrť alebo polovica vlny z kábla, na filter, odlaďovač alebo fázovanie. Ukáže, koľko odrezať, podľa VF kábla (kábel vyberte kolieskom alebo KÁBEL).\n"
    "Potom kus pripojte na PORT 1, koniec voľný alebo skratovaný podľa TYP. Ukáže, kde kus teraz rezonuje a koľko ešte odrezať.\n"
    "Aj konektor má dĺžku: odrežte trochu viac a skracujte.");
  case T_CHOKE: return TR(
    "#CHOKE TEST\nMeasures a common-mode choke: wire the coax shield through it (or its winding) from PORT 1's centre pin to its outer shell.\n"
    "Over 1 k" OHM " on a band is good, 500 " OHM " is OK, less is weak. Over 10 k" OHM " can't be read on one port. Needs the HF calibration.\n"
    "Roll the jog or tap the chart to read any frequency.",
    "#TEST TLMIVKY\nZmeria tlmivku proti súfázovému prúdu: tienenie kábla (alebo jej vinutie) zapojte od stredu PORT 1 na jeho plášť.\n"
    "Nad 1 k" OHM " na pásme je dobrá, 500 " OHM " je OK, menej je slabá. Nad 10 k" OHM " sa jedným portom zmerať nedá. Treba kalibráciu HF.\n"
    "Kolieskom alebo ťuknutím do grafu zistíte hodnotu na inej frekvencii.");
  case T_DIP: return TR(
    "#DIP METER\nMake a small loop of wire (one or two turns) on PORT 1 and hold it near the coil of a trap or tuned circuit, with nothing else connected to it.\n"
    "At the circuit's resonance the reading dips: that is the frequency shown. Too weak? Bring the loop closer. Then move it away a little for a sharper reading.\n"
    "RANGE picks the sweep, ZOOM looks closer at the dip.",
    "#DIPMETER\nNa PORT 1 dajte malú slučku z drôtu (jeden alebo dva závity) a držte ju pri cievke odlaďovača alebo ladeného obvodu, ktorý nie je nikam zapojený.\n"
    "Na rezonancii obvodu meranie klesne: to je ukázaná frekvencia. Slabý dip? Slučku priblížte. Potom ju trochu vzdiaľte, meranie bude ostrejšie.\n"
    "ROZSAH vyberie rozsah merania, ZOOM sa pozrie na dip zblízka.");
  case T_LC: return TR(
    "#COIL / CAPACITOR\nConnect a coil or capacitor straight across PORT 1 and read its value at the frequency shown. " MINUS " and + step through common frequencies, FREQ types one in.\n"
    "Too small or too large to read: it says which way to change the frequency. Q is how clean the part is: high is good.",
    "#CIEVKA / KONDENZÁTOR\nCievku alebo kondenzátor pripojte priamo na PORT 1 a odčítajte hodnotu pri ukázanej frekvencii. " MINUS " a + menia bežné frekvencie, FREKV. zadá inú.\n"
    "Príliš malé alebo veľké na meranie: povie, kam frekvenciu posunúť. Q ukazuje, aký čistý je diel: vysoké je dobré.");
  case T_S21: return TR(
    "#FILTER / LOSS\nThe signal goes out of PORT 1, through a filter, cable or attenuator, and into PORT 2. It shows how much is lost on the way.\n"
    "First calibrate the range as usual. Then join the two cables you will use with a barrel and press THRU. The part then goes where the barrel was.\n"
    "RANGE picks the range, ZOOM looks closer around the marker. The jog or a tap on the chart moves the marker.",
    "#FILTER / ÚTLM\nSignál ide z PORT 1 cez filter, kábel alebo atenuátor do PORT 2. Ukáže, koľko sa ho cestou stratí.\n"
    "Najprv kalibrujte rozsah ako obvykle. Potom spojte oba káble, s ktorými budete merať, spojkou a stlačte THRU. Diel potom pôjde namiesto spojky.\n"
    "ROZSAH vyberie rozsah, ZOOM sa pozrie bližšie okolo značky. Koliesko alebo ťuknutie do grafu posúva značku.");
  }
  return NULL;
}
