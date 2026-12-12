/*
 * Dude Tested full-screen interface (portrait, ports on top).
 *
 * Included at the end of ui.c so it can use the button and touch helpers.
 * Screens are drawn by dt_screens.c from a dt_model_t that this file fills
 * from the live firmware state. On the H4 this is the whole interface: the
 * NanoVNA-D Classic screens are not built (see dt_plot.c).
 *
 * GPL v3 or later, same as NanoVNA-D.
 */
#ifdef __DT_UI__
#include "dt_screens.h"

void lcd_set_rotation(uint8_t r);
void lcd_set_flip(bool flip);
#define DT_ROT_PORTRAIT      3     // MADCTL MX: ports on top (H4 turned a quarter turn clockwise)
#define DT_ROT_PORTRAIT_ALT  1     // the other portrait orientation, selectable in Settings

// Settings kept in the config's spare bytes, so the config layout does not change
#define DT_CFG_THEME     config._reserved[0]
#define DT_CFG_FLAGS     config._reserved[1]
#define DT_CFG_BAND      config._reserved[2]   // bits 0-4: last band used + 1 (0 = none). Bits 5-6: custom VF. Bit 7: ITU
#define DT_FLAG_ROT_ALT  0x01
#define DT_FLAG_JOG_REV  0x02
#define DT_FLAG_ITU0     0x04      // ITU region bit 0 (was Classic Mode; ignored legacy bit reused)
#define DT_FLAG_IMPORTED 0x08      // stock-layout calibrations already looked for
#define DT_FLAG_METRES   0x20      // Cable Check in metres (default feet)
#define DT_FLAG_VF_CUSTOM 0x40     // Cable Check uses a typed velocity factor, not a coax in the list
#define DT_FLAG_VF_B4    0x80      // custom VF hundredths, bit 4
// Custom velocity factor is 0.00-0.99 (two digits). The config has no spare byte, so the
// hundredths are split across bits that the other settings do not use:
//   bits 0-3  theme high nibble (that nibble is the coax index when custom is off)
//   bit 4     DT_FLAG_VF_B4
//   bit 5     DT_CFG_BAND bit 0x20
//   bit 6     DT_CFG_BAND bit 0x40
// ITU region: FLAGS bit 0x04 + BAND bit 0x80, see dt_itu_load()
#define DT_BAND_MASK     0x1F
#define DT_BAND_VF_MASK  0x60
#define DT_BAND_ITU1     0x80
#define DT_BAND_NUM      (DT_CFG_BAND & DT_BAND_MASK)
#define DT_SET_BAND(n)   (DT_CFG_BAND = (uint8_t)((DT_CFG_BAND & ~DT_BAND_MASK) | ((n) & DT_BAND_MASK)))
#define DT_FLAG_CLASSIC  DT_FLAG_ITU0   // old name kept for the sim's legacy-flag test
// Theme byte: bits 0-2 theme, bit 3 language (Slovak), high nibble Cable Check coax type.
// Older firmware only ever stored themes 0-4 there, so bit 3 starts out clear: English.
#define DT_THEME_IDX     ((DT_CFG_THEME & 0x07) % DT_THEME_COUNT)
#define DT_THEME_SK      0x08
#define DT_COAX_IDX      ((DT_CFG_THEME >> 4) % DT_COAX_COUNT)

enum { V_MENU, V_CHECK, V_MULTI, V_GROUPS, V_BANDS, V_CAL_SETUP, V_CAL_STEP, V_CAL_DONE, V_SETTINGS, V_ABOUT, V_SAVED, V_TUNE, V_KEYPAD, V_CHART, V_CABLE, V_HELP, V_CABLE_TBL, V_COAXT, V_ADV, V_TOOL };

// Main menu entries
// Cable Check coax types: velocity factor (typical; foam and solid versions differ)
static const struct { const char *name; float vf; } dt_coax[] = {
  {"RG-58", 0.66f}, {"RG-8X", 0.78f}, {"RG-213", 0.66f}, {"LMR-240", 0.84f},
  {"LMR-400", 0.85f}, {"RG-174", 0.66f}, {"RG-316", 0.69f}, {"RG-6", 0.85f}, {"RG-59", 0.66f},
};
#define DT_COAX_COUNT ((int)(sizeof dt_coax / sizeof dt_coax[0]))
#define DT_VF_MIN 30                 // custom velocity factor: 0.30 or more (real coax is about 0.60-0.95)
static int dt_vf_on(void) { return (DT_CFG_FLAGS & DT_FLAG_VF_CUSTOM) != 0; }
static int dt_vf_hh(void) {          // 0-99, only meaningful while dt_vf_on()
  int v = (DT_CFG_THEME >> 4) & 0x0F;
  if (DT_CFG_FLAGS & DT_FLAG_VF_B4) v |= 0x10;
  if (DT_CFG_BAND & 0x20) v |= 0x20;
  if (DT_CFG_BAND & 0x40) v |= 0x40;
  return v > 99 ? 99 : v;
}
static char *dt_cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }

// Cable Check loss table: one frequency per band
static const struct { const char *name; freq_t f; } dt_loss_tbl[] = {
  {"160m", 1850000}, {"80m", 3650000}, {"40m", 7150000}, {"20m", 14175000}, {"15m", 21225000},
  {"10m", 28500000}, {"6m", 50300000}, {"2m", 146000000}, {"1.25m", 223500000}, {"70cm", 440000000},
  {"LoRa 868", 868000000}, {"LoRa 915", 915000000},
};
#define DT_LOSS_TBL ((int)(sizeof dt_loss_tbl / sizeof dt_loss_tbl[0]))
#define DT_C_MPS      299792458.0f

// The main menu holds what a first-time user needs. Charts and tests that go deeper sit one
// level down, under Advanced, so new ones never crowd the first screen.
enum { M_CHECK, M_MULTI, M_TUNE, M_CABLE, M_SAVED, M_CAL, M_SETTINGS, M_ADV, M_COUNT };
#ifdef DT_LITEVNA
// The LiteVNA has the room for more tools (dt_tools.c): in the same order as T_MATCH...
enum { A_SWR, A_SMITH, A_RX, A_COAXT, A_MATCH, A_STUB, A_CHOKE, A_DIP, A_LC, A_S21, A_COUNT };
#else
enum { A_SWR, A_SMITH, A_RX, A_COAXT, A_COUNT };
#endif
#define DT_VERSION "DT-1.14"      // shown on the About screen (H4 and V2 builds)
#define DT_FV2_VERSION "V0.15"    // the NanoVNA-F V2 port's own version (the same number is in NANOVNA_F_V2/Makefile)
#define DT_LV_VERSION "V0.5"      // the LiteVNA 64 port's own version (the same number is in LITEVNA_64/Makefile)
#if defined(DT_FV2)
#ifdef DT_FV3                     // NanoVNA-F V3: its own version number (the same number is in NANOVNA_F_V2/Makefile)
#undef DT_FV2_VERSION
#define DT_FV2_VERSION "V0.2"
#define DT_FV2_NAME "NanoVNA-F V3 port "
#elif defined(DT_FV2_REVC)
#define DT_FV2_NAME "NanoVNA-F V2 Rev.C "
#else
#define DT_FV2_NAME "NanoVNA-F V2 port "
#endif
// About line with the screen ID added, filled in by the port at start-up (dt_fv2_set_lcd). The ID
// is what tells the F V2's different LCD panels apart, so it is the first thing to ask for in a report.
static char dt_fv2_about[56];
// callsign.txt from the update drive, for the main menu: read once at start-up (NANOVNA_F_V2/callsign.c).
// Longer files are ignored, as the stock firmware does.
#define DT_OWNER_MAX 50
static char dt_owner[DT_OWNER_MAX + 1];   // "" = none
static void dt_fv2_set_lcd(const uint8_t id[3]) {
  static const char base[] = DT_FV2_VERSION " \x80 LCD ", hex[] = "0123456789ABCDEF";
  char *q = dt_fv2_about;
  for (const char *b = DT_FV2_NAME; *b;) *q++ = *b++;
  for (const char *b = base; *b;) *q++ = *b++;
  for (int k = 0; k < 3; k++) { *q++ = hex[id[k] >> 4]; *q++ = hex[id[k] & 15]; }
  *q = 0;
}
#endif
// Settings entries
#if defined(DT_FV2)
// NanoVNA-F V2: no SD card, no H4 generator chip, firmware goes in through its own
// U-disk bootloader, and the screen has one way up. Entries past S_COUNT are never
// listed (their code stays as is); they reuse S_COUNT's number on, so every index
// stays inside M.items[].
enum { S_LANG, S_THEME, S_JOG, S_TOUCH, S_REF, S_ITU, S_ABOUT, S_COUNT, S_BRIGHT = S_COUNT, S_SCREEN, S_GEN, S_BACKUP, S_RESTORE, S_DFU };
#elif defined(DT_V2)
// V2_2: no dimmable backlight, no SD card, no H4 generator chip: those entries
// sit past S_COUNT, so they are never listed (their code stays as is). They
// start at S_COUNT's own number so the last one stays inside M.items[].
enum { S_LANG, S_THEME, S_SCREEN, S_JOG, S_TOUCH, S_REF, S_ITU, S_DFU, S_ABOUT, S_COUNT, S_BRIGHT = S_COUNT, S_GEN, S_BACKUP, S_RESTORE };
#else
enum { S_LANG, S_THEME, S_BRIGHT, S_SCREEN, S_JOG, S_TOUCH, S_REF, S_ITU, S_GEN, S_BACKUP, S_RESTORE, S_DFU, S_ABOUT, S_COUNT };
#endif

// ITU region code: FLAGS 0x04 = bit 0, BAND 0x80 = bit 1.
//   0 = Region 2 (virgin), 1 = Region 2 (0x04 alone is the old Classic Mode flag,
//   so units upgraded from DT-0.4/0.5 stay on Region 2), 2 = Region 1, 3 = Region 3
static int dt_itu_load(void) {
  int c = ((DT_CFG_FLAGS & DT_FLAG_ITU0) ? 1 : 0) | ((DT_CFG_BAND & DT_BAND_ITU1) ? 2 : 0);
  return c == 2 ? DT_ITU_R1 : c == 3 ? DT_ITU_R3 : DT_ITU_R2;
}
static void dt_itu_store(int r) {
  DT_CFG_FLAGS &= (uint8_t)~DT_FLAG_ITU0;
  DT_CFG_BAND &= (uint8_t)~DT_BAND_ITU1;
  if (r == DT_ITU_R1) DT_CFG_BAND |= DT_BAND_ITU1;
  else if (r == DT_ITU_R3) { DT_CFG_BAND |= DT_BAND_ITU1; DT_CFG_FLAGS |= DT_FLAG_ITU0; }
}

// Slovak names of things the shared tables (dt_analyzer.c, also used by DipStick Lite) keep in English
static const char *dt_bname(int b) {
  const char *n = dt_bands[b].name;
  if (dt_lang && !strcmp(n, "Airband")) return "Letecké";
  if (dt_lang && !strcmp(n, "Marine")) return "Námorné";
  return n;
}
static const char *dt_mode_tr(int mode) {
  const char *n = dt_mode_name(mode);
  if (dt_lang && !strcmp(n, "BAND")) return "PÁSMO";
  if (dt_lang && !strcmp(n, "DIGITAL")) return "DIGI";
  return n;
}
static const char *dt_itu_tr(int region) {
  static const char *const sk[3] = {"Oblasť 1", "Oblasť 2", "Oblasť 3"};
  const char *n = dt_itu_name(region);           // "Region 2"
  return dt_lang && n[7] >= '1' && n[7] <= '3' ? sk[n[7] - '1'] : n;
}
static const char *const dt_theme_sk[DT_THEME_COUNT] = {"DT", "NOC", "DEŇ", "FOSFOR", "PRE FARBOSLEPÝCH"};

typedef struct { const char *name, *span; freq_t lo, hi; uint8_t slot; } dt_calrange_t;
static const dt_calrange_t dt_cal_ranges[] = {
  {"HF ALL",    "1.5\x83" "31 MHz",    1500000,   31000000, 0},
  {"VHF/UHF",   "45\x83" "475 MHz",   45000000,  475000000, 1},
  {"LoRa/33cm", "800\x83" "1000 MHz", 800000000, 1000000000, 2},
#ifdef DT_V2
  {"1-3 GHz",   "1\x83" "3 GHz",       1000000000U, 3000000000U, 3},   // 23cm, ADS-B, 2.4 GHz
#ifdef DT_LITEVNA
  {"3-6.3 GHz", "3\x83" "6.3 GHz",     3000000000ULL, 6300000000ULL, 4},   // 6cm, Wi-Fi 5, FPV 5.8
};
#define DT_CAL_PRESETS 5
#else
};
#define DT_CAL_PRESETS 4
#endif
#define DT_CAL_BAND_SLOT (SAVEAREA_MAX - 1)   // "This band only" (5 slots on the SAA-2N)
#else
};
#define DT_CAL_PRESETS 3
#endif
static const char *dt_range_name(int i) {
  if (dt_lang && i == 0) return "HF VŠETKY";
  return dt_cal_ranges[i].name;
}

static const struct { const char *name, *span; uint8_t first, count; } dt_groups[] = {
  {"HF",             "160m\x83" "10m",   DT_BAND_HF_FIRST,   DT_BAND_VU_FIRST - DT_BAND_HF_FIRST},
  {"VHF / UHF",      "6m\x83" "23cm",    DT_BAND_VU_FIRST,   DT_BAND_LORA_FIRST - DT_BAND_VU_FIRST},
  {"LoRa / ISM",     "433 \x80 868 \x80 915", DT_BAND_LORA_FIRST, DT_BAND_SVC_FIRST - DT_BAND_LORA_FIRST},
#ifdef DT_LITEVNA
  {"Other services", "Air \x80 Marine \x80 GMRS \x80 CB", DT_BAND_SVC_FIRST, DT_BAND_MW_FIRST - DT_BAND_SVC_FIRST},
  {"Microwave",      "13cm \x80 6cm \x80 Wi-Fi \x80 FPV", DT_BAND_MW_FIRST, DT_BAND_COUNT - DT_BAND_MW_FIRST},
};
#define DT_GROUPS 5
#else
  {"Other services", "Air \x80 Marine \x80 GMRS \x80 CB", DT_BAND_SVC_FIRST, DT_BAND_COUNT - DT_BAND_SVC_FIRST},
};
#define DT_GROUPS 4
#endif
static const char *dt_group_name(int g) {
#ifdef DT_LITEVNA
  if (g == 4) return TR(dt_groups[4].name, "Mikrovlny");
#endif
  return g == 3 ? TR(dt_groups[3].name, "Iné služby") : dt_groups[g].name;
}
static const char *dt_group_span(int g) { return g == 3 ? TR(dt_groups[3].span, "Letecké \x80 Námorné \x80 GMRS \x80 CB") : dt_groups[g].span; }

#define DT_MULTI_MAX 10
static struct {
  bool active, dirty, have;
  uint8_t view, sel, group;
  uint8_t cal_range;               // 0..2 presets, 3 = this band only
  uint8_t cal_step, cal_done, cal_warn, cal_busy, cal_save_bad;
  dt_result_t res;
  // multi-band scan
  uint8_t multi_group, multi_busy, multi_n;
  uint8_t multi_state[DT_MULTI_MAX];   // 0 not scanned, 1 measured, 2 no calibration, 3 scanning
  float   multi_swr[DT_MULTI_MAX];
  freq_t  multi_f[DT_MULTI_MAX];
  // saved results
  uint16_t cmp_seq;                    // saved result drawn in Antenna Check, 0 = none
  uint8_t del_armed;                   // DELETE pressed once, press again to delete
  uint8_t sd_armed;                    // Restore pressed once, press again to restore
  const char *sd_msg;                  // result of the last SD backup / restore
  uint8_t band_save;                   // band changed with the arrows, not saved yet
  uint8_t chart, mk, mk_set;           // chart type, marker sample, marker placed by the user
  uint8_t help_from, help_sel;         // the screen a help page was opened from
  uint8_t dfu_armed;
  uint8_t about_taps;                  // taps on the About screen (easter egg at 5)                   // Settings > Firmware update pressed once
  // cable check
  uint8_t cab_busy, cab_nocal, cab_pick, cab_pick_sel;   // cab_pick: coax selector box is up
  // coax test: step 0 length, 1 open, 2 short, 3 results
  uint8_t cx_step, cx_lstep, cx_err, cx_busy;
  int16_t cx_len10;                    // real length in tenths of a foot or metre, 0 = not given
  float cx_z0;
  dt_cable_t cx;
  uint8_t vf_edit, vf_n, vf_d0, vf_d1, vf_key, vf_err;  // custom velocity factor: 0.XX
  dt_cable_t cab;
  float cab_loss_hf, cab_loss_vhf, cab_loss_band;
  float cab_tbl[DT_LOSS_TBL];          // loss per dt_loss_tbl entry, < 0 = not measured
  int8_t cab_band;                     // band whose loss is in cab_loss_band, -1 none
  systime_t band_time;                 // when it changed
  // tune mode
  freq_t tune_f;
  uint8_t tune_step, tune_have;
  int8_t tune_cal;                     // calibration slot covering tune_f, -1 none
  float tune_swr, tune_r, tune_x, tune_best;
  // frequency keypad (Tune Mode)
  char kp[DT_KP_LEN + 1];
  const char *kp_err;
} U;

static const freq_t dt_tune_steps[] = {100, 1000, 10000, 100000, 1000000};
#define DT_TUNE_STEPS (int)(sizeof dt_tune_steps / sizeof dt_tune_steps[0])

