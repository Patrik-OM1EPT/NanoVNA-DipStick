/*
 * Dude Tested UI screens. Builds each screen's display list from a plain data
 * model (dt_model_t), so the same code draws on the NanoVNA-H4 and on a PC.
 * GPL v3 or later, same as NanoVNA-D.
 */
#pragma once
#include "dt_gfx.h"

// Frequencies in Hz. 32 bits reach 4.29 GHz; the LiteVNA 64 sweeps to 6.3 GHz, so its
// build has 64 (its freq_t too). Every other build is unchanged.
#ifdef DT_LITEVNA
typedef uint64_t dt_hz_t;
#else
typedef uint32_t dt_hz_t;
#endif

typedef struct {
  const char *name;
  dt_color_t bg, panel, text, strong, muted, para, border, rule, accent, accent_text,
             on_accent, good, warn, trace_color, band_fill, two_line;
} dt_theme_t;

#define DT_THEME_COUNT 5
extern const dt_theme_t dt_themes[DT_THEME_COUNT];

enum {
  DT_SCR_MENU = 0,     // main menu
  DT_SCR_CHECK,        // antenna check
  DT_SCR_LIST,         // generic list (band groups, bands, calibration setup, settings)
  DT_SCR_CAL_STEP,     // calibration: attach OPEN / SHORT / LOAD
  DT_SCR_CAL_DONE,     // calibration saved
  DT_SCR_ABOUT,        // version and credits
  DT_SCR_TUNE,         // one frequency, live
  DT_SCR_KEYPAD,       // type a frequency
  DT_SCR_CHART,        // SWR, Smith or R / X chart with a marker
  DT_SCR_CABLE,        // cable length, loss and far end
  DT_SCR_HELP,         // help text for a screen (note), paragraphs split by '\n'
  DT_SCR_COAXT,        // Coax Test: length, open, short, Z0 and VF
  DT_SCR_TOOL,         // LiteVNA tools (dt_tools.c): a result card, rows, a chart or a drawing, a note
};

enum { DT_CHART_SWR = 0, DT_CHART_SMITH, DT_CHART_RX, DT_CHART_COUNT };

// Analyzer result flags (same meaning as in dt_analyzer.c)
#define DTM_DIP_BELOW  0x01
#define DTM_DIP_ABOVE  0x02
#define DTM_BW_VALID   0x04
#define DTM_BW_EDGE_LO 0x08
#define DTM_BW_EDGE_HI 0x10
#define DTM_FLAT       0x20
#define DTM_OPEN       0x40
#define DTM_VALID      0x80

#define DT_LIST_MAX   13
// Language of every screen: 0 English, 1 Slovak (Settings > Language). TR(en, sk) picks
// the text; Slovak is written in UTF-8, which dt_gfx.c draws from dt_fonts_sk.c.
extern uint8_t dt_lang;
#define TR(en, sk) (dt_lang ? (sk) : (en))
// Set by the last screen built if a label and its value, or a line of text, ran into
// each other or off the screen (the simulator checks it in both languages)
extern uint8_t dt_text_clash;
extern uint8_t dt_help_clipped;      // set by the last help page drawn if any of its text did not make it
#define DT_COAX_LIST_MAX 12          // Cable Check selector: one row per coax type
// Glyphs outside ASCII in the DipStick fonts
#define OHM    "\x7f"
#define MDOT   "\x80"
#define MINUS  "\x81"
#define NDASH  "\x83"

#define DT_CURVE_MAX  64
#define DT_CHART_MAX  101

typedef struct {
  const char *label;
  const char *value;     // right-hand text, may be NULL
  uint8_t value_good;    // draw value in the "good" color
  uint8_t value_warn;    // draw value in the "warn" color
  uint8_t stars;         // 1-5: star rating drawn left of the value, 0 none
} dt_item_t;

