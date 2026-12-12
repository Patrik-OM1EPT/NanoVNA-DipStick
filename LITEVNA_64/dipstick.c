/*
 * DipStick for the LiteVNA 64 (Zeenko, 4 inch, 50 kHz - 6.3 GHz).
 *
 * The DipStick screens and analyzer (vna_modules/dt_*.c) are the same files the
 * NanoVNA-H4 build uses, at the H4's size: this unit's 480 x 320 panel, turned upright.
 * On the H4 they sit on top of NanoVNA-D. This board has no NanoVNA-D port, so this file
 * supplies the part of it that DipStick needs, under the same names, as the NanoVNA-F V2
 * port does (NANOVNA_F_V2/dipstick.c, which this file follows): sweeps, the one-port
 * calibration, storage, the jog, touch, the battery reading and the screen. Board details
 * are in hw.c and rf.c, from AetherVNA (github.com/aethersdr/AetherVNA).
 *
 * The calibration maths (cal_collect, cal_done, the error terms) follows NanoVNA-D's
 * main.c, by DiSlord, from the original NanoVNA by edy555.
 *
 * No interrupts and no RTOS: one loop sweeps, reads the jog and touch, and draws.
 *
 * GPL v3 or later, same as NanoVNA-D.
 */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include "hw.h"
#include "rf.h"
#include "jog.h"
#include "cal_math.h"
#include "dt_gfx.h"
#include "dt_screens.h"                     // TR(): this file's own screens are in English or Slovak too

//------------------------------------------------------------------------------
// The NanoVNA-D names DipStick is written against
//------------------------------------------------------------------------------
typedef uint64_t freq_t;                    // 64-bit: the unit sweeps to 6.3 GHz, past 32 bits of Hz
typedef uint32_t systime_t;
#define SWEEP_POINTS_MAX 201
#define SWEEP_POINTS_MIN 21
#define SAVEAREA_MAX 6                      // five calibration ranges, and "this band only"
#define TRACES_MAX 4
#define LCD_WIDTH 480                       // the landscape grid: touch_position() answers in this
#define LCD_HEIGHT 320
#define FREQUENCY_MIN 50000U
#define FREQUENCY_MAX 6300000000ULL         // as AetherVNA measured it: 6.0-6.3 GHz is past the MAX2871's datasheet
#define INFINITY_F INFINITY
#define vna_isinff(x) isinf(x)
#define vna_sqrtf(x) sqrtf(x)
#define vna_atan2f atan2f
#define VNA_PI 3.14159265358979323846f
#define vna_log10f_x_10(x) (10.0f * log10f(x))
#define MS2ST(ms) ((systime_t)(ms))
#define __DT_ANALYZER__
#define __DT_UI__
#define __DFU_SOFTWARE_MODE__
#define VNA_MODE(x) 0
#define DT_LOG(...) do {} while (0)

enum { ST_START, ST_STOP, ST_CENTER, ST_SPAN, ST_CW };
enum { TRC_LOGMAG = 0, TRC_SMITH = 3, TRC_SWR = 6, TRC_R = 9, TRC_X = 10 };
#define MEASURE_NONE 0
#define MEASURE_DT_ANALYZER 7
#define MEASURE_UPD_SWEEP 1
#define CAL_LOAD 0
#define CAL_OPEN 1
#define CAL_SHORT 2
#define CAL_THRU 3
#define CAL_ISOLN 4
#define ETERM_ED 0                          // directivity, kept where LOAD was read
#define ETERM_ES 1                          // source match, where OPEN was
#define ETERM_ER 2                          // reflection tracking, where SHORT was
#define ETERM_ET 3                          // transmission tracking (port 2), where THRU was
#define CALSTAT_LOAD  0x001
#define CALSTAT_OPEN  0x002
#define CALSTAT_SHORT 0x004
#define CALSTAT_THRU  0x008
#define CALSTAT_ISOLN 0x010
#define CALSTAT_ED    CALSTAT_LOAD
#define CALSTAT_ES    0x020
#define CALSTAT_ER    0x040
#define CALSTAT_ET    0x080
#define CALSTAT_APPLY 0x100
#define REDRAW_PLOT 0x01
#define REDRAW_ALL  0x02
#define REDRAW_BATTERY 0x04
#define UI_NORMAL 0
#define OP_NONE  0
#define OP_LEVER 1
#define OP_TOUCH 2
#define EVT_BUTTON_SINGLE_CLICK 0x01
#define EVT_BUTTON_DOWN_LONG    0x04
#define EVT_UP   0x10
#define EVT_DOWN 0x20
#define EVT_TOUCH_NONE     0
#define EVT_TOUCH_DOWN     1
#define EVT_TOUCH_PRESSED  2
#define EVT_TOUCH_RELEASED 3
#define BUTTON_UP   1
#define BUTTON_DOWN 2
#define BUTTON_PUSH 4