static dt_model_t M;
#ifdef DT_LITEVNA
#define DT_UMICRO "\xc2\xb5"                     // µ in UTF-8 (dt_fonts_sk.c has it)
static void dt_tool_model(void);                 // dt_tools.c, included further down
static void dt_tool_swept(void);
static void dt_tool_back(void);
#endif
static char dt_cal_name[16];
static char dt_multi_txt[DT_MULTI_MAX][20];

bool dt_ui_active(void) { return U.active; }

//------------------------------------------------------------------------------
// Helpers
//------------------------------------------------------------------------------
static int8_t dt_battery_pct(void) {
  int v = adc_vbat_read();
  if (v <= 0) return -1;
  int p = (v - 3200) * 100 / (4100 - 3200);
  return p < 0 ? 0 : p > 100 ? 100 : p;
}

static bool dt_cal_ok(void) { return (cal_status & CALSTAT_APPLY) != 0; }
// For the status bar: 1 calibrated, 2 a built-in starter (approximate), 0 none
static int dt_cal_state(void) { return !dt_cal_ok() ? 0 : current_props._reserved == DT_CAL_STARTER ? 2 : 1; }
// Any calibration made on this unit (not a built-in starter)?
static bool dt_own_cal(void) {
  for (int id = 0; id < SAVEAREA_MAX; id++) {
    const properties_t *p = get_properties(id);
    if (p && (p->_cal_status & CALSTAT_APPLY) && p->_reserved != DT_CAL_STARTER) return true;
  }
  return false;
}

// Name for a saved slot: preset name if it is one of ours, else "SLOT n"
static const char *dt_slot_name(int slot) {
  static char buf[8];
  if (slot < 0) return NULL;
  { const properties_t *p = get_properties(slot);
    if (p && p->_reserved == DT_CAL_STARTER) return TR("STARTER", "ZÁKLADNÁ"); }
  for (int i = 0; i < DT_CAL_PRESETS; i++)
    if (dt_cal_ranges[i].slot == slot) {
      const properties_t *p = get_properties(slot);
      if (p && p->_cal_frequency0 == dt_cal_ranges[i].lo && p->_cal_frequency1 == dt_cal_ranges[i].hi)
        return dt_range_name(i);
    }
  const properties_t *p = get_properties(slot);
  if (p && p->_reserved == DT_CAL_IMPORTED) return TR("IMPORTED", "PRENESENÁ");
  if (p && p->_reserved == DT_CAL_FROM_SD) return TR("FROM SD", "ZO SD");
  memcpy(buf, "SLOT ", 5);
  dt_fmt_uint(buf + 5, slot);
  return buf;
}

static void dt_view_range(int b, freq_t *lo, freq_t *hi) {
  freq_t m = (dt_band_hi(b) - dt_band_lo(b)) / 2;
  *lo = dt_band_lo(b) - m;
  *hi = dt_band_hi(b) + m;
}

static void dt_tune_leave(void);
static void dt_kp_back(void);
static int dt_sd_restore(uint8_t mark);
static float dt_cx_len_m(void);
static bool dt_cx_vf_ok(void);
static void dt_go(uint8_t view, uint8_t sel) {
  if (view != U.view) DT_LOG("view %d -> %d", U.view, view);
  if (U.view == V_TUNE && view != V_TUNE && view != V_KEYPAD && view != V_HELP) dt_tune_leave();   // keypad and help stay in Tune Mode
#ifdef DT_LITEVNA
  if (U.view == V_TOOL && view != V_TOOL && view != V_KEYPAD && view != V_HELP) dt_tune_leave();   // the same for the tools
#endif
  U.cab_pick = 0;
  U.vf_edit = 0;
  U.about_taps = 0;
  U.view = view;
  U.sel = sel;
  U.dirty = true;
}

static void dt_save_config(void) { config_save(); }

static void dt_set_keys(const char *a, const char *b, const char *c, const char *d) {
  M.keys[0] = a; M.keys[1] = b; M.keys[2] = c; M.keys[3] = d; M.keys[4] = NULL;
}

static void dt_apply_rotation(void) {
  lcd_set_rotation((DT_CFG_FLAGS & DT_FLAG_ROT_ALT) ? DT_ROT_PORTRAIT_ALT : DT_ROT_PORTRAIT);
}

static void dt_restore_landscape(void) {
#ifdef __FLIP_DISPLAY__
  lcd_set_flip(VNA_MODE(VNA_MODE_FLIP_DISPLAY));
#else
  lcd_set_rotation(0);
#endif
}

//------------------------------------------------------------------------------
// Saved results: up to DT_SAVED_MAX records in one flash page, oldest first.
// Read straight from flash (no RAM copy); every change rewrites the page,
// built in spi_buffer, which is free outside of drawing.
//------------------------------------------------------------------------------
#define DT_SAVED_MAX   10
#define DT_SAVED_MAGIC 0xD75Au
typedef struct {
  uint16_t magic, seq;
  uint8_t band, curve_n;
  uint16_t swr100;
  freq_t f_dip, f0, f1;
  uint16_t curve[DT_CURVE_MAX];         // SWR x100, 65535 = off scale
  uint16_t check;
  uint16_t pad;
} dt_saved_t;

#ifndef DT_SAVED_AREA                   // the PC simulator brings its own
#define DT_SAVED_AREA     ((const dt_saved_t *)DT_RESULTS_ADDR)
#define DT_SAVED_WRITE(buf) flash_program_half_word_buffer((uint16_t *)DT_RESULTS_ADDR, (uint16_t *)(buf), DT_RESULTS_SIZE)
#endif

_Static_assert(DT_SAVED_MAX * sizeof(dt_saved_t) <= DT_RESULTS_SIZE, "saved results must fit one page");
_Static_assert(DT_RESULTS_SIZE <= sizeof spi_buffer, "spi_buffer holds the page image");

static uint16_t dt_saved_sum(const dt_saved_t *r) {
  const uint16_t *w = (const uint16_t *)r;
  uint16_t sum = 0x5AD7;
  for (unsigned i = 0; i < offsetof(dt_saved_t, check) / 2; i++) sum = (uint16_t)(sum * 31 + w[i]);
  return sum;
}

static bool dt_saved_ok(const dt_saved_t *r) {
  return r->magic == DT_SAVED_MAGIC && r->check == dt_saved_sum(r) && r->band < DT_BAND_COUNT &&
         r->curve_n <= DT_CURVE_MAX;
}

// Records are kept packed from the start of the page
static int dt_saved_count(void) {
  int n = 0;
  while (n < DT_SAVED_MAX && dt_saved_ok(&DT_SAVED_AREA[n])) n++;
  return n;
}

static const dt_saved_t *dt_saved_find(uint16_t seq) {
  int n = dt_saved_count();
  for (int i = 0; i < n; i++) if (DT_SAVED_AREA[i].seq == seq) return &DT_SAVED_AREA[i];
  return NULL;
}

// Build the page image in spi_buffer from the old records except `skip`
// (-1 none). Returns the number copied; the next record slot is free.
static int dt_saved_image(int skip) {
  dt_saved_t *img = (dt_saved_t *)spi_buffer;
  memset(img, 0xFF, DT_RESULTS_SIZE);
  int n = dt_saved_count(), k = 0;
  for (int i = 0; i < n; i++) if (i != skip) img[k++] = DT_SAVED_AREA[i];
  return k;
}

static void dt_saved_delete(int i) {
  dt_saved_image(i);
  DT_SAVED_WRITE(spi_buffer);
}

// Save the current Antenna Check result; returns its list position or -1
static int dt_saved_add(void) {
  if (!U.have || !(U.res.flags & DTM_VALID) || (U.res.flags & DTM_OPEN) || dt_band < 0) return -1;
  int n = dt_saved_count();
  uint16_t seq = 0;
  for (int i = 0; i < n; i++) if (DT_SAVED_AREA[i].seq > seq) seq = DT_SAVED_AREA[i].seq;
  int k = dt_saved_image(n >= DT_SAVED_MAX ? 0 : -1);   // full: the oldest goes
  dt_saved_t *r = (dt_saved_t *)spi_buffer + k;          // built in place, no RAM copy
  memset(r, 0, sizeof *r);
  r->magic = DT_SAVED_MAGIC; r->seq = (uint16_t)(seq + 1) ? (uint16_t)(seq + 1) : 1;   // 0 means none
  r->band = dt_band; r->f_dip = U.res.f_dip; r->f0 = frequency0; r->f1 = frequency1;
  r->swr100 = U.res.swr < 600.0f ? (uint16_t)(U.res.swr * 100.0f + 0.5f) : 65535;
  int pts = sweep_points < DT_CURVE_MAX ? sweep_points : DT_CURVE_MAX;
  for (int i = 0; i < pts; i++) {
    float v = dt_swr_point(i * (sweep_points - 1) / (pts - 1));
    r->curve[i] = v < 600.0f ? (uint16_t)(v * 100.0f + 0.5f) : 65535;
  }
  r->curve_n = pts;
  r->check = dt_saved_sum(r);
  DT_SAVED_WRITE(spi_buffer);
  return k;
}

// "1.20 · 14.050" for a record (MHz, like the multi-band scan)
static void dt_saved_text(char *t, const dt_saved_t *r) {
  if (r->swr100 >= 999) { strcpy(t, TR("HIGH", "VYSOKÉ")); return; }
  char *p = dt_fmt_fixed(t, r->swr100 / 100.0f, 2);
  *p++ = ' '; *p++ = '\x80'; *p++ = ' ';
  dt_fmt_fixed(p, r->f_dip / 1e6f, r->f_dip >= 100000000 ? 2 : 3);
}

//------------------------------------------------------------------------------
// Model building
//------------------------------------------------------------------------------
static const char *const dt_menu_notes[] = {
  "Big SWR at your target, best SWR, 2:1 width and a trim hint for the chosen band.",
  "Best SWR in every band of a group, one sweep each. Good for multiband antennas.",
  "One frequency, live: SWR, impedance and L or C. For adjusting a tuner, a whip or a match.",
  "Length, loss and open or shorted far end of a coax run. Leave the far end open.",
  "Results you saved in Antenna Check. Lay one over a live sweep to see what changed.",
  "Step-by-step open, short and load calibration on PORT 1.",
  "Theme, brightness, screen orientation, jog direction, touch calibration and SD backup.",
#ifdef DT_LITEVNA
  "Charts, Coax Test and tools: matching, stubs, chokes, a dip meter, coils and capacitors.",
#else
  "Charts across the band and Coax Test, for when you want more than the SWR number.",
#endif
};
static const char *const dt_menu_notes_sk[] = {
  "Veľké SWR na vašom cieli, najlepšie SWR, šírka 2:1 a rada, či anténu skrátiť alebo predĺžiť.",
  "Najlepšie SWR v každom pásme skupiny, jedno po druhom. Dobré pre viacpásmové antény.",
  "Jedna frekvencia naživo: SWR, impedancia a L alebo C. Na ladenie tunera alebo antény.",
  "Dĺžka, útlm a voľný či skratovaný koniec kábla. Druhý koniec nechajte voľný.",
  "Výsledky uložené v Kontrole antény. Porovnajte ich so živým meraním a uvidíte zmenu.",
  "Kalibrácia krok za krokom: OPEN, SHORT a LOAD na PORT 1.",
  "Jazyk, téma, jas, otočenie obrazovky, smer kolieska, kalibrácia dotyku a záloha na SD.",
#ifdef DT_LITEVNA
  "Grafy, Impedancia kábla a nástroje: prispôsobenie, úseky kábla, tlmivky, dipmeter, cievky a kondenzátory.",
#else
  "Grafy v celom pásme a Impedancia kábla, keď chcete viac než číslo SWR.",
#endif
};
_Static_assert(sizeof dt_menu_notes / sizeof dt_menu_notes[0] == M_COUNT, "one note per main menu entry");
_Static_assert(sizeof dt_menu_notes_sk / sizeof dt_menu_notes_sk[0] == M_COUNT, "one Slovak note per main menu entry");
static const char *const dt_adv_notes[] = {
  "SWR across the band with a marker. Jog moves it, tap the chart to jump.",
  "Impedance on the Smith chart, with the 2:1 circle and a marker.",
  "Resistance and reactance across the band, with a marker.",
  "A cable's impedance (Z0) from open and shorted readings, and its VF if you know the length.",
#ifdef DT_LITEVNA
  "The coil and capacitor that match an antenna to 1:1, with a picture of where they go.",
  "How long to cut a quarter- or half-wave piece of coax, then how much more to cut off.",
  "A common-mode choke's impedance on every HF band: good, OK or weak.",
  "A wire loop on PORT 1 finds the resonance of a trap or tuned circuit nearby.",
  "A coil's inductance or a capacitor's value at a frequency you pick.",
  "Loss through a filter, cable or attenuator, from PORT 1 to PORT 2.",
#endif
};
static const char *const dt_adv_notes_sk[] = {
  "SWR v celom pásme so značkou. Koliesko ju posúva, ťuknutím do grafu skočí.",
  "Impedancia na Smithovom diagrame, s kruhom 2:1 a značkou.",
  "Odpor a reaktancia v celom pásme, so značkou.",
  "Impedancia kábla (Z0) z merania voľného a skratovaného konca, aj VF, ak poznáte dĺžku.",
#ifdef DT_LITEVNA
  "Cievka a kondenzátor, ktoré anténu prispôsobia na 1:1, s obrázkom, kam patria.",
  "Koľko odrezať na štvrť- alebo polvlnový kus kábla, a potom koľko ešte ubrať.",
  "Impedancia tlmivky proti súfázovému prúdu na každom pásme HF: dobrá, OK alebo slabá.",
  "Slučka z drôtu na PORT 1 nájde rezonanciu odlaďovača alebo ladeného obvodu.",
  "Indukčnosť cievky alebo kapacita kondenzátora pri frekvencii, ktorú zvolíte.",
  "Útlm filtra, kábla alebo atenuátora, z PORT 1 do PORT 2.",
#endif
};
_Static_assert(sizeof dt_adv_notes / sizeof dt_adv_notes[0] == A_COUNT, "one note per Advanced entry");
_Static_assert(sizeof dt_adv_notes_sk / sizeof dt_adv_notes_sk[0] == A_COUNT, "one Slovak note per Advanced entry");

// Help pages: '#' starts a heading line, '\n' a new paragraph
static const char *dt_help_text_sk(uint8_t view) {
  switch (view) {
  case V_ADV:      return "#ROZŠÍRENÉ\nTu je viac než jedno číslo SWR: SWR, Smithov diagram a R + jX v celom pásme, každý so značkou, a Impedancia kábla.\n"
                          "Na kontrolu antény nič z toho netreba, na to je Kontrola antény. SPÄŤ vás vráti do hlavného menu.";
  case V_MENU:     return
#if defined(DT_LITEVNA)
                          "#OVLÁDANIE\nKliknutím kolieska doľava alebo doprava sa posúvate. Podržte ho vpravo na otvorenie, vľavo na návrat. Kde sa píše stlačte koliesko, podržte ho vpravo.\n"
                          "Môžete aj ťukať na riadky a tlačidlá dole. Ťuknite na nadpis s ? a uvidíte pomoc.\n"
#elif defined(DT_FV2)
                          "#OVLÁDANIE\nĽavé a pravé tlačidlo posúvajú (podržaním ďalej), stredné otvára. Podržaním stredného sa vrátite. Kde sa píše koliesko, myslia sa tieto tlačidlá.\n"
                          "Môžete aj ťukať na riadky a tlačidlá dole. Ťuknite na nadpis s ? a uvidíte pomoc.\n"
#else
                          "#OVLÁDANIE\nKolieskom sa posúvate (podržaním ďalej), stlačením otvárate. Podržaním stlačeného sa vrátite.\n"
                          "Môžete aj ťukať na riadky a tlačidlá dole. Ťuknite na nadpis s ? a uvidíte pomoc.\n"
#endif
#ifdef DT_V2
                          "#PRVÉ SPUSTENIE\nKalibrujte raz pre každý rozsah dielmi OPEN, SHORT a LOAD z balenia. Dovtedy hodnotám neverte.";
#else
                          "#PRVÉ SPUSTENIE\nKalibrujte raz pre každý rozsah dielmi OPEN, SHORT a LOAD z balenia. Dovtedy dávajú vstavané ZÁKLADNÉ kalibrácie len hrubé hodnoty.";
#endif
  case V_CHECK:    return "#KONTROLA ANTÉNY\nVeľké číslo je SWR na vašom CIELI: DOBRÉ, OK alebo VYSOKÉ, aj v hviezdach. NAJLEPŠIE SWR je najnižší bod merania a kde je.\n"
                          "#CIEĽ A MÓD\nMÓD je, na čo pásmo použijete (CW, DIGI, SSB, AM, FM). CIEĽ sa presunie do stredu tej časti pásma podľa vašej oblasti ITU.\n"
                          "Stlačte koliesko alebo ťuknite na MÓD pre ďalší. Ťuknite na CIEĽ a vráti sa do stredu, koliesko ho posúva.\n"
                          "#SKRACOVANIE\nSKRÁŤTE: minimum je pod cieľom, anténa je dlhá. PREDĹŽTE: je krátka.\n"
                          "#TLAČIDLÁ\nŠípky menia pásmo, PÁSMO otvorí zoznam, ULOŽIŤ odloží výsledok na porovnanie.";
  case V_MULTI:    return "#VIAC PÁSIEM\nZmeria postupne každé pásmo skupiny a ukáže najlepšie SWR a jeho frekvenciu. Dobré pre viacpásmové dipóly, EFHW a vertikály.\n"
                          "SKUPINA vyberie HF, VHF/UHF, LoRa alebo iné služby. Vyberte pásmo a otvorí sa v Kontrole antény.";
  case V_COAXT:    return "#IMPEDANCIA KÁBLA\nZmeria impedanciu kábla (Z0) a ak poznáte jeho dĺžku, aj činiteľ skrátenia (VF). Hodí sa na neoznačené a domáce káble.\n"
                          "Merajte s voľným, potom so skratovaným koncom: Z0 = odmocnina z (Z voľný x Z skrat), dĺžku ani VF netreba. Treba HF kalibráciu (a VHF/UHF pre krátke káble).\n"
                          "POUŽIŤ VF uloží zmerané VF ako vlastné VF pre Kontrolu kábla.";
  case V_TUNE:     return "#LADENIE\nJedna frekvencia, meraná naživo: na ladenie tunera, prispôsobenia alebo antény, kým sa pozeráte.\n"
                          "FREKV. (alebo ťuknutie na frekvenciu) ju zadá. Koliesko a " MINUS " / + ju posúvajú o KROK. Biela čiara na ukazovateli je najlepšie SWR odvtedy, čo ste tu.";
  case V_CABLE:    return "#KONTROLA KÁBLA\nPripojte kábel na PORT 1, druhý koniec nechajte voľný (nič na ňom). Stlačte KÁBEL, ťuknite na typ alebo VLASTNÝ, potom MERAŤ.\n"
                          "Dĺžka vychádza z činiteľa skrátenia kábla, preto záleží na správnom type.\n"
                          "Útlm je jedným smerom, celým káblom: na naposledy použitom pásme a pre každé pásmo pod ÚTLM. Riadky LoRa potrebujú kalibráciu LoRa / 33cm.\n"
                          "Ak je na konci SKRAT, dĺžka je vzdialenosť k nemu: hľadajte tam skrat alebo stlačené miesto.";
  case V_CHART:    return "#GRAFY\nSWR, Smith a R + jX v celom pásme. Koliesko posúva značku, alebo ťuknite do grafu. Hodnoty značky sú hore.\nStlačte koliesko alebo GRAF pre ďalší graf. Šípky menia pásmo.\n"
                          "Na Smithovom diagrame je zelený kruh SWR 2:1: vnútri je SWR pod 2.";
  case V_SAVED:    return "#ULOŽENÉ\nVýsledky uložené v Kontrole antény. Vyberte jeden a jeho krivka sa ukáže pod živým meraním: uvidíte, čo urobila posledná zmena.";
  case V_SETTINGS: return "#NASTAVENIA\nReferencia 75 " OHM " je pre TV káble a 75 " OHM " antény: SWR a Smithov diagram sa počítajú voči 75 " OHM ". Kalibrujte bežnou 50 " OHM " LOAD.\n"
                          "#OBLASŤ ITU\nVyberá pásmový plán IARU pre ciele MÓDU a okraje pásiem, ktoré sa líšia (40m, 80m, 160m, 2m, 70cm). Európa je Oblasť 1.\n"
#ifndef DT_V2
                          "#SD KARTA\nZáloha na SD skopíruje všetky kalibrácie do priečinka DIPSTICK na karte."
#endif
                          ;
  }
  return NULL;
}