#ifdef DT_LITEVNA
// One LiteVNA tool screen (matching, stub, choke, dip meter, coil and capacitor): built by
// dt_tools.c, drawn by build_tool(). Colors: DT_TC_*.
enum { DT_TC_TEXT = 0, DT_TC_ACCENT, DT_TC_GOOD, DT_TC_WARN, DT_TC_MUTED, DT_TC_STRONG };
#define DT_TOOL_ROWS 5
#define DT_TOOL_GRID 10
typedef struct {
  const char *card_label;      // small, top of the card
  const char *card_value;      // digits for the huge font, or NULL
  const char *card_unit;       // after the digits, big font
  const char *card_text;       // big-font words when there is no number
  const char *card_sub;        // one body line under card_text
  uint8_t card_color;
  const char *verdict;         // right of the card, e.g. "GOOD"
  const char *verdict_sub;     // small line under it
  uint8_t verdict_color;
  struct { const char *label, *value; uint8_t color; } rows[DT_TOOL_ROWS];
  uint8_t n_rows;
  // chart (n >= 2): values in v[], on a log scale from lo to hi if log, else linear;
  // a dashed line at `line` (0 = none) with line_label; marker at sample mk (-1 none)
  uint8_t n, log;
  float v[DT_CHART_MAX];
  float lo, hi, line;
  const char *line_label;
  int16_t mk;
  dt_hz_t f0, f1;
  // L-network drawing: sch 1 = part to ground on the antenna side, 2 = on the radio side;
  // kinds 0 none, 1 coil, 2 capacitor
  uint8_t sch, ser_kind, sh_kind;
  const char *ser_val, *sh_val;
  // two-column table (choke: |Z| on each HF band)
  uint8_t grid_n;
  const char *grid_lbl[DT_TOOL_GRID], *grid_val[DT_TOOL_GRID];
  uint8_t grid_color[DT_TOOL_GRID];
  const char *note;
} dt_tool_model_t;
#endif

typedef struct {
  uint8_t screen, theme;
  // status bar
  const char *title;           // e.g. "ANTENNA CHECK"
  const char *band;            // e.g. "20m" or NULL
  int8_t cal;                  // 1 ok, 2 starter (approximate), 0 none, -1 not shown
  uint8_t help;                // a help page exists: tap the title for it
  uint8_t z75;                 // 75 ohm reference in use
  int8_t battery;              // percent, -1 unknown
  // keys along the bottom (up to 5, last one is the main action); NULL = unused.
  // DT_KEY_DOWN / DT_KEY_UP draw as a triangle instead of text.
  const char *keys[5];
  uint8_t key_wide_last;       // 1: last key takes double width (3 keys)
  // antenna check
  uint8_t flags;
  float swr, r, x, swr_edge_lo, swr_edge_hi;   // swr: best (at the dip); r, x: at the dip
  float t_swr, t_r, t_x;       // at the target frequency (the big number and the impedance row)
  dt_hz_t f_dip, bw, target, f0, f1, band_lo, band_hi;
  const char *mode;            // operating mode under TARGET (CW / SSB / ...), or NULL
  float curve[DT_CURVE_MAX];   // SWR across the sweep
  uint8_t curve_n;
  uint8_t stamp;               // DUDE APPROVED easter egg visible
  uint8_t uncal;               // no calibration loaded: show a warning instead of the trim hint
  uint8_t stars;               // star rating of the dip, 0 none
  // saved result drawn under the live curve (compare)
  const uint16_t *ref_curve;   // SWR x100 per point, NULL = none
  uint8_t ref_n;
  dt_hz_t ref_f0, ref_f1;
  const char *ref_label;       // e.g. "#3  1.20 @ 14.050"
  // tune mode (uses swr, r, x, uncal; flags DTM_VALID / DTM_OPEN)
  dt_hz_t tune_f, tune_step;
  float tune_best;             // lowest SWR seen at this frequency, 0 = none
  // charts (also use f0, f1, band_lo, band_hi; marker values in swr, r, x)
  uint8_t chart, chart_n, mk;  // chart type, samples, marker sample
  dt_hz_t mk_f;               // marker frequency
  float ca[DT_CHART_MAX];      // SWR / gamma real / R
  float cb[DT_CHART_MAX];      // -    / gamma imag / X
  // cable check
  uint8_t cab_flags;           // DT_CABLE_* (0 = not measured yet), plus busy below
  uint8_t cab_busy, cab_feet, cab_nocal;
  float cab_len;               // metres
  float cab_vf;
  const char *cab_coax;
  float cab_loss_hf, cab_loss_vhf;   // dB one way at 28 and 146 MHz, < 0 = not measured
  const char *cab_band;        // band in use, for the "LOSS ON" row (NULL: none or not measured)
  float cab_loss_band;
  uint8_t cab_band_hf;         // the band in use is below 45 MHz
  // coax selector pushed up over the rows (coax_open)
  uint8_t coax_open, coax_n, coax_sel;
  const char *coax_name[DT_COAX_LIST_MAX];
  float coax_vf[DT_COAX_LIST_MAX];
  // custom velocity factor keypad (0.XX, the leading 0. is fixed)
  uint8_t vf_edit, vf_n, vf_d0, vf_d1, vf_key, vf_err;
  // coax test
  uint8_t cx_step, cx_busy;    // 0 length, 1 open, 2 short, 3 results
  const char *cx_len;          // real length typed so far, e.g. "50.0", or NULL = not given
  const char *cx_unit, *cx_stepv;   // "ft" / "m", the jog step e.g. "1 ft"
  const char *cx_msg;          // a warning for this step, or NULL
  float cx_z0, cx_vf, cx_delay; // results: Z0 (0 = couldn't tell), VF (0 = no length), one-way delay s
  // keypad
  const char *kp_text;         // digits typed so far
  const char *kp_err;          // why the last entry was refused, or NULL
  // list screens (menu, bands, setup, settings)
  dt_item_t items[DT_LIST_MAX];
  uint8_t n_items, sel, numbered;
  const char *note;            // description under the list
#ifdef DT_FV2
  const char *owner;           // main menu: call sign line above the keys, or NULL (not on the H4: its RAM is nearly full)
#endif
  // calibration
  uint8_t cal_step;            // 0 open, 1 short, 2 load
  uint8_t cal_done_mask;       // bit per finished step
  uint8_t cal_save_bad;        // the calibration did not read back from flash
  uint8_t cal_warn;            // 0 none, else what the part reads like: 1 open, 2 short, 3 load; 4 the OPEN step was a load
  uint8_t cal_busy;            // measuring now
  const char *cal_name;        // e.g. "HF ALL"
  dt_hz_t cal_lo, cal_hi;
  uint16_t cal_points;
  const char *cal_bands;       // e.g. "160m - 10m"
  const char *cal_band_list[12];
  uint8_t cal_band_n;
  // about
  const char *version;
#ifdef DT_LITEVNA
  dt_tool_model_t tl;
#endif
} dt_model_t;