// Bands, modes and results: as in nanovna.h
typedef struct { freq_t lo, hi; const char *name; } dt_band_t;
#define DT_BAND_COUNT     29
#define DT_BAND_HF_FIRST    0
#define DT_BAND_VU_FIRST   10
#define DT_BAND_LORA_FIRST 16
#define DT_BAND_SVC_FIRST  19
#define DT_BAND_MW_FIRST   24                // microwave: this unit only (13cm, 6cm, Wi-Fi, FPV)
enum { DT_MODE_BAND = 0, DT_MODE_CW, DT_MODE_DIGI, DT_MODE_SSB, DT_MODE_AM, DT_MODE_FM, DT_MODE_COUNT };
enum { DT_ITU_R1 = 1, DT_ITU_R2 = 2, DT_ITU_R3 = 3 };
typedef struct { uint8_t flags, stamp; float swr, r, x; freq_t f_dip, bw_lo, bw_hi; } dt_result_t;
extern const dt_band_t dt_bands[DT_BAND_COUNT];
extern int8_t dt_mode;
extern int8_t dt_itu;
freq_t dt_band_lo(int b);
freq_t dt_band_hi(int b);
freq_t dt_band_center(int b);
void dt_mode_apply(void);
void dt_itu_apply(int region);
typedef struct { uint8_t flags; float delay; float loss_lo, loss_hi; freq_t f_lo, f_hi; } dt_cable_t;
#define DT_CABLE_VALID   0x01
#define DT_CABLE_SHORT   0x02
#define DT_CABLE_LOADED  0x04
#define DT_CABLE_ALIAS   0x08
#define DT_CFG_FLAGS_RAW  config._reserved[1]
#define DT_FLAG_Z75       0x10
#define DT_CAL_IMPORTED 0xD1
#define DT_CAL_FROM_SD  0xD2
#define DT_CAL_STARTER  0xD3
float dt_port_z(void);

//------------------------------------------------------------------------------
// What is kept in flash: the second bank, which nothing else on the unit uses
//------------------------------------------------------------------------------
#define LV_MAGIC       0x4C564454u                  // "TDVL": settings
#define LV_CAL_MAGIC   0x4C564455u                  // "UDVL": calibrations (64-bit frequencies from V0.4)
#define CONFIG_ADDR    (FLASH2_BASE)                // 1 sector
#define RESULTS_ADDR   (FLASH2_BASE + 0x0800u)      // 1 sector: saved results
#define SLOT_ADDR(i)   (FLASH2_BASE + 0x1000u + (uint32_t)(i) * 0x2000u)   // 4 sectors a calibration
#define DT_RESULTS_SIZE 0x800
_Static_assert(0x1000u + SAVEAREA_MAX * 0x2000u <= FLASH2_SIZE, "the slots fit DipStick's part of the bank");

typedef struct {
  uint32_t magic;
  freq_t _cal_frequency0, _cal_frequency1, _frequency0, _frequency1;
  uint16_t _cal_status, _sweep_points, _cal_sweep_points;
  uint8_t _reserved, _spare;
  float _cal_data[5][SWEEP_POINTS_MAX][2];
  uint32_t checksum;
} properties_t;
_Static_assert(sizeof(properties_t) <= 0x2000, "a calibration fits its four sectors");

// Touch: landscape screen position = a * raw + b on each axis; swap when the panel's x is the
// controller's Y channel. The default is AetherVNA's bench unit (2026-11-11).
typedef struct {
  uint32_t magic;
  uint8_t _reserved[4];                             // DipStick's own settings (theme, flags, band)
  uint8_t _brightness, _band_mode;
  uint8_t touch_swap, _spare;
  float touch[4];                                   // ax, bx, ay, by
  uint32_t checksum;
} config_t;

static properties_t current_props;
static config_t config = {LV_MAGIC, {0}, 100, 0, 1, 0, {-0.131839f, 519.89f, 0.094118f, -35.39f}, 0};
#define frequency0       current_props._frequency0
#define frequency1       current_props._frequency1
#define sweep_points     current_props._sweep_points
#define cal_frequency0   current_props._cal_frequency0
#define cal_frequency1   current_props._cal_frequency1
#define cal_sweep_points current_props._cal_sweep_points
#define cal_status       current_props._cal_status
#define cal_data         current_props._cal_data