static const char *dt_help_text_en(uint8_t view) {
  switch (view) {
  case V_ADV:      return "#ADVANCED\nThe screens here show more than the one SWR number: SWR, the Smith chart and R + jX across the band, each with a marker, and Coax Test for a cable's impedance.\n"
                          "Nothing here is needed to check an antenna. Antenna Check does that. Hold the push, or press BACK, to return to the main menu.";
  case V_MENU:     return
#if defined(DT_LITEVNA)
                          "#GETTING AROUND\nClick the jog left or right to move. Hold it right to open, hold it left to go back. Where a page says push the jog, hold it right.\n"
                          "You can also tap rows and the keys along the bottom. Tap a title with a ? for its help page.\n"
#elif defined(DT_FV2)
                          "#GETTING AROUND\nThe left and right keys move (hold one to keep going), the middle key opens. Hold the middle key to go back. Where a screen says jog, it means those keys.\n"
                          "You can also tap rows and the keys along the bottom. Tap a title with a ? for its help page.\n"
#else
                          "#GETTING AROUND\nRoll the jog to move (hold it to keep going), push it to open. Hold the push to go back. You can also tap rows and the keys along the bottom. Tap a title with a ? for its help page.\n"
#endif
#ifdef DT_V2
                          "#FIRST TIME\nCalibrate once per range with the OPEN, SHORT and LOAD from the box. Until then no reading can be trusted.";
#else
                          "#FIRST TIME\nCalibrate once per range with the OPEN, SHORT and LOAD from the box. Until then the built-in STARTER calibrations give rough readings.";
#endif
  // (a paragraph must stay under 200 characters, and a page must fit above the keys: the simulator checks both)
  case V_CHECK:    return "#ANTENNA CHECK\nThe big number is the SWR at your TARGET, rated GOOD / OK / HIGH and in stars. BEST SWR is the lowest point of the sweep and where it is.\n"
                          "#TARGET AND MODE\nMODE is what you'll use the band for (CW, DIGITAL, SSB, AM, FM). TARGET moves to the middle of that part of the band plan for your ITU region (Settings).\n"
                          "Push the jog or tap MODE for the next mode. Tap TARGET to centre it again, or roll the jog to nudge it.\n"
                          "#TRIMMING\nSHORTEN: the dip is below your target, so the antenna is too long. LENGTHEN: it is too short.\n"
                          "#KEYS\nThe arrows step bands, BAND opens the list, SAVE keeps the result to compare later.";
  case V_MULTI:    return "#MULTI-BAND SCAN\nSweeps every band of a group, one at a time, and shows the best SWR and its frequency in each. Good for fan dipoles, EFHWs and verticals.\nGROUP picks HF, VHF/UHF, LoRa or other services. Select a band to open it in Antenna Check.";
  case V_COAXT:    return "#COAX TEST\nMeasures a cable's impedance (Z0) and, if you know its real length, its velocity factor (VF). Handy for unmarked coax and home-made lines.\n"
                          "Measure with the far end open, then shorted: Z0 = square root of (Z open x Z short), so it needs no length or VF. Needs the HF calibration (and VHF/UHF for short cables).\n"
                          "USE VF saves the measured VF as Cable Check's custom VF.";
  case V_TUNE:     return "#TUNE MODE\nOne frequency, measured live: for adjusting a tuner, a matching network or a whip while you watch.\n"
                          "FREQ (or tap the frequency) to type one in. The jog and " MINUS " / + move it by the STEP. The white line on the meter is the best SWR seen since you arrived.";
  case V_CABLE:    return "#CABLE CHECK\nConnect the coax to PORT 1 with the far end open (nothing on it). Press COAX, tap a cable or press CUSTOM, then press MEASURE.\n"
                          "Length comes from the coax's velocity factor, so the right type matters.\n"
                          "Loss is one way through the whole run: on the band you last used, and for every band under TABLE. The LoRa rows need a LoRa / 33cm calibration.\n"
                          "If the far end reads as a SHORT, the length shown is the distance to it: look for a short or a crushed spot there.";
  case V_CHART:    return "#CHARTS\nSWR, Smith and R + jX across the band. Roll the jog to move the marker or tap the chart; its readings are at the top.\nPush the jog or press CHART for the next chart. The arrows step bands.\n"
                          "On the Smith chart the green circle is SWR 2:1: inside it is under 2.";
  case V_SAVED:    return "#SAVED RESULTS\nResults you saved in Antenna Check. Select one to lay its curve under a live sweep and see what your last change did.";
  case V_SETTINGS: return "#SETTINGS\nReference 75 " OHM " is for TV coax and 75 " OHM " antennas: SWR and the Smith chart are worked out against 75 " OHM ". Calibrate with your normal 50 " OHM " LOAD as usual.\n"
                          "#ITU REGION\nPicks the IARU band plan for Antenna Check MODE targets and for band edges that differ by region (40m, 80m, 160m, 2m, 70cm). Region 2 is the Americas default.\n"
#ifndef DT_V2
                          "#SD CARD\nBack up to SD copies every calibration to the card's DIPSTICK folder."
#endif
                          ;
  }
  return NULL;
}
#ifdef DT_LITEVNA
static const char *dt_tool_help(void);
static const char *dt_help_text(uint8_t view) { return view == V_TOOL ? dt_tool_help() : dt_lang ? dt_help_text_sk(view) : dt_help_text_en(view); }
#else
static const char *dt_help_text(uint8_t view) { return dt_lang ? dt_help_text_sk(view) : dt_help_text_en(view); }
#endif