// Build the display list for the model's screen (call dt_gfx_render after)
void dt_screen_build(const dt_model_t *m);

// Layout constants shared with touch handling
#define DT_STATUS_H   22
#define DT_KEYS_Y     444
#define DT_KEYS_H     (DT_H - DT_KEYS_Y)
#define DT_MENU_ROW_H 36
#define DT_CHECK_ROW_H    29                              // Antenna Check detail rows
#define DT_CHECK_TARGET_Y (DT_STATUS_H + 100 + 4 * DT_CHECK_ROW_H)   // the TARGET row
#define DT_CHECK_MODE_H   24                              // indented MODE sub-row under TARGET
#define DT_CHECK_MODE_Y   (DT_CHECK_TARGET_Y + DT_CHECK_ROW_H)
#define DT_CABLE_LEN_H    100                             // Cable Check length card
#define DT_CABLE_COAX_Y   (DT_STATUS_H + DT_CABLE_LEN_H)  // the COAX row under it
// Coax row under a touch while the selector is open: 0..n-1,
// -1 on the box but not a row (the heading), -2 outside the box
int dt_coax_hit(const dt_model_t *m, int x, int y);
// Charts: plot area (SWR and R/X use a frame inside it, Smith the whole height)
#define DT_CHART_Y    116
#define DT_CHART_H    296
#define DT_CHART_PX   12                                // SWR, R/X frame
#define DT_CHART_PY   (DT_CHART_Y + 4)
#define DT_CHART_PW   296
#define DT_CHART_PH   270
// Sample nearest a touch on the chart, or -1
int dt_chart_hit(const dt_model_t *m, int x, int y);
#ifdef DT_LITEVNA
// Tool screens: the card, then the rows (DT_CHECK_ROW_H each), then the chart, if any
#define DT_TOOL_CARD_H 100
#define DT_TOOL_ROWS_Y (DT_STATUS_H + DT_TOOL_CARD_H)
int dt_tool_chart_hit(const dt_model_t *m, int x, int y);   // chart sample under a touch, or -1
#endif

// Frequency keypad: 3 x 4 grid of 1-9, ".", 0, backspace
#define DT_KP_LEN     10
#define DT_KP_MIN     10000                             // 10 kHz
#define DT_KP_Y       128
#define DT_KP_ROW_H   76
// Key under a touch: '0'-'9', '.', '<' (backspace) or 0 for none
char dt_kp_key_at(int x, int y);
// Custom velocity-factor keypad (same grid): 0..11, or -1
int dt_vf_key_at(int x, int y);
#define DT_KEY_DOWN   "\x01"
#define DT_KEY_UP     "\x02"
#define DT_LIST_ROW_H 38
// Which soft key a touch at x falls on (0..3), given the model's key layout
// Star rating for a band's best SWR: 5 at 1.2 or lower, 4 to 1.5, 3 to 2.0,
// 2 to 2.5, 1 to 3.0, 0 above 3
int dt_stars(float swr);
int dt_key_at(const dt_model_t *m, int x);

// Number formatting without printf (keeps float printf code out of flash)
char *dt_fmt_uint(char *p, uint32_t v);
char *dt_fmt_fixed(char *p, float v, int decimals);
char *dt_fmt_freq(char *p, dt_hz_t hz);     // "14.050 MHz", "595 kHz"