static float measured[2][SWEEP_POINTS_MAX][2];
static struct { bool enabled; int type; } trace[TRACES_MAX];
static int ui_mode = UI_NORMAL;
static uint16_t operation_requested, redraw_request, last_button;
static systime_t last_button_down_ticks;

static uint32_t checksum(const void *p, uint32_t len) {
  const uint32_t *w = (const uint32_t *)p;
  uint32_t v = 0;
  for (uint32_t i = 0; i < len / 4; i++) v = ((v << 5) | (v >> 27)) + w[i];
  return v;
}

static int config_save(void) {
  config.magic = LV_MAGIC;
  config.checksum = checksum(&config, offsetof(config_t, checksum));
  return flash2_erase(CONFIG_ADDR, FLASH2_SECTOR) && flash2_write(CONFIG_ADDR, &config, sizeof config) ? 0 : -1;
}
static void config_load(void) {
  const config_t *c = (const config_t *)CONFIG_ADDR;
  if (c->magic == LV_MAGIC && c->checksum == checksum(c, offsetof(config_t, checksum))) config = *c;
}

static const properties_t *get_properties(int id) {
  if (id < 0 || id >= SAVEAREA_MAX) return NULL;
  const properties_t *p = (const properties_t *)SLOT_ADDR(id);
  if (p->magic != LV_CAL_MAGIC || p->checksum != checksum(p, offsetof(properties_t, checksum))) return NULL;
  return p;
}
static bool caldata_verify(int id) { return get_properties(id) != NULL; }
static int caldata_save(int id) {
  if (id < 0 || id >= SAVEAREA_MAX) return -1;
  current_props.magic = LV_CAL_MAGIC;
  current_props.checksum = checksum(&current_props, offsetof(properties_t, checksum));
  return flash2_erase(SLOT_ADDR(id), 0x2000) && flash2_write(SLOT_ADDR(id), &current_props, sizeof current_props) ? 0 : -1;
}
static int load_properties(int id) {
  const properties_t *p = get_properties(id);
  if (!p) return -1;
  current_props = *p;
  return 0;
}
static int dt_import_old_cal(void) { return 0; }    // nothing from another firmware to bring in

static void dt_results_write(const void *buf) {
  if (flash2_erase(RESULTS_ADDR, FLASH2_SECTOR)) flash2_write(RESULTS_ADDR, buf, DT_RESULTS_SIZE);
}
#define DT_SAVED_AREA ((const dt_saved_t *)RESULTS_ADDR)
#define DT_SAVED_WRITE(buf) dt_results_write(buf)

//------------------------------------------------------------------------------
// Time
//------------------------------------------------------------------------------
static systime_t chVTGetSystemTimeX(void) { return now_ms(); }
static void chThdSleepMilliseconds(int ms) { delay_ms((uint32_t)ms); }

//------------------------------------------------------------------------------
// Sweep and calibration
//------------------------------------------------------------------------------
#define CAL_AVG 2                            // captures a point while calibrating, times the usual
static int sweep_avg = 1;
static void input_poll(void);
static void usb_service(void);              // shell.c: a command from the PC, run between points

static freq_t getFrequency(int i) {
  int n = sweep_points > 1 ? sweep_points - 1 : 1;
  return frequency0 + (freq_t)((uint64_t)(frequency1 - frequency0) * (uint32_t)i / (uint32_t)n);
}
static freq_t getFrequencyStep(void) { return sweep_points > 1 ? (frequency1 - frequency0) / (sweep_points - 1) : 0; }
static freq_t get_sweep_frequency(int t) {
  return t == ST_CENTER ? frequency0 / 2 + frequency1 / 2 : t == ST_START ? frequency0 : t == ST_SPAN ? frequency1 - frequency0 : frequency1;
}
static void set_sweep_points(int n) {
  if (n < SWEEP_POINTS_MIN) n = SWEEP_POINTS_MIN;
  if (n > SWEEP_POINTS_MAX) n = SWEEP_POINTS_MAX;
  sweep_points = (uint16_t)n;
}
static void set_sweep_frequency(int t, freq_t f) {
  if (f < FREQUENCY_MIN) f = FREQUENCY_MIN;
  if (f > FREQUENCY_MAX) f = FREQUENCY_MAX;
  if (t == ST_CW) { frequency0 = frequency1 = f; return; }
  if (t == ST_START) { frequency0 = f; if (frequency1 < f) frequency1 = f; }
  else { frequency1 = f; if (frequency0 > f) frequency0 = f; }
}