static void dt_build_model(void) {
  dt_lang = (DT_CFG_THEME & DT_THEME_SK) != 0;
  memset(&M, 0, sizeof M);
  M.theme = DT_THEME_IDX;
  M.battery = dt_battery_pct();
  M.cal = -1;
  M.sel = U.sel;
  M.z75 = (DT_CFG_FLAGS & DT_FLAG_Z75) != 0;
  M.help = dt_help_text(U.view) != NULL;
  switch (U.view) {
  case V_HELP:
    M.screen = DT_SCR_HELP; M.title = TR("HELP", "POMOC");
    M.note = dt_help_text(U.help_from);
    M.help = 0;
    dt_set_keys(TR("BACK", "SPÄŤ"), NULL, NULL, NULL);
    break;
  case V_MENU: {
    static const char *const labels[2][M_COUNT] = {
      {"Antenna Check", "Multi-band Scan", "Tune Mode", "Cable Check", "Saved Results", "Calibrate", "Settings", "Advanced"},
      {"Kontrola antény", "Viac pásiem", "Ladenie", "Kontrola kábla", "Uložené", "Kalibrácia", "Nastavenia", "Rozšírené"}};
    bool any_cal = dt_own_cal();                   // starters alone still say START HERE
    M.screen = DT_SCR_MENU; M.title = TR("MAIN MENU", "HLAVNÉ MENU"); M.numbered = 1;
    M.cal = dt_cal_state();
    for (int i = 0; i < M_COUNT; i++) M.items[i].label = labels[dt_lang][i];
    M.items[M_CHECK].value = dt_band >= 0 ? dt_bname(dt_band) : NULL;
    M.items[M_MULTI].value = dt_group_name(U.multi_group);
    M.items[M_TUNE].value = TR("one freq", "1 frekvencia");
    M.items[M_CABLE].value = dt_vf_on() ? TR("Custom", "Vlastný") : dt_coax[DT_COAX_IDX].name;
    { static char cnt[16]; int n = dt_saved_count();
      if (n) { char *p = dt_fmt_uint(cnt, n); strcpy(p, TR(" saved", " uložené")); M.items[M_SAVED].value = cnt; }
      else M.items[M_SAVED].value = TR("none", "žiadne"); }
#ifdef DT_LITEVNA
    M.items[M_ADV].value = TR("charts, tools", "grafy, nástroje");
#else
    M.items[M_ADV].value = TR("charts, coax", "grafy, kábel");
#endif
    M.items[M_CAL].value = !any_cal ? TR("START HERE", "ZAČNITE TU") : dt_cal_state() == 1 ? "OK" : TR("NEEDED", "TREBA");
    M.items[M_CAL].value_good = any_cal && dt_cal_state() == 1;
    M.items[M_CAL].value_warn = !M.items[M_CAL].value_good;
    M.n_items = M_COUNT;
#ifdef DT_FV2
    if (dt_owner[0]) M.owner = dt_owner;
#endif
    M.note = !any_cal ? (dt_any_cal_slot() >= 0
                          ? TR("Starter calibrations let you measure now, roughly. Calibrate with your kit for real accuracy: about a minute per range.",
                               "Základné kalibrácie vám dovolia merať hneď, približne. Pre presnosť kalibrujte svojou súpravou: asi minúta na rozsah.")
                          : TR("No calibration saved yet. Start with Calibrate: it takes about a minute and you only do it once.",
                               "Ešte nie je uložená žiadna kalibrácia. Začnite Kalibráciou: trvá asi minútu a robí sa len raz."))
                      : (dt_lang ? dt_menu_notes_sk : dt_menu_notes)[U.sel < M_COUNT ? U.sel : 0];
    dt_set_keys(TR("UP", "HORE"), TR("DOWN", "DOLE"), TR("BACK", "SPÄŤ"), TR("OPEN", "OTVORIŤ"));
    break;
  }
  case V_ADV: {
#ifdef DT_LITEVNA
    static const char *const labels[2][A_COUNT] = {
      {"SWR Chart", "Smith Chart", "R + jX Chart", "Coax Test", "Matching", "Cut a Stub", "Choke Test", "Dip Meter", "Coil / Capacitor", "Filter / Loss"},
      {"Graf SWR", "Smithov diagram", "Graf R + jX", "Impedancia kábla", "Prispôsobenie", "Rezanie úseku", "Test tlmivky", "Dipmeter", "Cievka / kondenzátor", "Filter / útlm"}};
#else
    static const char *const labels[2][A_COUNT] = {{"SWR Chart", "Smith Chart", "R + jX Chart", "Coax Test"},
                                                   {"Graf SWR", "Smithov diagram", "Graf R + jX", "Impedancia kábla"}};
#endif
    M.screen = DT_SCR_MENU; M.title = TR("ADVANCED", "ROZŠÍRENÉ"); M.numbered = 1;
    M.cal = dt_cal_state();
    for (int i = 0; i < A_COUNT; i++) M.items[i].label = labels[dt_lang][i];
    M.items[A_SWR].value = M.items[A_SMITH].value = M.items[A_RX].value = dt_band >= 0 ? dt_bname(dt_band) : NULL;
    M.items[A_COAXT].value = "Z0, VF";
#ifdef DT_LITEVNA
    M.items[A_MATCH].value = TR("L-network", "článok L");
    M.items[A_STUB].value = TR("1/4, 1/2 wave", "1/4, 1/2 vlny");
    M.items[A_CHOKE].value = "1.8\x83" "30 MHz";
    M.items[A_DIP].value = TR("loop on PORT 1", "slučka na PORT 1");
    M.items[A_LC].value = DT_UMICRO "H, pF";
    M.items[A_S21].value = "PORT 1 \x83 2";
#endif
    M.n_items = A_COUNT;
    M.note = (dt_lang ? dt_adv_notes_sk : dt_adv_notes)[U.sel < A_COUNT ? U.sel : 0];
    dt_set_keys(TR("UP", "HORE"), TR("DOWN", "DOLE"), TR("BACK", "SPÄŤ"), TR("OPEN", "OTVORIŤ"));
    break;
  }
  case V_CHECK: {
    M.screen = DT_SCR_CHECK; M.title = TR("ANTENNA CHECK", "KONTROLA ANTÉNY");
    M.band = dt_band >= 0 ? dt_bname(dt_band) : NULL;
    M.cal = dt_cal_state();
    M.uncal = !dt_cal_ok();
    const dt_saved_t *ref = U.cmp_seq ? dt_saved_find(U.cmp_seq) : NULL;
    if (!ref || ref->band != dt_band) { ref = NULL; U.cmp_seq = 0; }
    dt_set_keys(DT_KEY_DOWN, ref ? TR("CLEAR", "ZRUŠIŤ") : TR("BAND", "PÁSMO"), DT_KEY_UP, M.uncal ? TR("CAL", "KAL") : TR("SAVE", "ULOŽIŤ"));
    M.keys[4] = "MENU";
    if (ref) {
      static char title[16], lbl[24];
      strcpy(title, TR("COMPARE #", "POROVNANIE #")); dt_fmt_uint(title + strlen(title), ref->seq);
      M.title = title;
      strcpy(lbl, TR("was ", "predtým ")); dt_saved_text(lbl + strlen(lbl), ref);
      M.ref_curve = ref->curve; M.ref_n = ref->curve_n; M.ref_f0 = ref->f0; M.ref_f1 = ref->f1; M.ref_label = lbl;
    }
    M.f0 = frequency0; M.f1 = frequency1;
    M.target = dt_target_freq ? dt_target_freq : get_sweep_frequency(ST_CENTER);
    M.mode = dt_band >= 0 ? dt_mode_tr(dt_mode) : NULL;
    if (dt_band >= 0) { M.band_lo = dt_band_lo(dt_band); M.band_hi = dt_band_hi(dt_band); }
    if (U.have) {
      M.flags = U.res.flags; M.swr = U.res.swr; M.r = U.res.r; M.x = U.res.x;
      M.f_dip = U.res.f_dip; M.bw = U.res.bw_hi - U.res.bw_lo;
      dt_at_freq(M.target, &M.t_swr, &M.t_r, &M.t_x);
      // Stars rate the SWR at the target: that's where you'll operate
      if ((U.res.flags & DTM_VALID) && !(U.res.flags & DTM_OPEN) && !M.uncal) M.stars = dt_stars(M.t_swr);   // no stars for rough readings
      if (M.band_hi > M.band_lo) { M.swr_edge_lo = dt_swr_at_freq(M.band_lo); M.swr_edge_hi = dt_swr_at_freq(M.band_hi); }
      int n = sweep_points < DT_CURVE_MAX ? sweep_points : DT_CURVE_MAX;
      for (int i = 0; i < n; i++) M.curve[i] = dt_swr_point(i * (sweep_points - 1) / (n - 1));
      M.curve_n = n;
    }
    break;
  }
  case V_MULTI: {
    int first = dt_groups[U.multi_group].first;
    M.screen = DT_SCR_LIST; M.title = TR("MULTI-BAND SCAN", "VIAC PÁSIEM");
    for (int i = 0; i < U.multi_n; i++) {
      M.items[i].label = dt_bname(first + i);
      char *t = dt_multi_txt[i];
      switch (U.multi_state[i]) {
        case 1: {
          if (!(U.multi_swr[i] < 5.0f)) {                  // no usable dip in this band
            M.items[i].value = TR("HIGH", "VYSOKÉ"); M.items[i].value_warn = 1;
            break;
          }
          char *p = dt_fmt_fixed(t, U.multi_swr[i], 2);
          *p++ = ' '; *p++ = '\x80'; *p++ = ' ';
          dt_fmt_fixed(p, U.multi_f[i] / 1e6f, U.multi_f[i] >= 100000000 ? 2 : 3);
          M.items[i].value = t;
          M.items[i].value_good = U.multi_swr[i] <= 1.5f;
          M.items[i].value_warn = U.multi_swr[i] > 2.0f;
          M.items[i].stars = dt_stars(U.multi_swr[i]);
          break;
        }
        case 2: M.items[i].value = TR("NO CAL", "BEZ KAL"); M.items[i].value_warn = 1; break;
        case 3: M.items[i].value = TR("scanning...", "meriam..."); break;
        default: M.items[i].value = "-"; break;
      }
    }
    M.n_items = U.multi_n;
    M.note = U.multi_busy ? TR("Scanning, one band at a time...", "Meriam, jedno pásmo po druhom...") :
             TR("Best SWR and its frequency in MHz. Select a band to tune it. GROUP picks HF, VHF/UHF, LoRa or other.",
                "Najlepšie SWR a jeho frekvencia v MHz. Vyberte pásmo a nalaďte ho. SKUPINA vyberie HF, VHF/UHF, LoRa alebo iné.");
    dt_set_keys(TR("GROUP", "SKUPINA"), TR("SCAN", "MERAŤ"), TR("BACK", "SPÄŤ"), TR("OPEN", "OTVORIŤ"));
    break;
  }
  case V_GROUPS:
    M.screen = DT_SCR_LIST; M.title = TR("BANDS", "PÁSMA");
    for (int i = 0; i < DT_GROUPS; i++) { M.items[i].label = dt_group_name(i); M.items[i].value = dt_group_span(i); }
    M.n_items = DT_GROUPS;
    M.note = TR("Pick a group, then a band. Bands without a calibration go straight to the calibration steps.",
                "Vyberte skupinu, potom pásmo. Pásmo bez kalibrácie vás pošle rovno na kalibráciu.");
    dt_set_keys(TR("UP", "HORE"), TR("DOWN", "DOLE"), TR("BACK", "SPÄŤ"), TR("SELECT", "VYBRAŤ"));
    break;
  case V_BANDS: {
    M.screen = DT_SCR_LIST; M.title = dt_group_name(U.group);
    int first = dt_groups[U.group].first, n = dt_groups[U.group].count;
    for (int i = 0; i < n && i < DT_LIST_MAX; i++) {
      int slot = dt_band_cal_slot(first + i);
      M.items[i].label = dt_bname(first + i);
      M.items[i].value = slot >= 0 ? dt_slot_name(slot) : TR("NO CAL", "BEZ KAL");
      M.items[i].value_warn = slot < 0;
    }
    M.n_items = n;
    dt_set_keys(TR("UP", "HORE"), TR("DOWN", "DOLE"), TR("BACK", "SPÄŤ"), TR("SELECT", "VYBRAŤ"));
    break;
  }
  case V_CAL_SETUP:
    M.screen = DT_SCR_LIST; M.title = TR("CALIBRATE", "KALIBRÁCIA"); M.cal = dt_cal_ok();
    for (int i = 0; i < DT_CAL_PRESETS; i++) M.items[i].value = dt_cal_ranges[i].span;
    M.items[0].label = TR("HF all bands", "HF všetky pásma"); M.items[1].label = "VHF / UHF"; M.items[2].label = "LoRa / 33cm";
#ifdef DT_V2
    M.items[3].label = TR("1 to 3 GHz", "1 až 3 GHz");
#endif
#ifdef DT_LITEVNA
    M.items[4].label = TR("3 to 6.3 GHz", "3 až 6,3 GHz");
#endif
    M.n_items = DT_CAL_PRESETS;
    if (dt_band >= 0) { M.items[DT_CAL_PRESETS].label = TR("This band only", "Len toto pásmo"); M.items[DT_CAL_PRESETS].value = dt_bname(dt_band); M.n_items = DT_CAL_PRESETS + 1; }
    M.note = TR("You need the OPEN, SHORT and LOAD from the kit. Takes about a minute, and every band in the range is then ready to measure.",
                "Treba OPEN, SHORT a LOAD zo súpravy. Trvá to asi minútu a potom sú všetky pásma v rozsahu pripravené.");
    dt_set_keys(TR("UP", "HORE"), TR("DOWN", "DOLE"), TR("BACK", "SPÄŤ"), TR("START", "ŠTART"));
    break;
  case V_CAL_STEP:
    M.screen = DT_SCR_CAL_STEP; M.cal_name = dt_cal_name;
    M.cal_step = U.cal_step; M.cal_done_mask = U.cal_done; M.cal_warn = U.cal_warn; M.cal_busy = U.cal_busy;
    M.key_wide_last = 1;
    if (U.cal_busy)      dt_set_keys(TR("BACK", "SPÄŤ"), TR("MEASURING", "MERIAM"), NULL, NULL);
    else if (U.cal_warn == 4) dt_set_keys(TR("BACK", "SPÄŤ"), TR("IGNORE", "PONECHAŤ"), TR("REDO OPEN", "ZNOVA OPEN"), NULL);
    else if (U.cal_warn) dt_set_keys(TR("BACK", "SPÄŤ"), TR("IGNORE", "PONECHAŤ"), TR("MEASURE AGAIN", "MERAŤ ZNOVA"), NULL);
    else                 dt_set_keys(TR("BACK", "SPÄŤ"), TR("MEASURE", "MERAŤ"), NULL, NULL);
    break;
  case V_CAL_DONE: {
    M.screen = DT_SCR_CAL_DONE; M.title = TR("CALIBRATE", "KALIBRÁCIA"); M.cal = 1; M.cal_save_bad = U.cal_save_bad;
    M.cal_name = dt_cal_name; M.cal_lo = cal_frequency0; M.cal_hi = cal_frequency1; M.cal_points = cal_sweep_points;
    int first = -1, last = -1;
    for (int b = 0; b < DT_BAND_COUNT && M.cal_band_n < 12; b++)
      if (dt_band_lo(b) >= cal_frequency0 && dt_band_hi(b) <= cal_frequency1) {
        M.cal_band_list[M.cal_band_n++] = dt_bname(b);
        if (first < 0) first = b;
        last = b;
      }
    static char span[24];
    if (first >= 0) {
      char *p = span;
      for (const char *s = dt_bname(first); *s; ) *p++ = *s++;
      if (last != first) { *p++ = ' '; *p++ = '\x83'; *p++ = ' '; for (const char *s = dt_bname(last); *s; ) *p++ = *s++; }
      *p = 0;
      M.cal_bands = span;
    } else M.cal_bands = "-";
    M.key_wide_last = 1;
    dt_set_keys(TR("REDO", "ZNOVA"), "MENU", TR("ANTENNA CHECK", "KONTROLA ANTÉNY"), NULL);
    break;
  }
  case V_SETTINGS: {
    static char bright[8];
    char *p = dt_fmt_uint(bright, config._brightness); p[0] = '%'; p[1] = 0;
    const bool rot = (DT_CFG_FLAGS & DT_FLAG_ROT_ALT) != 0;
    M.screen = DT_SCR_LIST; M.title = TR("SETTINGS", "NASTAVENIA");
    // Named in both languages, so it can be found whichever one is on the screen
    M.items[S_LANG].label = TR("Language / Jazyk", "Jazyk / Language");
    M.items[S_LANG].value = TR("English", "Slovenčina");
    M.items[S_THEME].label = TR("Theme", "Téma");    M.items[S_THEME].value = dt_lang ? dt_theme_sk[M.theme] : dt_themes[M.theme].name;
    M.items[S_BRIGHT].label = TR("Brightness", "Jas"); M.items[S_BRIGHT].value = bright;
    M.items[S_SCREEN].label = TR("Screen", "Obrazovka");
#if defined(DT_LITEVNA)
    M.items[S_SCREEN].value = rot ? TR("Flipped", "Otočená") : TR("Normal", "Normálna");
#elif defined(DT_V2)
    // The SAA-2N's panel sits the other way round from the H4's: its upright
    // view is the alternative rotation, which the V2 host sets as its default
    M.items[S_SCREEN].value = rot ? TR("Normal", "Normálna") : TR("Flipped", "Otočená");
#else
    M.items[S_SCREEN].value = rot ? TR("Flipped", "Otočená") : TR("Ports on top", "Porty hore");
#endif
    M.items[S_JOG].label = TR("Jog direction", "Smer kolieska");
    M.items[S_JOG].value = (DT_CFG_FLAGS & DT_FLAG_JOG_REV) ? TR("Reversed", "Opačný") : TR("Normal", "Normálny");
    M.items[S_TOUCH].label = TR("Touch calibration", "Kalibrácia dotyku");
#ifdef DT_FV2
    M.items[S_TOUCH].value = TR("3 crosses", "3 krížiky");
#else
    M.items[S_TOUCH].value = TR("landscape", "na šírku");
#endif
    M.items[S_BACKUP].label = TR("Back up to SD", "Záloha na SD");
    M.items[S_BACKUP].value = U.sel == S_BACKUP && U.sd_msg ? U.sd_msg : TR("calibrations", "kalibrácie");
    M.items[S_RESTORE].label = TR("Restore from SD", "Obnova zo SD");
    M.items[S_RESTORE].value = U.sd_armed ? TR("press again", "stlačte znova") :
                               U.sel == S_RESTORE && U.sd_msg ? U.sd_msg : TR("replaces slots", "prepíše sloty");
    M.items[S_RESTORE].value_warn = U.sd_armed;
    M.items[S_REF].label = TR("Reference", "Referencia"); M.items[S_REF].value = (DT_CFG_FLAGS & DT_FLAG_Z75) ? "75 " OHM : "50 " OHM;
    M.items[S_ITU].label = TR("ITU region", "Oblasť ITU"); M.items[S_ITU].value = dt_itu_tr(dt_itu);
    { static const char *const gen[3] = {"Si5351", "MS5351", "SWC5351"};
      M.items[S_GEN].label = TR("Generator chip", "Čip generátora"); M.items[S_GEN].value = gen[config._band_mode < 3 ? config._band_mode : 0]; }
    M.items[S_DFU].label = TR("Firmware update", "Nový firmvér");
    M.items[S_DFU].value = U.dfu_armed ? TR("press again", "stlačte znova") : TR("DFU mode", "režim DFU");
    M.items[S_DFU].value_warn = U.dfu_armed;
    M.items[S_ABOUT].label = TR("About", "O programe");
    M.n_items = S_COUNT;
    M.note = U.sel == S_LANG ? "Slovenčina alebo angličtina. Slovak or English."
           : U.sel == S_BACKUP || U.sel == S_RESTORE
           ? TR("Calibrations go to the card's DIPSTICK folder, one file per slot. Restore puts them back.",
                "Kalibrácie idú do priečinka DIPSTICK na karte, jeden súbor na slot. Obnova ich vráti späť.")
           : U.sel == S_GEN ? TR("Must match the H4's oscillator chip (most new ones are MS5351). Wrong = bad readings above 300 MHz.",
                                 "Musí sedieť s čipom v H4 (nové majú väčšinou MS5351). Zlý čip = zlé hodnoty nad 300 MHz.")
           : U.sel == S_DFU ? TR("Press twice: the screen goes dark, ready for a new firmware over USB. Switch off and on to cancel.",
                                 "Stlačte dvakrát: obrazovka zhasne a čaká na nový firmvér cez USB. Zrušíte vypnutím a zapnutím.")
           : U.sel == S_REF ? TR("75 " OHM " for TV coax and 75 " OHM " antennas. Calibrate with the usual 50 " OHM " LOAD.",
                                 "75 " OHM " pre TV káble a 75 " OHM " antény. Kalibrujte bežnou 50 " OHM " LOAD.")
           : U.sel == S_ITU ? TR("IARU Region 1 Europe/Africa, 2 Americas, 3 Asia-Pacific. Sets Antenna Check MODE targets and band edges.",
                                 "IARU Oblasť 1 Európa a Afrika, 2 Amerika, 3 Ázia. Určuje ciele MÓDU a okraje pásiem.")
#if defined(DT_FV2)
           : TR("CHANGE steps through each setting. Jog direction swaps what the left and right keys do.",
                "ZMENIŤ prepína nastavenie. Smer kolieska vymení ľavé a pravé tlačidlo.");
#elif defined(DT_V2)
           : TR("CHANGE steps through each setting. Screen: change it if the picture is upside down.",
                "ZMENIŤ prepína nastavenie. Obrazovka: zmeňte, ak je obraz hore nohami.");
#else
           : TR("CHANGE steps through each setting. Screen: pick Flipped if the picture is upside down with the ports on top.",
                "ZMENIŤ prepína nastavenie. Obrazovka: zvoľte Otočená, ak je obraz s portami hore hore nohami.");
#endif
    dt_set_keys(TR("UP", "HORE"), TR("DOWN", "DOLE"), TR("BACK", "SPÄŤ"), TR("CHANGE", "ZMENIŤ"));
    break;
  }
  case V_ABOUT:
    M.screen = DT_SCR_ABOUT; M.title = TR("ABOUT", "O PROGRAME");
    M.stamp = U.about_taps >= 5;                     // easter egg: tap the About screen 5 times
#if defined(DT_FV2)
    M.version = dt_fv2_about[0] ? dt_fv2_about : DT_VERSION " \x80 " DT_FV2_NAME DT_FV2_VERSION;
#elif defined(DT_LITEVNA)
    M.version = DT_VERSION " \x80 LiteVNA 64 port " DT_LV_VERSION;
#elif defined(DT_V2)
    M.version = DT_VERSION " \x80 V2_2 / SAA-2N port";
#else
    M.version = DT_VERSION " \x80 NanoVNA-D 1.2.52";
#endif
    dt_set_keys(TR("BACK", "SPÄŤ"), NULL, NULL, NULL);
    break;
  case V_TUNE:
    M.screen = DT_SCR_TUNE; M.title = TR("TUNE", "LADENIE");
    M.cal = U.tune_cal >= 0;
    M.uncal = U.tune_cal < 0;
    for (int b = 0; b < DT_BAND_COUNT; b++)
      if (U.tune_f >= dt_band_lo(b) && U.tune_f <= dt_band_hi(b)) { M.band = dt_bname(b); break; }
    M.tune_f = U.tune_f; M.tune_step = dt_tune_steps[U.tune_step];
    if (U.tune_have) {
      M.flags = DTM_VALID | (U.tune_swr > 50.0f || U.tune_swr != U.tune_swr ? DTM_OPEN : 0);
      M.swr = U.tune_swr; M.r = U.tune_r; M.x = U.tune_x;
      M.tune_best = U.tune_best;
      if (!(M.flags & DTM_OPEN) && !M.uncal) M.stars = dt_stars(U.tune_swr);
    }
    dt_set_keys(TR("STEP", "KROK"), "\x81", "+", TR("FREQ", "FREKV."));
    M.keys[4] = "MENU";
    break;
  case V_CHART: {
    static const char *const titles[2][DT_CHART_COUNT] = {{"SWR CHART", "SMITH CHART", "R + jX CHART"},
                                                          {"GRAF SWR", "SMITHOV DIAGRAM", "GRAF R + jX"}};
    M.screen = DT_SCR_CHART; M.title = titles[dt_lang][U.chart];
    M.chart = U.chart;
    M.band = dt_band >= 0 ? dt_bname(dt_band) : NULL;
    M.cal = dt_cal_state();
    M.f0 = frequency0; M.f1 = frequency1;
    if (dt_band >= 0) { M.band_lo = dt_band_lo(dt_band); M.band_hi = dt_band_hi(dt_band); }
    if (U.have && sweep_points >= 2) {
      int n = DT_CHART_MAX, best = 0;
      float bs = INFINITY;
      for (int i = 0; i < n; i++) {
        int k = i * (sweep_points - 1) / (n - 1);
        float gr, gi, r, x;
        dt_point(k, &gr, &gi, &r, &x);
        float s = dt_swr_point(k);
        if (s < bs) { bs = s; best = i; }
        if (U.chart == DT_CHART_SWR)        { M.ca[i] = s; M.cb[i] = 0; }
        else if (U.chart == DT_CHART_SMITH) { M.ca[i] = gr; M.cb[i] = gi; }
        else                                { M.ca[i] = r; M.cb[i] = x; }
      }
      M.chart_n = n;
      if (!U.mk_set) U.mk = best;                  // until moved, the marker follows the dip
      if (U.mk >= n) U.mk = n - 1;
      M.mk = U.mk;
      int k = U.mk * (sweep_points - 1) / (n - 1);
      float gr, gi;
      dt_point(k, &gr, &gi, &M.r, &M.x);
      M.swr = dt_swr_point(k);
      M.mk_f = getFrequency(k);
    }
    M.note = !M.cal ? TR("NO CAL: readings are rough", "BEZ KAL: hodnoty sú len odhad") : TR("Jog moves the marker. Push: next chart", "Koliesko posúva značku. Stlačenie: ďalší graf");
    dt_set_keys(DT_KEY_DOWN, TR("CHART", "GRAF"), DT_KEY_UP, "MENU");
    break;
  }
  case V_CABLE: {
    // The list previews length from the highlighted cable. Otherwise a saved
    // custom velocity factor wins over the named coax.
    int ci = U.cab_pick ? U.cab_pick_sel : DT_COAX_IDX;
    if (ci < 0 || ci >= DT_COAX_COUNT) ci = 0;
    float vf = dt_coax[ci].vf;
    const char *cname = dt_coax[ci].name;
    if (!U.cab_pick && !U.vf_edit && dt_vf_on()) { vf = dt_vf_hh() / 100.0f; cname = TR("Custom", "Vlastný"); }
    M.screen = DT_SCR_CABLE; M.title = U.vf_edit ? TR("CUSTOM VF", "VLASTNÉ VF") : TR("CABLE CHECK", "KONTROLA KÁBLA");
    M.cal = dt_any_cal_slot() >= 0;
    M.cab_busy = U.cab_busy; M.cab_nocal = U.cab_nocal;
    M.cab_flags = U.cab.flags;
    M.cab_len = DT_C_MPS * vf * U.cab.delay / 2;
    M.cab_vf = vf; M.cab_coax = cname;
    M.cab_feet = !(DT_CFG_FLAGS & DT_FLAG_METRES);
    M.cab_loss_hf = U.cab_loss_hf; M.cab_loss_vhf = U.cab_loss_vhf;
    if (U.cab_band >= 0 && U.cab_loss_band >= 0) {
      M.cab_band = dt_bname(U.cab_band); M.cab_loss_band = U.cab_loss_band;
      M.cab_band_hf = dt_band_hi(U.cab_band) < 45000000;
    }
    M.coax_open = U.cab_pick && !U.vf_edit;
    M.coax_n = DT_COAX_COUNT < DT_COAX_LIST_MAX ? DT_COAX_COUNT : DT_COAX_LIST_MAX;
    M.coax_sel = ci;
    for (int i = 0; i < M.coax_n; i++) { M.coax_name[i] = dt_coax[i].name; M.coax_vf[i] = dt_coax[i].vf; }
    M.vf_edit = U.vf_edit; M.vf_n = U.vf_n; M.vf_d0 = U.vf_d0; M.vf_d1 = U.vf_d1;
    M.vf_key = U.vf_key; M.vf_err = U.vf_err;
    if (U.vf_edit)       dt_set_keys(TR("CANCEL", "ZRUŠIŤ"), "OK", NULL, NULL);
    else if (U.cab_pick) dt_set_keys(TR("CANCEL", "ZRUŠIŤ"), TR("CUSTOM", "VLASTNÝ"), TR("SELECT", "VYBRAŤ"), NULL);
    else                 dt_set_keys(TR("COAX", "KÁBEL"), M.cab_feet ? "M" : "FT", TR("TABLE", "ÚTLM"), "MENU");
    if (!U.cab_pick && !U.vf_edit) M.keys[4] = TR("MEASURE", "MERAŤ");
    M.key_wide_last = 1;
    break;
  }
  case V_COAXT: {
    static char len[12], stepv[12];
    bool feet = !(DT_CFG_FLAGS & DT_FLAG_METRES);
    M.screen = DT_SCR_COAXT; M.title = TR("COAX TEST", "IMPEDANCIA KÁBLA");
    M.cx_step = U.cx_step; M.cx_busy = U.cx_busy;
    M.cx_unit = feet ? "ft" : "m";
    if (U.cx_len10) { dt_fmt_fixed(len, U.cx_len10 / 10.0f, 1); M.cx_len = len; }
    { static const char *const st[3] = {"0.1", "1", "10"}; char *p = dt_cat(stepv, st[U.cx_lstep % 3]); p = dt_cat(p, " "); dt_cat(p, M.cx_unit); M.cx_stepv = stepv; }
    static const char *const msgs[2][6] = {{NULL,
      "No reading: calibrate HF all bands first (and VHF/UHF for short cables).",
      "Most of the signal is soaked up at the far end: take the antenna or load off.",
      "Too long for this sweep to measure.",
      "The far end doesn't read as a short. Check the short and press MEASURE again.",
      "The far end reads as a short. Open it (if it is open, the cable has a fault) and press MEASURE again."}, {NULL,
      "Žiadne meranie: najprv kalibrujte HF všetky pásma (a VHF/UHF pre krátke káble).",
      "Takmer celý signál sa stratí na konci: odpojte anténu alebo záťaž.",
      "Kábel je príliš dlhý na toto meranie.",
      "Na konci nie je skrat. Skontrolujte skrat a stlačte znova MERAŤ.",
      "Na konci je skrat. Odpojte ho (ak je koniec voľný, kábel má chybu) a stlačte znova MERAŤ."}};
    M.cx_msg = U.cx_err < 6 ? msgs[dt_lang][U.cx_err] : NULL;
    M.cx_z0 = U.cx_z0; M.cx_delay = U.cx.delay / 2;
    float lm = dt_cx_len_m();
    M.cx_vf = lm > 0 && U.cx.delay > 0 ? 2.0f * lm / (DT_C_MPS * U.cx.delay) : 0;
    if (U.cx_step == 0)      { dt_set_keys("MENU", TR("STEP", "KROK"), "\x81", "+"); M.keys[4] = TR("NEXT", "ĎALEJ"); }
    else if (U.cx_step < 3)  { dt_set_keys(TR("BACK", "SPÄŤ"), TR("MEASURE", "MERAŤ"), NULL, NULL); M.key_wide_last = 1; }
    else if (dt_cx_vf_ok())  dt_set_keys(TR("AGAIN", "ZNOVA"), feet ? "M" : "FT", TR("USE VF", "POUŽIŤ VF"), "MENU");
    else                     dt_set_keys(TR("AGAIN", "ZNOVA"), feet ? "M" : "FT", "MENU", NULL);
    break;
  }
  case V_CABLE_TBL: {
    static char txt[DT_LOSS_TBL][32];
    float vf_now = dt_vf_on() ? dt_vf_hh() / 100.0f : dt_coax[DT_COAX_IDX].vf;
    float len = DT_C_MPS * vf_now * U.cab.delay / 2;
    bool feet = !(DT_CFG_FLAGS & DT_FLAG_METRES);
    bool ok = (U.cab.flags & DT_CABLE_VALID) && !(U.cab.flags & DT_CABLE_LOADED) && !(U.cab.flags & DT_CABLE_ALIAS) && len > 0.5f;
    M.screen = DT_SCR_LIST; M.title = TR("CABLE LOSS", "ÚTLM KÁBLA");
    for (int i = 0; i < DT_LOSS_TBL; i++) {
      M.items[i].label = dt_loss_tbl[i].name;
      if (U.cab_tbl[i] < 0 || !U.cab.flags || (U.cab.flags & DT_CABLE_LOADED)) { M.items[i].value = "-"; continue; }
      char *p = dt_fmt_fixed(txt[i], U.cab_tbl[i], 2); p = dt_cat(p, " dB");
      if (ok) {                                    // per 100 ft / 100 m, from the measured length
        float per = U.cab_tbl[i] * 100.0f / (feet ? len * 3.28084f : len);
        p = dt_cat(p, "  " MDOT "  "); p = dt_fmt_fixed(p, per, per < 10 ? 2 : 1); dt_cat(p, feet ? "/100ft" : "/100m");
      }
      M.items[i].value = txt[i];
      M.items[i].value_warn = U.cab_tbl[i] > 3.0f;   // half the power gone
    }
    M.n_items = DT_LOSS_TBL;
    M.sel = 0xFF;                                  // nothing to select
    dt_set_keys(TR("BACK", "SPÄŤ"), NULL, NULL, NULL);
    break;
  }
  case V_KEYPAD:
    M.screen = DT_SCR_KEYPAD; M.title = TR("ENTER FREQUENCY", "ZADAJTE FREKVENCIU");
    M.kp_text = U.kp;
    M.kp_err = U.kp_err;
    dt_set_keys(TR("BACK", "SPÄŤ"), "kHz", "MHz", NULL);
    break;
#ifdef DT_LITEVNA
  case V_TOOL: dt_tool_model(); break;
#endif
  case V_SAVED: {
    static char lbl[DT_SAVED_MAX][16];   // "#10  Letecké"
    int n = dt_saved_count();
    M.screen = DT_SCR_LIST; M.title = TR("SAVED RESULTS", "ULOŽENÉ VÝSLEDKY");
    for (int i = 0; i < n; i++) {
      const dt_saved_t *r = &DT_SAVED_AREA[i];
      char *p = lbl[i]; *p++ = '#'; p = dt_fmt_uint(p, r->seq); *p++ = ' '; *p++ = ' ';
      strcpy(p, dt_bname(r->band));
      M.items[i].label = lbl[i];
      dt_saved_text(dt_multi_txt[i], r);
      M.items[i].value = dt_multi_txt[i];
      M.items[i].stars = dt_stars(r->swr100 / 100.0f);
      M.items[i].value_good = r->swr100 <= 150;
      M.items[i].value_warn = r->swr100 > 200;
    }
    M.n_items = n;
    M.note = n ? TR("COMPARE lays the saved curve under a live sweep of the same band. The newest 10 are kept.",
                    "POROVNAŤ ukáže uloženú krivku pod živým meraním toho istého pásma. Ostáva 10 najnovších.")
               : TR("Nothing saved yet. In Antenna Check, press SAVE to keep a result to compare against later.",
                    "Zatiaľ nič. V Kontrole antény stlačte ULOŽIŤ a výsledok si odložíte na porovnanie.");
    M.key_wide_last = 1;
    if (n) dt_set_keys(U.del_armed ? TR("DELETE?", "ZMAZAŤ?") : TR("DELETE", "ZMAZAŤ"), TR("BACK", "SPÄŤ"), TR("COMPARE", "POROVNAŤ"), NULL);
    else   dt_set_keys(TR("BACK", "SPÄŤ"), NULL, NULL, NULL);
    break;
  }
  }
}

//------------------------------------------------------------------------------
// Drawing
//------------------------------------------------------------------------------
#ifdef DT_DEBUG
static uint16_t dt_dbg_renders, dt_dbg_flushes, dt_dbg_sweeps, dt_dbg_trace = 3;   // step-log the first 3 renders
#define DT_STEP(...) do { if (dt_dbg_trace) DT_LOG(__VA_ARGS__); } while (0)
#else
#define DT_STEP(...) do {} while (0)
#endif

static void dt_flush(int y, int h, const uint16_t *buf) {
  (void)buf;                       // buf is spi_buffer, which lcd_bulk sends
#ifdef DT_DEBUG
  if (dt_dbg_trace && y == 0) DT_LOG(" flush y0 h%d", h);
  dt_dbg_flushes++;
#endif
  lcd_bulk(0, y, DT_DW, h);   // real pixels (the same as DT_W on the H4)
}

static void dt_render(void) {
  // DipStick's own drawing memory. (It used to borrow the classic plot's
  // trace_index, but that shrinks with the point count: about 4 KB at 201.)
  // 8020 bytes on the H4; a 64-bit host (the simulator) has bigger primitives
  // (pointers), so it gets the same room for points and text
  static uint32_t dt_gfx_mem[(8020 + (sizeof(void *) - 4) * 2 * 150) / 4];
  DT_STEP("render v%d", U.view);
  dt_gfx_set_memory(dt_gfx_mem, sizeof dt_gfx_mem);
  dt_build_model();
  DT_STEP(" model ok scr%d stars%d", M.screen, M.stars);
  dt_screen_build(&M);
  DT_STEP(" built %d prims ovf%d", dt_gfx_prim_count(), dt_gfx_overflow());
  dt_gfx_render(0, DT_H, spi_buffer, SPI_BUFFER_SIZE, dt_flush);
  DT_STEP(" rendered");
#ifdef DT_DEBUG
  dt_dbg_renders++;
  if (dt_dbg_trace) dt_dbg_trace--;
#endif
  U.dirty = false;
}

bool dt_ui_draw(uint16_t redraw) {
#ifdef DT_DEBUG
  { static systime_t last; systime_t now = chVTGetSystemTimeX();
    if (redraw & REDRAW_PLOT) dt_dbg_sweeps++;
    if (now - last > MS2ST(30000)) { last = now;
      DT_LOG("alive act%d v%d sweeps%u renders%u flushes%u", U.active, U.view, dt_dbg_sweeps, dt_dbg_renders, dt_dbg_flushes); } }
#endif
  if (!U.active) return false;
  if (redraw & REDRAW_PLOT) {            // a sweep finished
    dt_analyze(&U.res);
    U.have = true;
    if (U.view == V_CHECK || U.view == V_CHART) U.dirty = true;
    // Save the band picked with the arrows once it has stayed for 5 s, so
    // stepping through several bands is one flash write, not one per press
    if (U.band_save && dt_band >= 0 && chVTGetSystemTimeX() - U.band_time >= MS2ST(5000)) {
      U.band_save = 0;
      if (DT_BAND_NUM != dt_band + 1) { DT_SET_BAND(dt_band + 1); dt_save_config(); }
    }
#ifdef DT_LITEVNA
    if (U.view == V_TOOL) { dt_tool_swept(); U.dirty = true; }
#endif
    if (U.view == V_TUNE) {
      dt_tune_read(&U.tune_swr, &U.tune_r, &U.tune_x);
      if (U.tune_swr < 50.0f && (!U.tune_best || U.tune_swr < U.tune_best)) U.tune_best = U.tune_swr;
      U.tune_have = 1;
      U.dirty = true;
    }
  }
  if (U.dirty) dt_render();
  return true;
}

//------------------------------------------------------------------------------
// Enter / leave
//------------------------------------------------------------------------------
//------------------------------------------------------------------------------
// Built-in starter calibrations: a range with no calibration at all gets one in
// its preset slot (only if that slot is free). Calibrating the range replaces it.
//------------------------------------------------------------------------------
#ifndef DT_V2
#include "dt_starter.c"

static void dt_install_starters(void) {
  bool any = false;
  for (int k = 0; k < DT_STARTER_COUNT; k++) {
    const dt_starter_t *s = &dt_starters[k];
    const properties_t *p = get_properties(s->slot);
    // A starter from DT-1.02 or earlier had OPEN and SHORT swapped: replace it
    bool stale = p && p->_reserved == DT_CAL_STARTER && p->_cal_data[CAL_SHORT][0][0] != s->e[2][0][0];
    if (!stale && (dt_cal_slot_for(s->f0, s->f1) >= 0 || p != NULL)) continue;
    cal_frequency0 = s->f0;
    cal_frequency1 = s->f1;
    cal_sweep_points = DT_STARTER_POINTS;
    cal_status = CALSTAT_ED | CALSTAT_ES | CALSTAT_ER | CALSTAT_APPLY;
    for (int i = 0; i < DT_STARTER_POINTS; i++) {
      for (int t = 0; t < 3; t++) { cal_data[t][i][0] = s->e[t][i][0]; cal_data[t][i][1] = s->e[t][i][1]; }
      cal_data[CAL_THRU][i][0] = 1; cal_data[CAL_THRU][i][1] = 0;     // ET
      cal_data[CAL_ISOLN][i][0] = 0; cal_data[CAL_ISOLN][i][1] = 0;   // EX
    }
    current_props._reserved = DT_CAL_STARTER;
    caldata_save(s->slot);
    DT_LOG("starter cal -> slot %d", s->slot);
    any = true;
  }
  if (any) { int sl = dt_any_cal_slot(); if (sl >= 0) load_properties(sl); }
}
#endif // !DT_V2

void dt_ui_enter(void) {
  U.active = true;
  dt_apply_rotation();
  dt_go(V_MENU, dt_own_cal() ? M_CHECK : M_CAL);   // first run: point at Calibrate
}

void dt_ui_start(void) {
  DT_LOG("dt start flags %x band %d", DT_CFG_FLAGS, DT_CFG_BAND);
  dt_itu_apply(dt_itu_load());                     // band edges + MODE table for the saved region
  // Once: bring over calibrations from the stock layout (factory or DipStick 0.6)
  if (!(DT_CFG_FLAGS & DT_FLAG_IMPORTED)) {
    DT_CFG_FLAGS |= DT_FLAG_IMPORTED;              // marked first: never retried, even if it fails
    dt_save_config();
    dt_import_old_cal();
  }
  // Nothing calibrated at all: starter calibrations from the card, if there are any
  if (dt_any_cal_slot() < 0) { int n = dt_sd_restore(DT_CAL_FROM_SD); DT_LOG("sd starter %d", n); (void)n; }
#ifndef DT_V2
  // Ranges still with nothing: the built-in starter calibrations
  dt_install_starters();
#endif
  dt_ui_enter();
  // Power up on the last band used, if its calibration is still there
  int b = (int)DT_BAND_NUM - 1;
  if (b >= 0 && b < DT_BAND_COUNT && dt_band_cal_slot(b) >= 0) {
    dt_select_band(b);
    dt_go(V_CHECK, 0);
  }
}

//------------------------------------------------------------------------------
// Calibration wizard
//------------------------------------------------------------------------------
static const uint8_t dt_cal_type[3] = {CAL_OPEN, CAL_SHORT, CAL_LOAD};

static void dt_cal_begin(uint8_t range) {
  freq_t lo, hi;
  U.cal_range = range;
  if (range < DT_CAL_PRESETS) {
    lo = dt_cal_ranges[range].lo; hi = dt_cal_ranges[range].hi;
    strcpy(dt_cal_name, dt_range_name(range));
  } else {
    dt_view_range(dt_band, &lo, &hi);
    strcpy(dt_cal_name, dt_bname(dt_band));
  }
  set_sweep_points(SWEEP_POINTS_MAX);
  set_sweep_frequency(ST_START, lo);
  set_sweep_frequency(ST_STOP, hi);
  cal_status = 0;
  U.cal_step = U.cal_done = U.cal_warn = U.cal_busy = 0;
  dt_go(V_CAL_STEP, 0);
}