// Error terms at f, from a calibration's own frequency grid (the one in use, or a saved one):
// Ed, Es, Er and Et (ETERM_*)
static void cal_interpolate_from(const properties_t *p, freq_t f, float c[4][2]) {
  int n = p->_cal_sweep_points, i = 0;
  float t = 0;
  if (n < 2 || f <= p->_cal_frequency0) i = 0;
  else if (f >= p->_cal_frequency1) { i = n - 2; t = 1; }
  else {
    freq_t span = p->_cal_frequency1 - p->_cal_frequency0;
    uint64_t pos = (uint64_t)(f - p->_cal_frequency0) * (uint32_t)(n - 1);
    i = (int)(pos / span);
    t = (float)(pos % span) / (float)span;
    if (i > n - 2) { i = n - 2; t = 1; }
  }
  for (int k = 0; k < 4; k++)
    for (int j = 0; j < 2; j++) {
      float a = p->_cal_data[k][i][j], b = n > 1 ? p->_cal_data[k][i + 1][j] : a;
      c[k][j] = a + (b - a) * t;
    }
}
static void cal_interpolate(freq_t f, float c[4][2]) { cal_interpolate_from(&current_props, f, c); }

// One sweep into measured[0] (S11), and measured[1] (S21) when a screen wants port 2 (the
// Filter / Loss tool) or a THRU is being calibrated. Returns false if the jog or a touch cut
// it short.
static bool dt_want_s21(void);              // dt_tools.c
static bool sweep_s21_forced;
static bool sweep(bool break_on_operation) {
  int n = sweep_points;
  bool apply = (cal_status & CALSTAT_APPLY) != 0, apply21 = apply && (cal_status & CALSTAT_ET);
  bool same_grid = cal_frequency0 == frequency0 && cal_frequency1 == frequency1 && cal_sweep_points == n;
  bool s21 = sweep_s21_forced || dt_want_s21();
  for (int i = 0; i < n; i++) {
    freq_t f = getFrequency(i);
    cf_t g, t;
    rf_set_freq(f);
    rf_measure(&g, s21 ? &t : 0, sweep_avg);
    float d[2] = {g.re, g.im}, e[2] = {0, 0};
    if (s21) { e[0] = t.re; e[1] = t.im; }
    if (apply) {
      float c[4][2];
      if (same_grid) for (int k = 0; k < 4; k++) { c[k][0] = cal_data[k][i][0]; c[k][1] = cal_data[k][i][1]; }
      else cal_interpolate(f, c);
      apply_error_term(d, c);
      if (s21 && apply21) apply_s21(e, d, c[ETERM_ES], c[ETERM_ET]);
    }
    measured[0][i][0] = d[0]; measured[0][i][1] = d[1];
    measured[1][i][0] = e[0]; measured[1][i][1] = e[1];
    usb_service();
    if (break_on_operation) {
      input_poll();
      if (operation_requested) return false;
    }
  }
  return true;
}
static void dt_sweep_now(freq_t lo, freq_t hi, uint16_t points) {
  set_sweep_points(points);
  set_sweep_frequency(ST_START, lo);
  set_sweep_frequency(ST_STOP, hi);
  sweep(false);
}