// What the part just measured on PORT 1 looks like, 0 if it looks right;
// 4 = the SHORT step shows the earlier OPEN was really a LOAD.
// Open and short read 180 degrees apart at every frequency (internal wiring
// shifts both equally), and a load reads far smaller than either.
// How strong the raw signal reads differs from unit to unit and falls off above
// 300 MHz (the generator runs on harmonics), so an OPEN on one unit can read as
// small as a LOAD does on another. With nothing to compare against yet, the
// OPEN step is never judged alone: the SHORT step compares the two (issue #45).
// Did the right part go on? Judged from the raw readings, by shape and not by size, so it holds on
// every band and on units with a weak signal (issue #45 showed that size alone does not):
//  - a real OPEN and SHORT are close to equal and opposite, so |o + s| is small next to |o - s|
//    (0.05 to 0.2 measured on an H4 from 1.5 MHz to 1 GHz; 0.8 or more with a LOAD in either place);
//  - a real LOAD sits well away from both (0.4 to 0.5 of the distance between them, measured).
// The OPEN step cannot be judged alone; a wrong part there shows up at the SHORT step.
// Between a clear pair (0.4 or less) and a clear wrong part (over 0.9) the SHORT step says nothing:
// a weak 2.8" H near 1 GHz read a correct pair as high as 0.58 (issue #72, measured on Lite, same
// rule), while another unit reads a LOAD at the OPEN step as low as 0.59. The LOAD step settles it:
// a LOAD that reads the same as the OPEN step did means one of the two was the wrong part.
static uint8_t dt_cal_check(uint8_t step) {
  int n = sweep_points, votes_load = 0, votes_open = 0, votes_short = 0, votes_open_load = 0, judged = 0;
  if (step == 0) return 0;
  for (int i = 0; i < n; i++) {
    const float *o = cal_data[CAL_OPEN][i], *s = cal_data[CAL_SHORT][i], *l = cal_data[CAL_LOAD][i];
    judged++;
    if (step == 1) {
      float sum2 = (o[0] + s[0]) * (o[0] + s[0]) + (o[1] + s[1]) * (o[1] + s[1]);
      float dif2 = (o[0] - s[0]) * (o[0] - s[0]) + (o[1] - s[1]) * (o[1] - s[1]);
      if (sum2 <= 0.81f * dif2) continue;                              // |o + s| <= 0.9 |o - s|: not clearly wrong
      float mo2 = o[0] * o[0] + o[1] * o[1], ms2 = s[0] * s[0] + s[1] * s[1];
      if (s[0] * o[0] + s[1] * o[1] > 0 && mo2 < 4 * ms2 && ms2 < 4 * mo2) votes_open++;   // the same part twice
      else if (ms2 < mo2) votes_load++;                                // this step read far smaller: a load
      else votes_open_load++;                                          // the OPEN step read far smaller
    } else {
      float span2 = (o[0] - s[0]) * (o[0] - s[0]) + (o[1] - s[1]) * (o[1] - s[1]);
      float dopen = (l[0] - o[0]) * (l[0] - o[0]) + (l[1] - o[1]) * (l[1] - o[1]);
      float dshort = (l[0] - s[0]) * (l[0] - s[0]) + (l[1] - s[1]) * (l[1] - s[1]);
      if (dopen < dshort) {                                            // within a quarter of the way: that part again
        if (dopen < 0.0625f * span2) {
          float sum2 = (o[0] + s[0]) * (o[0] + s[0]) + (o[1] + s[1]) * (o[1] + s[1]);
          if (sum2 <= 0.16f * span2) votes_open++;                     // OPEN and SHORT were a clear pair: this is the OPEN again
          else votes_open_load++;                                      // not clear which of the two was wrong
        }
      }
      else if (dshort < 0.0625f * span2) votes_short++;
    }
  }
  int half = judged / 2;
  if (!judged) return 0;
  if (step == 2 && votes_open + votes_open_load > half) return votes_open_load > votes_open ? 4 : 1;
  if (votes_open_load > half) return 4;
  if (votes_load > half) return 3;
  if (votes_open > half) return 1;
  if (votes_short > half) return 2;
  return 0;
}

static void dt_cal_advance(void) {
  U.cal_warn = 0;
  U.cal_done |= 1 << U.cal_step;
  if (U.cal_step < 2) { U.cal_step++; U.dirty = true; return; }
  // All three done: compute and save
  cal_done();
  dt_cal_repair();                           // spikes where the generator changes mode
#ifdef DT_V2
  int slot = U.cal_range < DT_CAL_PRESETS ? dt_cal_ranges[U.cal_range].slot : DT_CAL_BAND_SLOT;
#else
  int slot = U.cal_range < DT_CAL_PRESETS ? dt_cal_ranges[U.cal_range].slot : 3 + (dt_band & 3);
#endif
  current_props._reserved = 0;               // a new calibration is never "imported"
  U.cal_save_bad = caldata_save(slot) != 0 || !caldata_verify(slot);
  if (U.cal_save_bad) DT_LOG("cal save %d did not verify", slot);
  dt_go(V_CAL_DONE, 0);
}

// The SHORT step showed the OPEN was really a LOAD: back to step 1
static void dt_cal_redo_open(void) {
  U.cal_step = 0; U.cal_done = 0; U.cal_warn = 0;
  U.dirty = true;
}

static void dt_cal_measure(void) {
  U.cal_busy = 1; U.cal_warn = 0;
  dt_render();                                     // show "measuring" first
  last_button = 0;
  cal_collect(dt_cal_type[U.cal_step]);
  U.cal_busy = 0;
  U.cal_warn = dt_cal_check(U.cal_step);
  if (!U.cal_warn) dt_cal_advance();
  U.dirty = true;
}

//------------------------------------------------------------------------------
// Multi-band scan: each band of the group, with its own saved calibration
//------------------------------------------------------------------------------
static void dt_multi_reset(void) {
  int n = dt_groups[U.multi_group].count;
  U.multi_n = n > DT_MULTI_MAX ? DT_MULTI_MAX : n;
  for (int i = 0; i < U.multi_n; i++) U.multi_state[i] = 0;
}

//------------------------------------------------------------------------------
// Cable Check: sweep with the HF calibration (long cables, loss at 28 MHz), with
// the VHF/UHF one for short cables (finer) and loss at 146 MHz, and with the
// LoRa one, when there is one, for loss at 868 and 915 MHz
//------------------------------------------------------------------------------
// Loss at every table band, and the band in use, that this sweep covers
static void dt_cable_losses(void) {
  for (int i = 0; i < DT_LOSS_TBL; i++)
    if (dt_loss_tbl[i].f >= frequency0 && dt_loss_tbl[i].f <= frequency1) U.cab_tbl[i] = dt_cable_loss_at(dt_loss_tbl[i].f);
  if (dt_band >= 0) {
    freq_t f = dt_band_center(dt_band);
    if (f >= frequency0 && f <= frequency1) { U.cab_loss_band = dt_cable_loss_at(f); U.cab_band = dt_band; }
  }
}

static void dt_cable_measure(void) {
  int sa = dt_cal_slot_for(3000000, 28000000), sb = dt_cal_slot_for(50000000, 200000000);
  int sc = dt_cal_slot_for(860000000, 930000000);
  if (sc == sa || sc == sb) sc = -1;              // already swept
  U.cab.flags = 0; U.cab_loss_hf = U.cab_loss_vhf = U.cab_loss_band = -1; U.cab_band = -1;
  for (int i = 0; i < DT_LOSS_TBL; i++) U.cab_tbl[i] = -1;
  U.cab_nocal = sa < 0 && sb < 0 && sc < 0;
  if (U.cab_nocal) { U.dirty = true; return; }
  U.cab_busy = 1;
  dt_render();
  dt_cable_t a = {0}, b = {0}, c = {0};
  if (sa >= 0) {
    load_properties(sa);
    dt_sweep_now(cal_frequency0, cal_frequency1, SWEEP_POINTS_MAX);
    dt_cable_analyze(&a, 3600000, 28000000);
    if (!(a.flags & DT_CABLE_LOADED)) { U.cab_loss_hf = a.loss_hi; dt_cable_losses(); }
  }
  float len_a = DT_C_MPS * 0.66f * a.delay / 2;
  if (sb >= 0) {
    load_properties(sb);
    dt_sweep_now(cal_frequency0, cal_frequency1, SWEEP_POINTS_MAX);
    dt_cable_analyze(&b, 50000000, 146000000);
    if (!(b.flags & DT_CABLE_LOADED)) { U.cab_loss_vhf = b.loss_hi; dt_cable_losses(); }
  }
  if (sc >= 0) {                                  // LoRa: loss only (too fine to follow long cables)
    load_properties(sc);
    dt_sweep_now(cal_frequency0, cal_frequency1, SWEEP_POINTS_MAX);
    dt_cable_analyze(&c, 868000000, 915000000);
    if (!(c.flags & DT_CABLE_LOADED)) dt_cable_losses();
  }
  // Short cables: the VHF sweep turns the phase further, so it is finer.
  // Long ones: only the HF sweep can follow the phase without skipping turns.
  bool a_ok = (a.flags & DT_CABLE_VALID) && !(a.flags & DT_CABLE_ALIAS);
  bool b_ok = (b.flags & DT_CABLE_VALID) && !(b.flags & DT_CABLE_ALIAS);
  U.cab = b_ok && (!a_ok || len_a < 15.0f) ? b : a_ok ? a : (a.flags ? a : b.flags ? b : c);
  U.cab_busy = 0;
  last_button = 0;
  if (dt_band >= 0) dt_select_band(dt_band);
  else { int sl = dt_any_cal_slot(); if (sl >= 0) load_properties(sl); }
  U.dirty = true;
  DT_LOG("cable flags %x delay %d ps", U.cab.flags, (int)(U.cab.delay * 1e12f));
}

static void dt_vf_clear(void) {
  DT_CFG_FLAGS &= (uint8_t)~(DT_FLAG_VF_CUSTOM | DT_FLAG_VF_B4);
  DT_CFG_BAND &= (uint8_t)~DT_BAND_VF_MASK;
}

static void dt_vf_save(int hh) {
  if (hh < 0) hh = 0;
  if (hh > 99) hh = 99;
  DT_CFG_THEME = (uint8_t)((DT_CFG_THEME & 0x0F) | ((hh & 0x0F) << 4));
  if (hh & 0x10) DT_CFG_FLAGS |= DT_FLAG_VF_B4; else DT_CFG_FLAGS &= (uint8_t)~DT_FLAG_VF_B4;
  DT_CFG_FLAGS |= DT_FLAG_VF_CUSTOM;
  uint8_t band = (uint8_t)(DT_CFG_BAND & (uint8_t)~DT_BAND_VF_MASK);
  if (hh & 0x20) band |= 0x20;
  if (hh & 0x40) band |= 0x40;
  DT_CFG_BAND = band;
  dt_save_config();
}

static void dt_coax_set(int c) {
  if (c < 0 || c >= DT_COAX_COUNT) return;
  if (!dt_vf_on() && c == DT_COAX_IDX) return;
  dt_vf_clear();
  DT_CFG_THEME = (uint8_t)((DT_CFG_THEME & 0x0F) | (c << 4));
  dt_save_config();
}

static void dt_coax_open(void) {
  if (U.cab_busy) return;
  U.cab_pick = 1;
  U.vf_edit = 0;
  U.cab_pick_sel = dt_vf_on() ? 0 : DT_COAX_IDX;   // the saved nibble is not a cable while custom is on
  U.dirty = true;
}

static void dt_coax_close(void) {
  U.cab_pick = 0;
  U.dirty = true;
}

static void dt_coax_choose(int c) {
  U.cab_pick = 0;
  U.vf_edit = 0;
  dt_coax_set(c);
  U.dirty = true;
}

// Custom velocity factor: the box shows a fixed "0." and two blank digits.
static void dt_vf_open(void) {
  U.vf_edit = 1;
  U.vf_n = 0;
  U.vf_d0 = 0;
  U.vf_d1 = 0;
  U.vf_key = 0;
  U.vf_err = 0;
  U.dirty = true;
}

static void dt_vf_digit(int d) {
  U.vf_err = 0;
  if (U.vf_n >= 2) return;                 // both digits are in: backspace first
  if (U.vf_n == 0) U.vf_d0 = (uint8_t)d;
  else U.vf_d1 = (uint8_t)d;
  U.vf_n++;
  U.dirty = true;
}

static void dt_vf_bs(void) {
  U.vf_err = 0;
  if (U.vf_n > 0) U.vf_n--;
  U.dirty = true;
}

static void dt_vf_commit(void) {
  if (U.vf_n == 0) {                       // nothing typed: keep the cable already chosen
    U.vf_edit = 0;
    U.cab_pick = 0;
    U.vf_err = 0;
    U.dirty = true;
    return;
  }
  if (U.vf_n < 2) { U.vf_err = 1; U.dirty = true; return; }
  if (U.vf_d0 * 10 + U.vf_d1 < DT_VF_MIN) { U.vf_err = 2; U.dirty = true; return; }   // no real coax is that slow
  dt_vf_save(U.vf_d0 * 10 + U.vf_d1);
  U.vf_edit = 0;
  U.cab_pick = 0;
  U.vf_err = 0;
  U.dirty = true;
}

// Keypad order: 1 2 3 / 4 5 6 / 7 8 9 / backspace 0 OK
static void dt_vf_fire(int key) {
  static const int8_t act[12] = {1, 2, 3, 4, 5, 6, 7, 8, 9, -1, 0, -2};
  if (key < 0 || key > 11) return;
  U.vf_key = (uint8_t)key;
  int v = act[key];
  if (v >= 0) dt_vf_digit(v);
  else if (v == -1) dt_vf_bs();
  else dt_vf_commit();
}

static void dt_vf_nudge(int dir) {
  int hh = dt_vf_hh() + (dir > 0 ? 1 : -1);
  if (hh < DT_VF_MIN || hh > 99 || hh == dt_vf_hh()) { U.dirty = true; return; }
  dt_vf_save(hh);
  U.dirty = true;
}

static void dt_multi_scan(void) {
  int first = dt_groups[U.multi_group].first;
  int loaded = -1;
  dt_multi_reset();
  U.multi_busy = 1;
  for (int i = 0; i < U.multi_n; i++) {
    int b = first + i, slot = dt_band_cal_slot(b);
    if (slot < 0) { U.multi_state[i] = 2; continue; }
    U.multi_state[i] = 3;
    dt_render();
    if (slot != loaded) { load_properties(slot); loaded = slot; }
    dt_sweep_now(dt_band_lo(b), dt_band_hi(b), 51);
    int imin = 0;
    float smin = INFINITY;
    for (int k = 0; k < sweep_points; k++) {
      float s = dt_swr_point(k);
      if (s < smin) { smin = s; imin = k; }
    }
    U.multi_swr[i] = smin;
    U.multi_f[i] = getFrequency(imin);
    U.multi_state[i] = 1;
  }
  U.multi_busy = 0;
  last_button = 0;
  // Back to the band in use, if any, so Antenna Check carries on where it was
  if (dt_band >= 0) dt_select_band(dt_band);
  U.dirty = true;
}

//------------------------------------------------------------------------------
// Actions
//------------------------------------------------------------------------------
static int dt_list_len(void) {
  switch (U.view) {
    case V_MENU:      return M_COUNT;
    case V_ADV:       return A_COUNT;
    case V_MULTI:     return U.multi_n;
    case V_GROUPS:    return DT_GROUPS;
    case V_BANDS:     return dt_groups[U.group].count;
    case V_CAL_SETUP: return dt_band >= 0 ? DT_CAL_PRESETS + 1 : DT_CAL_PRESETS;
    case V_SETTINGS:  return S_COUNT;
    case V_SAVED:     return dt_saved_count();
  }
  return 0;
}

//------------------------------------------------------------------------------
// Coax Test (measurement shared with DipStick Lite, in dt_analyzer.c)
//------------------------------------------------------------------------------
#define DT_CX_NOCAL   1
#define DT_CX_LOADED  2
#define DT_CX_LONG    3
#define DT_CX_NOSHORT 4
#define DT_CX_SHORTED 5
static const int16_t dt_cx_steps[3] = {1, 10, 100};   // 0.1, 1, 10 ft or m

static float dt_cx_len_m(void) {
  float v = U.cx_len10 / 10.0f;
  return (DT_CFG_FLAGS & DT_FLAG_METRES) ? v : v / 3.28084f;
}
static void dt_cx_restore(void) {
  U.cx_busy = 0;
  last_button = 0;
  if (dt_band >= 0) dt_select_band(dt_band);
  else { int sl = dt_any_cal_slot(); if (sl >= 0) load_properties(sl); }
  U.dirty = true;
}
static void dt_cx_open(void) {
  U.cx_busy = 1; U.cx_err = 0;
  dt_render();
  if (dt_coaxtest_open(&U.cx) < 0 || !(U.cx.flags & DT_CABLE_VALID)) U.cx_err = DT_CX_NOCAL;
  else if (U.cx.flags & DT_CABLE_LOADED) U.cx_err = DT_CX_LOADED;
  else if (U.cx.flags & DT_CABLE_ALIAS) U.cx_err = DT_CX_LONG;
  else if (U.cx.flags & DT_CABLE_SHORT) U.cx_err = DT_CX_SHORTED;
  else U.cx_step = 2;
  dt_cx_restore();
}
static void dt_cx_short(void) {
  U.cx_busy = 1; U.cx_err = 0;
  dt_render();
  dt_cable_t c;
  float z = dt_coaxtest_z0(&c);
  if (z < 0) U.cx_err = DT_CX_NOSHORT;
  else { U.cx_z0 = z; U.cx_step = 3; }
  dt_cx_restore();
}
// A measured VF that Cable Check can keep (0.30 to 0.99)
static bool dt_cx_vf_ok(void) {
  float lm = dt_cx_len_m();
  if (lm <= 0 || U.cx.delay <= 0 || U.cx_step != 3) return false;
  int hh = (int)(200.0f * lm / (DT_C_MPS * U.cx.delay) + 0.5f);
  return hh >= DT_VF_MIN && hh <= 99;
}
static void dt_cx_use_vf(void) {
  float lm = dt_cx_len_m();
  if (lm <= 0 || U.cx.delay <= 0) return;
  int hh = (int)(200.0f * lm / (DT_C_MPS * U.cx.delay) + 0.5f);
  if (hh < DT_VF_MIN || hh > 99) return;
  dt_vf_save(hh);
  dt_go(V_CABLE, 0);
}

static void dt_back(void) {
  switch (U.view) {
    case V_MENU:      dt_go(V_CHECK, 0); break;
    case V_CHECK:     dt_go(V_MENU, M_CHECK); break;
    case V_MULTI:     dt_go(V_MENU, M_MULTI); break;
    case V_GROUPS:    dt_go(dt_band >= 0 ? V_CHECK : V_MENU, 0); break;
    case V_BANDS:     dt_go(V_GROUPS, U.group); break;
    case V_CAL_SETUP: dt_go(V_MENU, M_CAL); break;
    case V_CAL_STEP:  dt_go(V_CAL_SETUP, U.cal_range); break;
    case V_CAL_DONE:  dt_go(V_MENU, M_CHECK); break;
    case V_SETTINGS:  dt_go(V_MENU, M_SETTINGS); break;
    case V_ABOUT:     dt_go(V_SETTINGS, S_ABOUT); break;
    case V_SAVED:     dt_go(V_MENU, M_SAVED); break;
    case V_TUNE:      dt_go(V_MENU, M_TUNE); break;
    case V_KEYPAD:    dt_kp_back(); break;
    case V_CHART:     dt_go(V_ADV, A_SWR + U.chart); break;
    case V_ADV:       dt_go(V_MENU, M_ADV); break;
    case V_CABLE:
      if (U.vf_edit) { U.vf_edit = 0; U.vf_err = 0; U.dirty = true; break; }
      if (U.cab_pick) { dt_coax_close(); break; }
      dt_go(V_MENU, M_CABLE); break;
    case V_CABLE_TBL: dt_go(V_CABLE, 0); break;
    case V_HELP:      dt_go(U.help_from, U.help_sel); break;
    case V_COAXT:
      if (U.cx_step == 1 || U.cx_step == 2) { U.cx_step--; U.cx_err = 0; U.dirty = true; break; }
      dt_go(V_ADV, A_COAXT); break;
#ifdef DT_LITEVNA
    case V_TOOL:      dt_tool_back(); break;
#endif
  }
}

// SWR, Smith or R/X chart of the band in use (pick one first if there is none)
static void dt_chart_open(int chart) {
  U.chart = chart; U.mk_set = 0;
  if (dt_band < 0) { dt_go(V_GROUPS, 0); return; }
  dt_select_band(dt_band);
  U.have = false;
  dt_go(V_CHART, 0);
}

static void dt_open_check(void) {
  if (dt_band >= 0) dt_select_band(dt_band);       // reloads the best calibration for the band
  else dt_enter();
  dt_go(V_CHECK, 0);
}

static void dt_open_band(int b) {
  U.cmp_seq = 0;
  if (dt_band_cal_slot(b) < 0) {                   // no calibration covers it: calibrate first
    dt_band = b;
    int sel = 3;
    for (int i = 0; i < DT_CAL_PRESETS; i++)
      if (dt_band_lo(b) >= dt_cal_ranges[i].lo && dt_band_hi(b) <= dt_cal_ranges[i].hi) { sel = i; break; }
    dt_go(V_CAL_SETUP, sel);
  } else {
    dt_select_band(b);
    dt_go(V_CHECK, 0);
  }
  if (DT_BAND_NUM != b + 1) { DT_SET_BAND(b + 1); dt_save_config(); }   // power up on this band next time
}

// BAND up / down on Antenna Check: the next band above or below this one, by
// frequency. A band with no calibration still opens, showing NO CAL and a CAL key. The amateur bands (HF and VHF/UHF) are one chain, so 10m
// steps up to 6m; LoRa and the other services each step among themselves.
static int dt_band_step_target(int dir) {
  if (dt_band < 0) return -1;
  int first, end;
  if (dt_band < DT_BAND_LORA_FIRST)     { first = DT_BAND_HF_FIRST;   end = DT_BAND_LORA_FIRST; }
  else if (dt_band < DT_BAND_SVC_FIRST) { first = DT_BAND_LORA_FIRST; end = DT_BAND_SVC_FIRST; }
#ifdef DT_LITEVNA
  else if (dt_band < DT_BAND_MW_FIRST)  { first = DT_BAND_SVC_FIRST;  end = DT_BAND_MW_FIRST; }
  else                                  { first = DT_BAND_MW_FIRST;   end = DT_BAND_COUNT; }
#else
  else                                  { first = DT_BAND_SVC_FIRST;  end = DT_BAND_COUNT; }
#endif
  freq_t cur = dt_band_lo(dt_band);
  int best = -1;
  for (int b = first; b < end; b++) {
    freq_t f = dt_band_lo(b);
    if (dir > 0 ? f <= cur : f >= cur) continue;
    if (best >= 0 && (dir > 0 ? f >= dt_band_lo(best) : f <= dt_band_lo(best))) continue;
    best = b;
  }
  return best;
}

static void dt_band_step(int dir) {
  int b = dt_band_step_target(dir);
  if (b < 0) return;                               // already at the end
  U.cmp_seq = 0;
  U.have = false;                                  // old band's sweep is not this band's
  dt_select_band(b);
  U.band_save = 1;                                 // remembered for power-up once it has settled
  U.band_time = chVTGetSystemTimeX();
  U.dirty = true;
}

// Antenna Check on a saved result's band, with the saved curve under the live one
static void dt_saved_compare(int i) {
  if (i >= dt_saved_count()) return;
  const dt_saved_t *r = &DT_SAVED_AREA[i];
  dt_open_band(r->band);
  if (U.view == V_CHECK) U.cmp_seq = r->seq;      // not when the band still needs calibrating
}

//------------------------------------------------------------------------------
// SD card: every calibration slot as DIPSTICK/SLOTn.CAL (the same format as the
// NanoVNA-D's SAVE CAL, so stock firmware can load them too). The card's file
// buffers live in spi_buffer, so nothing is drawn while a file is open.
//------------------------------------------------------------------------------
#ifdef __USE_SD_CARD__
static void dt_sd_name(char *n, int id) { strcpy(n, "DIPSTICK/SLOT0.CAL"); n[13] = '0' + id; }