static void eterm_set(int term, float re, float im) {
  for (int i = 0; i < sweep_points; i++) { cal_data[term][i][0] = re; cal_data[term][i][1] = im; }
}
// Es = (S11mo' + S11ms') / (S11mo' - S11ms'), with S11m' = S11m - Ed
static void eterm_calc_es(void) {
  for (int i = 0; i < sweep_points; i++) {
    float or_ = cal_data[CAL_OPEN][i][0] - cal_data[ETERM_ED][i][0], oi = cal_data[CAL_OPEN][i][1] - cal_data[ETERM_ED][i][1];
    float sr = cal_data[CAL_SHORT][i][0] - cal_data[ETERM_ED][i][0], si = cal_data[CAL_SHORT][i][1] - cal_data[ETERM_ED][i][1];
    float nr = sr + or_, ni = si + oi, dr = or_ - sr, di = oi - si, d = dr * dr + di * di;
    if (d <= 0) d = 1e-12f;
    cal_data[ETERM_ES][i][0] = (nr * dr + ni * di) / d;
    cal_data[ETERM_ES][i][1] = (ni * dr - nr * di) / d;
  }
  cal_status &= ~CALSTAT_OPEN;
  cal_status |= CALSTAT_ES;
}
// Er = sign * (1 - sign * Es) * S11ms'
static void eterm_calc_er(int sign) {
  for (int i = 0; i < sweep_points; i++) {
    float sr = cal_data[CAL_SHORT][i][0] - cal_data[ETERM_ED][i][0], si = cal_data[CAL_SHORT][i][1] - cal_data[ETERM_ED][i][1];
    float esr = cal_data[ETERM_ES][i][0], esi = cal_data[ETERM_ES][i][1];
    if (sign > 0) { esr = -esr; esi = -esi; }
    esr = 1 + esr;
    float err = esr * sr - esi * si, eri = esr * si + esi * sr;
    if (sign < 0) { err = -err; eri = -eri; }
    cal_data[ETERM_ER][i][0] = err;
    cal_data[ETERM_ER][i][1] = eri;
  }
  cal_status &= ~CALSTAT_SHORT;
  cal_status |= CALSTAT_ER;
}
static void cal_collect(int type) {
  static const struct { uint16_t set, clr; } how[] = {
    [CAL_LOAD]  = {CALSTAT_LOAD,  (uint16_t)~(CALSTAT_APPLY)},
    [CAL_OPEN]  = {CALSTAT_OPEN,  (uint16_t)~(CALSTAT_ES | CALSTAT_ER | CALSTAT_APPLY)},
    [CAL_SHORT] = {CALSTAT_SHORT, (uint16_t)~(CALSTAT_ES | CALSTAT_ER | CALSTAT_APPLY)},
  };
  if (type < 0 || type > CAL_SHORT) return;            // THRU: cal_collect_thru, from the Filter / Loss tool
  if (cal_frequency0 != frequency0 || cal_frequency1 != frequency1 || cal_sweep_points != sweep_points) {
    cal_status = 0;
    cal_frequency0 = frequency0; cal_frequency1 = frequency1; cal_sweep_points = sweep_points;
  }
  cal_status &= ~(CALSTAT_ET | CALSTAT_THRU);          // a THRU depends on Es: it is done again after
  cal_status &= how[type].clr;
  cal_status |= how[type].set;
  sweep_avg = CAL_AVG;
  sweep(false);                                        // APPLY is off: raw readings
  sweep_avg = 1;
  memcpy(cal_data[type], measured[0], sizeof measured[0]);
}
// THRU, on the calibration in use (OPEN, SHORT and LOAD done): a cable or barrel from PORT 1
// to PORT 2. Measured on the calibration's own grid; Et comes from its raw S21 and its
// corrected S11 (cal_math.h). The sweep is left on that grid.
static void cal_collect_thru(void) {
  if (!(cal_status & CALSTAT_APPLY)) return;
  cal_status &= ~(CALSTAT_ET | CALSTAT_THRU);          // S21 raw, S11 corrected
  frequency0 = cal_frequency0; frequency1 = cal_frequency1; sweep_points = cal_sweep_points;
  sweep_avg = CAL_AVG; sweep_s21_forced = true;
  sweep(false);
  sweep_avg = 1; sweep_s21_forced = false;
  for (int i = 0; i < sweep_points; i++) s21_et_from_thru(measured[1][i], measured[0][i], cal_data[ETERM_ES][i], cal_data[ETERM_ET][i]);
  cal_status |= CALSTAT_ET | CALSTAT_THRU;
}
static void cal_done(void) {
  if (!(cal_status & CALSTAT_LOAD)) eterm_set(ETERM_ED, 0, 0);
  if ((cal_status & CALSTAT_SHORT) && (cal_status & CALSTAT_OPEN)) { eterm_calc_es(); eterm_calc_er(-1); }
  else if (cal_status & CALSTAT_OPEN) {
    memcpy(cal_data[CAL_SHORT], cal_data[CAL_OPEN], sizeof cal_data[0]);
    cal_status &= ~CALSTAT_OPEN;
    eterm_set(ETERM_ES, 0, 0); eterm_calc_er(1);
  } else if (cal_status & CALSTAT_SHORT) { eterm_set(ETERM_ES, 0, 0); eterm_calc_er(-1); }
  cal_status |= CALSTAT_APPLY;
}

// Readouts the analyzer asks the firmware for
static float linear(const float *v) { return sqrtf(v[0] * v[0] + v[1] * v[1]); }
static inline void vna_sincosf(float a, float *sn, float *cs) { a *= 2 * VNA_PI; *sn = sinf(a); *cs = cosf(a); }
static void dt_rereference(const float *v, float *o);   // in dt_analyzer.c
static float swr(int i, const float *v) {
  (void)i;
  float g[2]; dt_rereference(v, g);
  float x = linear(g);
  return x > 0.99f ? INFINITY : (1 + x) / (1 - x);
}
// Z = 50 (1 + G) / (1 - G)
static void z_of(const float *v, float *r, float *x) {
  float dr = 1 - v[0], di = -v[1], d = dr * dr + di * di;
  if (d < 1e-12f) d = 1e-12f;
  *r = 50 * ((1 + v[0]) * dr + v[1] * di) / d;
  *x = 50 * (v[1] * dr - (1 + v[0]) * di) / d;
}
static float resistance(int i, const float *v) { (void)i; float r, x; z_of(v, &r, &x); return r; }
static float reactance(int i, const float *v)  { (void)i; float r, x; z_of(v, &r, &x); return x; }