// Returns the number of slots written, or -1 with no card
static int dt_sd_backup(void) {
  char name[20];
  if (f_mount(fs_volume, "", 1) != FR_OK) return -1;
  f_mkdir("DIPSTICK");                             // fine if it is already there
  int n = 0;
  for (int id = 0; id < SAVEAREA_MAX; id++) {
    const properties_t *p = get_properties(id);
    dt_sd_name(name, id);
    if (!p) { f_unlink(name); continue; }          // empty slot: no stale file
    UINT w = 0;
    if (f_open(fs_file, name, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) continue;
    f_write(fs_file, p, sizeof(properties_t), &w);
    if (f_close(fs_file) == FR_OK && w == sizeof(properties_t)) n++;
  }
  DT_LOG("sd backup %d", n);
  return n;
}

// Each valid DIPSTICK/SLOTn.CAL goes back into slot n; mark != 0 labels them.
// Returns the number restored, or -1 with no card
static int dt_sd_restore(uint8_t mark) {
  char name[20];
  if (f_mount(fs_volume, "", 1) != FR_OK) return -1;
  int n = 0;
  for (int id = 0; id < SAVEAREA_MAX; id++) {
    UINT r = 0;
    dt_sd_name(name, id);
    if (f_open(fs_file, name, FA_READ) != FR_OK) continue;
    bool ok = f_size(fs_file) == sizeof(properties_t) &&
              f_read(fs_file, &current_props, sizeof(properties_t), &r) == FR_OK && r == sizeof(properties_t);
    f_close(fs_file);
    ok = ok && current_props.magic == PROPERTIES_MAGIC &&
         dt_old_checksum((const uint32_t *)&current_props, sizeof(properties_t) - 4) == current_props.checksum &&
         (current_props._cal_status & CALSTAT_APPLY) && current_props._cal_sweep_points >= 2 &&
         current_props._cal_sweep_points <= SWEEP_POINTS_MAX;
    DT_LOG("sd restore %d: %s", id, ok ? "ok" : "skip");
    if (!ok) continue;
    if (mark) current_props._reserved = mark;
    caldata_save(id);
    n++;
  }
  // Back to a calibration that matches what is on screen
  if (dt_band >= 0) dt_select_band(dt_band);
  else { int sl = dt_any_cal_slot(); if (sl >= 0) load_properties(sl); }
  return n;
}
#else
static int dt_sd_backup(void) { return -1; }
static int dt_sd_restore(uint8_t mark) { (void)mark; return -1; }
#endif

static void dt_sd_result(int n, const char *what) {
  static char msg[16];
  if (n < 0) { U.sd_msg = TR("no card", "chýba karta"); return; }
  char *p = dt_fmt_uint(msg, n); strcpy(p, what);
  U.sd_msg = msg;
}

//------------------------------------------------------------------------------
// Tune mode
//------------------------------------------------------------------------------
static void dt_tune_apply(void) {
  U.tune_cal = dt_tune_set(U.tune_f);
  U.tune_have = 0; U.tune_best = 0;               // a new frequency starts a new best
  U.dirty = true;
}

static void dt_tune_open(void) {
  freq_t f = 14200000;
  if (dt_band >= 0) {
    f = dt_target_freq ? dt_target_freq : dt_band_center(dt_band);
    if (U.have && (U.res.flags & DTM_VALID) && !(U.res.flags & DTM_OPEN) &&
        U.res.f_dip >= frequency0 && U.res.f_dip <= frequency1) f = U.res.f_dip;   // start at the dip
  }
  U.tune_step = f >= 100000000 ? 3 : 2;            // 100 kHz on VHF and up, else 10 kHz
  freq_t st = dt_tune_steps[U.tune_step];
  U.tune_f = (f + st / 2) / st * st;
  dt_enter();
  dt_tune_reset();
  dt_tune_apply();
  dt_go(V_TUNE, 0);
}

static void dt_tune_move(int dir) {
  freq_t st = dt_tune_steps[U.tune_step], f = U.tune_f;
  if (dir > 0 && f + st <= FREQUENCY_MAX) f += st;
  if (dir < 0 && f >= FREQUENCY_MIN + st) f -= st;
  if (f != U.tune_f) { U.tune_f = f; dt_tune_apply(); }
}

// Back to a full sweep: the band in use, or the first calibration
static void dt_tune_leave(void) {
  set_sweep_points(SWEEP_POINTS_MAX);
  if (dt_band >= 0) dt_select_band(dt_band);
  else { int s = dt_any_cal_slot(); if (s >= 0) load_properties(s); }
}

// Frequency keypad: digits and one decimal point, then kHz or MHz
static void dt_kp_open(void) {
  U.kp[0] = 0; U.kp_err = NULL;
  dt_go(V_KEYPAD, 0);
}

static void dt_kp_press(char c) {
  int n = strlen(U.kp);
  U.kp_err = NULL;
  if (c == '<') { if (n) U.kp[n - 1] = 0; }
  else if (c == '.' ? !strchr(U.kp, '.') && n < DT_KP_LEN : n < DT_KP_LEN) { U.kp[n] = c; U.kp[n + 1] = 0; }
  U.dirty = true;
}

// Typed text times unit (1000 or 1000000) in Hz, 0 if empty or too big
static freq_t dt_kp_value(uint32_t unit) {
  uint64_t whole = 0, frac = 0, div = 1;
  bool point = false, digits = false;
  for (const char *s = U.kp; *s; s++) {
    if (*s == '.') { point = true; continue; }
    digits = true;
    if (!point) whole = whole * 10 + (*s - '0');
    else if (div < 1000000) { frac = frac * 10 + (*s - '0'); div *= 10; }
    if (whole > 100000000ULL) return 0;
  }
  if (!digits) return 0;
  uint64_t hz = whole * unit + frac * unit / div;
  return (freq_t)hz != hz ? 0 : (freq_t)hz;          // past what freq_t holds (32 bits on most units)
}

#ifdef DT_LITEVNA
#include "dt_tools.c"
static void dt_kp_back(void) { if (TL.kp) dt_tool_kp_done(0); else dt_go(V_TUNE, 0); }
#else
static void dt_kp_back(void) { dt_go(V_TUNE, 0); }
#endif
static void dt_kp_enter(uint32_t unit) {
  freq_t f = dt_kp_value(unit);
  if (!U.kp[0]) { dt_kp_back(); return; }          // nothing typed: back unchanged
  if (f < DT_KP_MIN || f > FREQUENCY_MAX) {
#ifdef DT_V2
    U.kp_err = f && f < DT_KP_MIN ? TR("Too low: 10 kHz or more", "Príliš nízka: aspoň 10 kHz") : TR("Too high for this unit", "Príliš vysoká pre tento prístroj");
#else
    U.kp_err = f && f < DT_KP_MIN ? TR("Too low: 10 kHz or more", "Príliš nízka: aspoň 10 kHz") : TR("Too high for the H4", "Príliš vysoká pre H4");
#endif
    U.dirty = true;
    return;
  }
#ifdef DT_LITEVNA
  if (TL.kp) { dt_tool_kp_done(f); return; }
#endif
  U.tune_f = f;
  while (U.tune_step > 0 && dt_tune_steps[U.tune_step] > f / 10) U.tune_step--;   // a step that fits
  dt_go(V_TUNE, 0);
  dt_tune_apply();
}

// Wait until nothing touches the screen
static void dt_touch_wait_up(void) {
  while (touch_check() != EVT_TOUCH_NONE) chThdSleepMilliseconds(10);
}

static void dt_touch_calibrate(void) {
  // Started by a tap, the finger is still on the row: let it lift first, or the
  // routine takes that same tap as its first point and shows only the second
  // (issue #19)
  dt_touch_wait_up();
  dt_restore_landscape();
  ui_touch_cal_exec();
  dt_apply_rotation();
  U.dirty = true;
}

static void dt_select(void) {
  switch (U.view) {
  case V_HELP: dt_back(); break;
  case V_CABLE_TBL: dt_back(); break;
  case V_MENU:
    switch (U.sel) {
      case M_CHECK:    if (dt_band >= 0) dt_open_check(); else dt_go(V_GROUPS, 0); break;
      case M_MULTI:    dt_multi_reset(); dt_go(V_MULTI, 0); dt_multi_scan(); break;
      case M_TUNE:     dt_tune_open(); break;
      case M_CABLE:    dt_go(V_CABLE, 0); break;
      case M_SAVED:    U.del_armed = 0; { int n = dt_saved_count(); dt_go(V_SAVED, n ? n - 1 : 0); } break;
      case M_CAL:      dt_go(V_CAL_SETUP, 0); break;
      case M_SETTINGS: dt_go(V_SETTINGS, 0); break;
      case M_ADV:      dt_go(V_ADV, 0); break;
    }
    break;
  case V_ADV:
    if (U.sel == A_COAXT) { U.cx_step = 0; U.cx_err = 0; if (!U.cx_lstep) U.cx_lstep = 1; dt_go(V_COAXT, 0); }
    else if (U.sel < A_COAXT) dt_chart_open(U.sel - A_SWR);
#ifdef DT_LITEVNA
    else dt_tool_open(U.sel - A_MATCH);
#endif
    break;
  case V_MULTI:
    if (U.sel < U.multi_n) dt_open_band(dt_groups[U.multi_group].first + U.sel);
    break;
  case V_GROUPS: {
    U.group = U.sel;
    int sel = 0;
    if (dt_band >= dt_groups[U.group].first && dt_band < dt_groups[U.group].first + dt_groups[U.group].count)
      sel = dt_band - dt_groups[U.group].first;
    dt_go(V_BANDS, sel);
    break;
  }
  case V_BANDS:     dt_open_band(dt_groups[U.group].first + U.sel); break;
  case V_CAL_SETUP: dt_cal_begin(U.sel); break;
  case V_CAL_STEP:  if (!U.cal_busy) dt_cal_measure(); break;
  case V_CAL_DONE:  dt_open_check(); break;
  case V_SETTINGS:
    switch (U.sel) {
      case S_THEME:  DT_CFG_THEME = (DT_CFG_THEME & (0xF0 | DT_THEME_SK)) | ((DT_THEME_IDX + 1) % DT_THEME_COUNT); break;
      case S_LANG:   DT_CFG_THEME ^= DT_THEME_SK; dt_lang = (DT_CFG_THEME & DT_THEME_SK) != 0; break;
      case S_BRIGHT: config._brightness = config._brightness >= 100 ? 25 : config._brightness + 25 - config._brightness % 25;
#ifdef __LCD_BRIGHTNESS__
                     lcd_setBrightness(config._brightness);
#endif
                     break;
      case S_SCREEN: DT_CFG_FLAGS ^= DT_FLAG_ROT_ALT; dt_apply_rotation(); break;
      case S_JOG:    DT_CFG_FLAGS ^= DT_FLAG_JOG_REV; break;
      case S_TOUCH:  dt_touch_calibrate(); break;
      case S_REF:    DT_CFG_FLAGS ^= DT_FLAG_Z75; break;
      case S_ITU: {
        int r = dt_itu >= DT_ITU_R3 ? DT_ITU_R1 : dt_itu + 1;
        dt_itu_store(r);
        dt_itu_apply(r);
        if (dt_band >= 0) dt_select_band(dt_band);   // refresh sweep to the region's band edges
        break;
      }
      case S_GEN:    if (++config._band_mode >= 3) config._band_mode = 0;
                     si5351_set_band_mode(config._band_mode); break;
      case S_DFU:
        if (!U.dfu_armed) { U.dfu_armed = 1; U.dirty = true; return; }   // first press asks
#ifdef __DFU_SOFTWARE_MODE__
        ui_enter_dfu();
#endif
        return;
      case S_BACKUP:  U.sd_armed = 0; dt_sd_result(dt_sd_backup(), TR(" saved", " uložené")); U.dirty = true; return;
      case S_RESTORE:
        if (!U.sd_armed) { U.sd_armed = 1; U.sd_msg = NULL; U.dirty = true; return; }   // first press asks
        U.sd_armed = 0; dt_sd_result(dt_sd_restore(0), TR(" restored", " obnovené")); U.dirty = true; return;
      case S_ABOUT:  dt_go(V_ABOUT, 0); return;
    }
    dt_save_config();
    U.dirty = true;
    break;
  case V_ABOUT: dt_back(); break;
  case V_SAVED: dt_saved_compare(U.sel); break;
  case V_TUNE:  U.tune_step = (U.tune_step + 1) % DT_TUNE_STEPS; U.dirty = true; break;   // jog push: next step
  case V_CHART: U.chart = (U.chart + 1) % DT_CHART_COUNT; U.dirty = true; break;          // jog push: next chart
  case V_CABLE:
    if (U.vf_edit) dt_vf_fire(U.vf_key);
    else if (U.cab_pick) dt_coax_choose(U.cab_pick_sel);
    else dt_cable_measure();
    break;
  case V_KEYPAD: dt_kp_enter(1000000); break;      // jog push: MHz
#ifdef DT_LITEVNA
  case V_TOOL:   dt_tool_select(); break;
#endif
  case V_COAXT:                                    // jog push: the main key
    if (U.cx_busy) break;
    if (U.cx_step == 0) { U.cx_step = 1; U.dirty = true; }
    else if (U.cx_step == 1) dt_cx_open();
    else if (U.cx_step == 2) dt_cx_short();
    else dt_back();
    break;
  }
}

static void dt_move(int dir) {
  if (U.view == V_TUNE) { dt_tune_move(dir); return; }
#ifdef DT_LITEVNA
  if (U.view == V_TOOL) { dt_tool_move(dir); return; }
#endif
  if (U.view == V_COAXT) {                         // jog sets the real length
    if (U.cx_step != 0) return;
    int v = U.cx_len10 + (dir > 0 ? 1 : -1) * dt_cx_steps[U.cx_lstep % 3];
    if (v < 0) v = 0;
    if (v > 9999) v = 9999;
    U.cx_len10 = (int16_t)v; U.dirty = true;
    return;
  }
  if (U.view == V_CABLE && U.vf_edit) {            // jog walks the keypad; push activates the key
    U.vf_key = (uint8_t)((U.vf_key + 12 + (dir > 0 ? 1 : -1)) % 12);
    U.dirty = true;
    return;
  }
  if (U.view == V_CABLE && U.cab_pick) {           // jog moves the highlight; SELECT saves it
    U.cab_pick_sel = (U.cab_pick_sel + DT_COAX_COUNT + (dir > 0 ? 1 : -1)) % DT_COAX_COUNT;
    U.dirty = true;
    return;
  }
  if (U.view == V_CABLE && dt_vf_on()) { dt_vf_nudge(dir); return; }   // don't wipe a typed VF by stepping cables
  if (U.view == V_CABLE) {                         // list closed: jog still steps the coax type
    int c = (DT_COAX_IDX + (dir > 0 ? 1 : DT_COAX_COUNT - 1)) % DT_COAX_COUNT;
    dt_coax_set(c);
    U.dirty = true;
    return;
  }
  if (U.view == V_CHART) {                         // jog moves the marker
    int mk = U.mk + dir;
    if (mk >= 0 && mk < DT_CHART_MAX) U.mk = mk;
    U.mk_set = 1; U.dirty = true;
    return;
  }
  if (U.view == V_CHECK) {                         // jog nudges the target frequency
    freq_t span = dt_band >= 0 ? dt_band_hi(dt_band) - dt_band_lo(dt_band) : frequency1 - frequency0;
    freq_t step = span / 50 ? span / 50 : 1;
    freq_t t = dt_target_freq ? dt_target_freq : get_sweep_frequency(ST_CENTER);
    if (dir > 0 && t + step <= frequency1) t += step;
    if (dir < 0 && t >= frequency0 + step) t -= step;
    dt_target_freq = t;
    U.dirty = true;
    return;
  }
  int n = dt_list_len();
  if (!n) return;
  U.del_armed = 0; U.sd_armed = 0; U.sd_msg = NULL; U.dfu_armed = 0;
  U.sel = (U.sel + n + (dir > 0 ? 1 : -1)) % n;
  U.dirty = true;
}

// Soft key k pressed on the current view
static void dt_key(int k) {
  switch (U.view) {
  case V_CHECK:
    if (k == 0) dt_band_step(-1);
    if (k == 1) {
      if (U.cmp_seq) { U.cmp_seq = 0; U.dirty = true; }   // CLEAR the saved curve
      else dt_go(V_GROUPS, 0);
    }
    if (k == 2) dt_band_step(1);
    if (k == 3) {
      if (!dt_cal_ok()) {                           // CAL: calibrate this band's range
        int sel = dt_band >= 0 ? 3 : 0;
        for (int i = 0; dt_band >= 0 && i < DT_CAL_PRESETS; i++)
          if (dt_band_lo(dt_band) >= dt_cal_ranges[i].lo && dt_band_hi(dt_band) <= dt_cal_ranges[i].hi) { sel = i; break; }
        dt_go(V_CAL_SETUP, sel);
      } else {                                      // SAVE, then show it in the list
        int i = dt_saved_add();
        if (i >= 0) { U.del_armed = 0; dt_go(V_SAVED, i); }
      }
    }
    if (k == 4) dt_go(V_MENU, M_CHECK);
    break;
  case V_MULTI:
    if (U.multi_busy) break;
    if (k == 0) { U.multi_group = (U.multi_group + 1) % DT_GROUPS; dt_multi_reset(); U.sel = 0; U.dirty = true; dt_multi_scan(); }
    if (k == 1) dt_multi_scan();
    if (k == 2) dt_back();
    if (k == 3) dt_select();
    break;
  case V_CAL_STEP:
    if (U.cal_busy) break;
    if (k == 0) dt_back();
    else if (U.cal_warn && k == 1) dt_cal_advance();
    else if (U.cal_warn == 4) dt_cal_redo_open();
    else dt_cal_measure();
    break;
  case V_CAL_DONE:
    if (k == 0) dt_cal_begin(U.cal_range);
    if (k == 1) dt_go(V_MENU, M_CHECK);
    if (k == 2) dt_open_check();
    break;
  case V_ABOUT:
    dt_back();
    break;
  case V_SAVED:
    if (!dt_saved_count()) { dt_back(); break; }
    if (k == 0) {
      if (!U.del_armed) U.del_armed = 1;            // first press asks, second deletes
      else {
        U.del_armed = 0;
        dt_saved_delete(U.sel);
        int n = dt_saved_count();
        if (U.sel >= n) U.sel = n ? n - 1 : 0;
      }
      U.dirty = true;
    }
    if (k == 1) dt_back();
    if (k == 2) dt_saved_compare(U.sel);
    break;
  case V_TUNE:
    if (k == 0) { U.tune_step = (U.tune_step + 1) % DT_TUNE_STEPS; U.dirty = true; }
    if (k == 1) dt_tune_move(-1);
    if (k == 2) dt_tune_move(1);
    if (k == 3) dt_kp_open();
    if (k == 4) dt_go(V_MENU, M_TUNE);
    break;
  case V_CHART:
    if (k == 0) { dt_band_step(-1); U.mk_set = 0; }
    if (k == 1) { U.chart = (U.chart + 1) % DT_CHART_COUNT; U.dirty = true; }
    if (k == 2) { dt_band_step(1); U.mk_set = 0; }
    if (k == 3) dt_go(V_ADV, A_SWR + U.chart);
    break;
  case V_CABLE:
    if (U.cab_busy) break;
    if (U.vf_edit) {
      if (k == 0) { U.vf_edit = 0; U.vf_err = 0; U.dirty = true; }
      if (k == 1) dt_vf_commit();
      break;
    }
    if (U.cab_pick) {
      if (k == 0) dt_coax_close();
      if (k == 1) dt_vf_open();
      if (k == 2) dt_coax_choose(U.cab_pick_sel);
      break;
    }
    if (k == 0) dt_coax_open();
    if (k == 1) { DT_CFG_FLAGS ^= DT_FLAG_METRES; dt_save_config(); U.dirty = true; }
    if (k == 2) dt_go(V_CABLE_TBL, 0);
    if (k == 3) dt_go(V_MENU, M_CABLE);
    if (k == 4) dt_cable_measure();
    break;
  case V_CABLE_TBL:
    if (k == 0) dt_back();
    break;
  case V_KEYPAD:
    if (k == 0) dt_kp_back();
    if (k == 1) dt_kp_enter(1000);
    if (k == 2) dt_kp_enter(1000000);
    break;
  case V_HELP:
    if (k == 0) dt_back();
    break;
#ifdef DT_LITEVNA
  case V_TOOL:
    dt_tool_key(k);
    break;
#endif
  case V_COAXT:
    if (U.cx_busy) break;
    if (U.cx_step == 0) {                          // MENU, STEP, -, +, NEXT
      if (k == 0) dt_back();
      if (k == 1) { U.cx_lstep = (U.cx_lstep + 1) % 3; U.dirty = true; }
      if (k == 2) dt_move(-1);
      if (k == 3) dt_move(1);
      if (k == 4) dt_select();
    } else if (U.cx_step < 3) {
      if (k == 0) dt_back();
      if (k == 1) dt_select();
    } else {
      bool use = dt_cx_vf_ok();
      if (k == 0) { U.cx_step = 0; U.dirty = true; }
      if (k == 1) {                                // units: keep the length the same
        float lm = dt_cx_len_m();
        DT_CFG_FLAGS ^= DT_FLAG_METRES; dt_save_config();
        float v = (DT_CFG_FLAGS & DT_FLAG_METRES) ? lm : lm * 3.28084f;
        U.cx_len10 = (int16_t)(v * 10.0f + 0.5f);
        U.dirty = true;
      }
      if (k == 2 && use) dt_cx_use_vf();
      if ((k == 2 && !use) || k == 3) dt_go(V_ADV, A_COAXT);
    }
    break;
  default:                                         // lists: UP DOWN BACK SELECT
    if (k == 0) dt_move(-1);
    if (k == 1) dt_move(1);
    if (k == 2) dt_back();
    if (k == 3) dt_select();
    break;
  }
}

//------------------------------------------------------------------------------
// Input
//------------------------------------------------------------------------------
// Landscape touch coordinates (from the touch calibration) to portrait screen coordinates
static void dt_touch_to_portrait(int lx, int ly, int *x, int *y) {
  if (DT_CFG_FLAGS & DT_FLAG_ROT_ALT) { *x = ly; *y = LCD_WIDTH - 1 - lx; }
  else                                { *x = LCD_HEIGHT - 1 - ly; *y = lx; }
}

static void dt_help_open(void) {
  if (!dt_help_text(U.view)) return;
  U.help_from = U.view; U.help_sel = U.sel;
  dt_go(V_HELP, 0);
}

static void dt_touch(int lx, int ly) {
  int x, y;
  dt_touch_to_portrait(lx, ly, &x, &y);
  if (y < DT_STATUS_H && x < DT_W / 2) { dt_help_open(); return; }   // tap the title: help
  if (y >= DT_KEYS_Y) {
    dt_build_model();                              // key layout for this view
    int k = dt_key_at(&M, x);
    if (k >= 0) dt_key(k);
    return;
  }
  int row_h = U.view == V_MENU || U.view == V_ADV ? DT_MENU_ROW_H : DT_LIST_ROW_H;
  if (dt_list_len() && y >= DT_STATUS_H) {
    // A long list is drawn with tighter rows (build_list): use the same height
    // here, or taps further down the list land on the row above
    if (dt_list_len() * row_h > DT_KEYS_Y - DT_STATUS_H) row_h = (DT_KEYS_Y - DT_STATUS_H) / dt_list_len();
    int i = (y - DT_STATUS_H) / row_h;
    if (i < dt_list_len()) { U.sel = i; dt_select(); }
    return;
  }
#ifdef DT_LITEVNA
  if (U.view == V_TOOL) { dt_tool_touch(x, y); return; }
#endif
  if (U.view == V_ABOUT) {                       // easter egg: 5 taps on the screen
    if (U.about_taps < 5 && ++U.about_taps == 5) U.dirty = true;
    return;
  }
  if (U.view == V_CHECK && y < DT_STATUS_H + 100) dt_go(V_MENU, M_CHECK);   // tap the SWR to open the menu
  if (U.view == V_CHECK && y >= DT_CHECK_TARGET_Y && y < DT_CHECK_TARGET_Y + DT_CHECK_ROW_H) {   // tap TARGET: snap to the mode center
    dt_mode_apply();
    U.dirty = true;
  }
  if (U.view == V_CHECK && y >= DT_CHECK_MODE_Y && y < DT_CHECK_MODE_Y + DT_CHECK_MODE_H) {   // tap MODE: next band-plan segment
    dt_mode_cycle(1);
    U.dirty = true;
  }
  if (U.view == V_TUNE && y < DT_STATUS_H + 100) dt_go(V_MENU, M_TUNE);
  if (U.view == V_TUNE && y >= DT_STATUS_H + 100 && y < DT_STATUS_H + 100 + DT_CHECK_ROW_H) dt_kp_open();   // tap FREQUENCY
  if (U.view == V_CABLE && !U.cab_busy) {
    if (U.vf_edit) {
      int vk = dt_vf_key_at(x, y);
      if (vk >= 0) dt_vf_fire(vk);
      return;
    }
    if (U.cab_pick) {
      dt_build_model();
      int hit = dt_coax_hit(&M, x, y);
      if (hit >= 0) dt_coax_choose(hit);             // tap a cable
      else if (hit < -1) dt_coax_close();            // tap the length card, or beside the box
      return;
    }
    if (y >= DT_CABLE_COAX_Y && y < DT_CABLE_COAX_Y + DT_CHECK_ROW_H) { dt_coax_open(); return; }
  }
  if (U.view == V_KEYPAD) { char c = dt_kp_key_at(x, y); if (c) dt_kp_press(c); }
  if (U.view == V_CHART) {                         // tap the chart: marker there
    dt_build_model();
    int i = dt_chart_hit(&M, x, y);
    if (i >= 0) { U.mk = i; U.mk_set = 1; U.dirty = true; }
  }
}

// Jog held up or down: keep moving until it is let go. Starts after 0.4 s,
// then about 8 steps a second, speeding up the longer it is held. The screen
// updates every step; sweeps wait until the jog is released.
#define DT_HOLD_DELAY   MS2ST(400)
static void dt_jog_hold(int d) {
  if (U.view == V_CABLE && !U.cab_pick) return;    // each saved coax or custom VF step: no repeat. The list and keypad may scroll.
  systime_t t0 = chVTGetSystemTimeX(), last = t0;
  int n = 0;
  if (U.dirty) dt_render();
  while (get_buttons() & (BUTTON_UP | BUTTON_DOWN)) {
    chThdSleepMilliseconds(10);
    systime_t now = chVTGetSystemTimeX();
    if (now - t0 < DT_HOLD_DELAY) continue;
    if (now - last < (n < 8 ? MS2ST(120) : MS2ST(60))) continue;
    last = now;
    int steps = n < 24 ? 1 : n < 48 ? 3 : 8;      // faster after 2 s, faster still after 4 s
    for (int i = 0; i < steps; i++) dt_move(d);
    n++;
    if (U.dirty) dt_render();
  }
  last_button = get_buttons();                     // the release is not a new press
  last_button_down_ticks = chVTGetSystemTimeX();
}

static void dt_ui_input(void) {
  if (operation_requested & OP_LEVER) {
    uint16_t status = btn_check();
    if (status & EVT_BUTTON_SINGLE_CLICK) {
      if (btn_wait_release() == EVT_BUTTON_DOWN_LONG) dt_back();
      else if (U.view == V_CHECK) { dt_mode_cycle(1); U.dirty = true; }   // jog push: next MODE (hold or MENU: back)
      else if (U.view == V_CAL_STEP && U.cal_warn == 4) dt_cal_redo_open();
      else if (U.view == V_CAL_STEP && U.cal_warn) dt_cal_measure();
      else dt_select();
    }
    // The jog's UP/DOWN are for the landscape screen. Turned on its side with the
    // ports on top, rolling the wheel up sends DOWN, so swap them; the flipped
    // screen turns the H4 over and swaps them back. Settings > Jog reverses both.
    int d = (status & EVT_UP) ? 1 : (status & EVT_DOWN) ? -1 : 0;
    if (DT_CFG_FLAGS & DT_FLAG_ROT_ALT) d = -d;
    if (DT_CFG_FLAGS & DT_FLAG_JOG_REV) d = -d;
    if (d) { dt_move(d); dt_jog_hold(d); }
  }
  if (operation_requested & OP_TOUCH) {
    int status = touch_check();
    if (status == EVT_TOUCH_PRESSED) {
      int lx, ly;
      touch_position(&lx, &ly);
      dt_touch(lx, ly);
      dt_touch_wait_up();   // (not "until RELEASED": a routine run by the tap may have seen the release already)
    }
  }
  if (U.dirty && U.active) dt_render();
}
#endif // __DT_UI__