// Parts of NanoVNA-D that have nothing to do here
static void set_trace_type(int t, int ty, int ch) { (void)ch; trace[t].type = ty; }
static void set_trace_enable(int t, bool e) { trace[t].enabled = e; }
static void plot_set_measure_mode(int m) { (void)m; }
static void request_to_redraw(int f) { redraw_request |= (uint16_t)f; }
static void si5351_set_band_mode(uint16_t t) { (void)t; }
static void lcd_set_flip(bool f) { (void)f; }
static void lcd_setBrightness(int b) { (void)b; }        // the backlight is simply on for now
static void ui_mode_normal(void) { ui_mode = UI_NORMAL; }

//------------------------------------------------------------------------------
// Battery, screen
//------------------------------------------------------------------------------
static int adc_vbat_read(void) {
  static uint32_t next; static int mv;
  uint32_t t = now_ms();
  if (!mv || (int32_t)(t - next) >= 0) { mv = bat_mv(); next = t + 2000; }
  return mv;
}
//------------------------------------------------------------------------------
// The jog (see jog.h): click left / right to move, hold right to open, hold left to go back.
// A click acts when it is let go, so the jog is also looked at while the screen is being
// drawn (a whole screen takes about a quarter of a second); what it sees waits in a queue.
//------------------------------------------------------------------------------
static jog_state_t jog;
static uint8_t jog_q[4], jog_qn;
static uint8_t jog_back;                    // the open event was a hold of the left side
static void jog_sample(void) {
  int e = jog_step(&jog, jog_raw(), now_ms());
  if (e && jog_qn < sizeof jog_q) jog_q[jog_qn++] = (uint8_t)e;
}
static int jog_take(void) {
  if (!jog_qn) return JOG_EV_NONE;
  int e = jog_q[0];
  memmove(jog_q, jog_q + 1, --jog_qn);
  return e;
}
// dt_ui.c reads this to repeat a held move: nothing repeats here, holds open or go back
static int get_buttons(void) { return 0; }
static uint16_t btn_check(void) {
  jog_sample();
  switch (jog_take()) {
    case JOG_EV_NEXT: return EVT_UP;
    case JOG_EV_PREV: return EVT_DOWN;
    case JOG_EV_OPEN: jog_back = 0; return EVT_BUTTON_SINGLE_CLICK;
    case JOG_EV_BACK: jog_back = 1; return EVT_BUTTON_SINGLE_CLICK;
  }
  return 0;
}
// After an open or back: wait for the jog to be let go, then say which it was
static uint16_t btn_wait_release(void) {
  while (jog_raw()) chThdSleepMilliseconds(5);
  jog_step(&jog, 0, now_ms());               // the release ends the press (no step: it was a hold)
  return jog_back ? EVT_BUTTON_DOWN_LONG : EVT_BUTTON_SINGLE_CLICK;
}

//------------------------------------------------------------------------------
// Screen
//------------------------------------------------------------------------------
// dt_ui.c's rotations (DT_ROT_PORTRAIT 3, DT_ROT_PORTRAIT_ALT 1, 0 landscape) are hw.c's
void lcd_set_rotation(uint8_t r) { lcd_rotate(r); }
static void lcd_bulk(int x, int y, int w, int h) {
  lcd_blit_swapped(x, y, w, h, spi_buffer);
  jog_sample();                             // about every 10 ms while a screen is drawn
  usb_poll();
}

//------------------------------------------------------------------------------
// Touch, in landscape panel pixels
//------------------------------------------------------------------------------
static int touch_down, touch_lx, touch_ly;

static int touch_sample(void) {
  int rx, ry;
  if (!touch_raw(&rx, &ry)) return 0;
  float a = config.touch_swap ? ry : rx, b = config.touch_swap ? rx : ry;
  touch_lx = (int)(config.touch[0] * a + config.touch[1]);
  touch_ly = (int)(config.touch[2] * b + config.touch[3]);
  return 1;
}
static int touch_check(void) {
  int now = touch_sample();
  if (now && !touch_down) {                 // two readings that agree, so a glitch is not a tap
    int x = touch_lx, y = touch_ly;
    chThdSleepMilliseconds(3);
    if (!touch_sample() || abs(touch_lx - x) > 16 || abs(touch_ly - y) > 16) return EVT_TOUCH_NONE;
    touch_down = 1;
    return EVT_TOUCH_PRESSED;
  }
  if (!now && touch_down) { touch_down = 0; return EVT_TOUCH_RELEASED; }
  return now ? EVT_TOUCH_DOWN : EVT_TOUCH_NONE;
}
// DipStick wants the position on the landscape grid and turns it upright itself
static void touch_position(int *x, int *y) {
  *x = touch_lx < 0 ? 0 : touch_lx > LCD_WIDTH - 1 ? LCD_WIDTH - 1 : touch_lx;
  *y = touch_ly < 0 ? 0 : touch_ly > LCD_HEIGHT - 1 ? LCD_HEIGHT - 1 : touch_ly;
}

static void cross(int x, int y, uint16_t c) { fill(x - 16, y - 1, 33, 3, c); fill(x - 1, y - 16, 3, 33, c); }
// Three targets on the landscape screen (dt_ui.c turns it before calling): top left, top
// right, bottom left. Holding the jog either way skips; the old mapping stays.
static void ui_touch_cal_exec(void) {
  static const int16_t tx[3] = {40, 440, 40}, ty[3] = {40, 40, 280};
  int raw[3][2];
  fill(0, 0, LCD_W_LAND, LCD_H_LAND, C_BG);
  text(LCD_W_LAND / 2, 130, &dt_font_big, C_ACCENT, C_BG, 1, TR("Touch calibration", "Kalibrácia dotyku"));
  text(LCD_W_LAND / 2, 170, &dt_font_body, C_TEXT, C_BG, 1, TR("Touch the centre of each yellow cross", "Dotknite sa stredu každého žltého krížika"));
  text(LCD_W_LAND / 2, 194, &dt_font_body, C_TEXT, C_BG, 1, TR("with a fingernail or stylus.", "nechtom alebo dotykovým perom."));
  text(LCD_W_LAND / 2, 230, &dt_font_body, C_MUTED, C_BG, 1, TR("Jog either way: skip", "Koliesko na ktorúkoľvek stranu: preskočiť"));
  while (jog_raw()) chThdSleepMilliseconds(10);
  {
    // Opened by a tap on its Settings row: wait for that finger to lift, or the
    // first cross is taken from where the row was (the jog still skips)
    int rx, ry;
    while (touch_raw(&rx, &ry) && !jog_raw()) chThdSleepMilliseconds(10);
    chThdSleepMilliseconds(150);
  }
  for (int s = 0; s < 3; s++) {
    cross(tx[s], ty[s], C_ACCENT);
    int held = 0, x = 0, y = 0;
    while (held < 8) {
      if (jog_raw()) { while (jog_raw()) chThdSleepMilliseconds(10); goto out; }
      int rx, ry;
      if (touch_raw(&rx, &ry)) {
        if (held && (abs(rx - x) > 120 || abs(ry - y) > 120)) held = 0;
        x = rx; y = ry; held++;
      } else held = 0;
      chThdSleepMilliseconds(8);
    }
    raw[s][0] = x; raw[s][1] = y;
    cross(tx[s], ty[s], C_GOOD);
    int rx, ry;
    while (touch_raw(&rx, &ry)) chThdSleepMilliseconds(10);
    chThdSleepMilliseconds(150);
  }
  {
    // which raw channel moved between the two top targets? That one is the screen's x
    int swap = abs(raw[1][0] - raw[0][0]) < abs(raw[1][1] - raw[0][1]);
    int cx = swap ? 1 : 0, cy = swap ? 0 : 1;
    int d1 = raw[1][cx] - raw[0][cx], d2 = raw[2][cy] - raw[0][cy];
    if (abs(d1) > 400 && abs(d2) > 300) {
      config.touch_swap = (uint8_t)swap;
      config.touch[0] = (float)(tx[1] - tx[0]) / d1; config.touch[1] = tx[0] - config.touch[0] * raw[0][cx];
      config.touch[2] = (float)(ty[2] - ty[0]) / d2; config.touch[3] = ty[0] - config.touch[2] * raw[0][cy];
      config_save();
    }
  }
out:
  jog = (jog_state_t){0}; jog_qn = 0;
  last_button_down_ticks = now_ms();
  request_to_redraw(REDRAW_ALL);
}

static void input_poll(void) {
  int rx, ry;
  if (jog_qn || jog_pending(&jog, jog_raw(), now_ms())) operation_requested |= OP_LEVER;
  if (touch_raw(&rx, &ry)) operation_requested |= OP_TOUCH;
}

//------------------------------------------------------------------------------
// Firmware update: Zeenko's bootloader, the same update mode as for the stock firmware
//------------------------------------------------------------------------------
static void ui_enter_dfu(void) {
  fill(0, 0, lcd_w(), lcd_h(), C_BG);
  text(lcd_w() / 2, 200, &dt_font_big, C_ACCENT, C_BG, 1, TR("Update mode", "Režim aktualizácie"));
  text(lcd_w() / 2, 240, &dt_font_body, C_TEXT, C_BG, 1, TR("Let go of the jog.", "Pustite koliesko."));
  enter_bootloader();                       // waits until the jog has been let go
}

//------------------------------------------------------------------------------
// The DipStick modules themselves
//------------------------------------------------------------------------------
bool dt_ui_active(void);
bool dt_ui_draw(uint16_t redraw);
void dt_ui_start(void);
void dt_ui_enter(void);
#include "../vna_modules/dt_analyzer.c"
#include "../vna_modules/dt_ui.c"
#include "shell.c"

//------------------------------------------------------------------------------
static void stop(const char *a, const char *b) {
  int cx = lcd_w() / 2;
  fill(0, 0, lcd_w(), lcd_h(), C_BG);
  text(cx, 190, &dt_font_big, C_BAD, C_BG, 1, a);
  text(cx, 230, &dt_font_body, C_TEXT, C_BG, 1, b);
  text(cx, 290, &dt_font_small, C_MUTED, C_BG, 1, TR("To go back to the stock firmware:", "Návrat na pôvodný firmvér:"));
  text(cx, 310, &dt_font_small, C_MUTED, C_BG, 1, TR("power on holding the jog in, then", "zapnite so stlačeným kolieskom"));
  text(cx, 330, &dt_font_small, C_MUTED, C_BG, 1, TR("install it as for a stock update.", "a nahrajte ho ako bežnú aktualizáciu."));
  for (;;) delay_ms(100);
}

int main(void) {
  hw_init();
  lcd_init();
  config_load();                            // first, for the language of the screens below
  dt_lang = (config._reserved[0] & 0x08) != 0;   // DT_THEME_SK (dt_ui.c)
  lcd_set_rotation((config._reserved[1] & 0x01) ? DT_ROT_PORTRAIT_ALT : DT_ROT_PORTRAIT);   // DT_FLAG_ROT_ALT: Settings > Screen
  fill(0, 0, lcd_w(), lcd_h(), C_BG);
  backlight(1);
  text(lcd_w() / 2, 200, &dt_font_big, C_ACCENT, C_BG, 1, "DipStick");
  text(lcd_w() / 2, 236, &dt_font_body, C_TEXT, C_BG, 1, TR("LiteVNA 64 port " DT_LV_VERSION, "Verzia pre LiteVNA 64, " DT_LV_VERSION));
  text(lcd_w() / 2, 262, &dt_font_small, C_MUTED, C_BG, 1, TR("Experimental build", "Skúšobná verzia"));
  int rf = rf_init();
  if (!(rf & RF_TCXO_RUNNING)) stop(TR("Reference clock not running", "Referenčné hodiny nebežia"),
                                    TR("DipStick cannot measure without it.", "Bez nich DipStick nemôže merať."));
  int wait = 0;
  if (!(rf & RF_SOURCE_FOUND)) { text(lcd_w() / 2, 300, &dt_font_body, C_BAD, C_BG, 1, TR("Signal source does not answer", "Zdroj signálu neodpovedá")); wait = 1; }
  if (boot_guard_tripped()) { text(lcd_w() / 2, 326, &dt_font_body, C_BAD, C_BG, 1, TR("Restarted after a hang: please report it", "Reštart po zamrznutí: prosím, nahláste to")); wait = 1; }
  usb_start();                              // from the TCXO's clock, so only once it runs
  delay_ms(wait ? 3000 : 600);

  if (load_properties(0)) {                 // like NanoVNA-D: start on the first saved calibration, if there is one
    set_sweep_points(101);
    frequency0 = 13825000; frequency1 = 14525000;
  }
  dt_ui_start();
  redraw_request = REDRAW_ALL;
  for (;;) {
    bool completed = sweep(true);
    input_poll();
    dt_ui_input();
    operation_requested = OP_NONE;
    if (completed) redraw_request |= REDRAW_PLOT;
    redraw_request |= REDRAW_BATTERY;
    if (dt_ui_draw(redraw_request)) redraw_request = 0;
    usb_service();
  }
}
