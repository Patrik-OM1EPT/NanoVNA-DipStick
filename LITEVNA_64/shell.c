// DipStick for the LiteVNA 64: the NanoVNA shell on the USB serial port.
//
// The commands and their output follow NanoVNA-D's, as PC programs use them (NanoVNA-Saver,
// NanoVNA-App, scripts): a line in, its output, then the "ch> " prompt. Only what a PC program
// needs to read sweeps is here:
//   info, version, help
//   sweep [start [stop [points]]]   the range the next data / scan uses (prints it with none)
//   scan start stop [points [mask]] measures it; mask bits: 1 frequency, 2 S11, 4 S21
//   frequencies                     the frequency of each point
//   data [0|1]                      S11 or S21, calibrated as below
//   cal                             which calibration the range uses
//   pause, resume                   accepted (DipStick sweeps only for its own screens)
//   reset [dfu]                     restart, or Zeenko's update mode
//
// The PC's sweeps are measured between the screen's own points and kept apart from them, so
// the screen goes on as it was. S11 is corrected with the calibration in use if it covers the
// whole range, otherwise with the saved one that covers it most closely (as the screens pick
// theirs), otherwise not at all ("cal" says which). S21 is corrected when that calibration has
// a THRU (made in the Filter / Loss tool), otherwise it is the raw ratio, as on any NanoVNA.
// Included by dipstick.c. GPL v3 or later.

#define SH_POINTS_MAX 401

static freq_t sh_f0, sh_f1;
static uint16_t sh_n;
static uint8_t sh_have, sh_fresh, sh_running;  // sh_fresh: 1 S11, 2 S21 measured and not yet read
static uint16_t sh_done;                      // points measured for the range
static float sh_s11[SH_POINTS_MAX][2], sh_s21[SH_POINTS_MAX][2];

//------------------------------------------------------------------------------
// Output
//------------------------------------------------------------------------------
static void sh_uint(uint64_t v) {
  char b[21]; int n = 0;
  do b[n++] = (char)('0' + v % 10); while (v /= 10);
  while (n) usb_putc(b[--n]);
}
static void sh_num(float v) {                 // six decimals, like NanoVNA-D's "%f"
  if (v != v) { usb_puts("nan"); return; }
  if (v < 0) { usb_putc('-'); v = -v; }
  if (v > 1e6f) v = 1e6f;
  uint64_t q = (uint64_t)((double)v * 1e6 + 0.5);
  sh_uint(q / 1000000u);
  usb_putc('.');
  uint32_t fr = (uint32_t)(q % 1000000u);
  for (uint32_t d = 100000; d; d /= 10) usb_putc((char)('0' + fr / d % 10));
}
static void sh_mhz(freq_t f) { sh_uint(f / 1000000u); usb_putc('.'); uint32_t r = (uint32_t)(f % 1000000u); for (uint32_t d = 100000; d; d /= 10) usb_putc((char)('0' + r / d % 10)); }

//------------------------------------------------------------------------------
// Input: whole numbers (0x and 0b allowed), and frequencies (1500000, 1.5M, 1500k)
//------------------------------------------------------------------------------
static bool sh_parse_uint(const char *s, uint32_t *out) {
  uint32_t v = 0, base = 10;
  if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { base = 16; s += 2; }
  else if (s[0] == '0' && (s[1] == 'b' || s[1] == 'B')) { base = 2; s += 2; }
  if (!*s) return false;
  for (; *s; s++) {
    uint32_t d = *s >= '0' && *s <= '9' ? (uint32_t)(*s - '0') : (*s | 32) >= 'a' && (*s | 32) <= 'f' ? (uint32_t)((*s | 32) - 'a' + 10) : 99;
    if (d >= base || v > (0xFFFFFFFFu - d) / base) return false;
    v = v * base + d;
  }
  *out = v;
  return true;
}
static bool sh_parse_freq(const char *s, freq_t *out) {
  uint64_t v = 0, frac = 0, div = 1;
  bool dot = false, any = false;
  for (; (*s >= '0' && *s <= '9') || *s == '.'; s++) {
    if (*s == '.') { if (dot) return false; dot = true; continue; }
    any = true;
    if (dot) { if (div < 1000000000u) { frac = frac * 10 + (uint64_t)(*s - '0'); div *= 10; } }
    else if ((v = v * 10 + (uint64_t)(*s - '0')) > 10000000000ull) return false;
  }
  uint64_t mul = 1;
  if (*s == 'k' || *s == 'K') { mul = 1000; s++; }
  else if (*s == 'M') { mul = 1000000; s++; }
  else if (*s == 'G' || *s == 'g') { mul = 1000000000; s++; }
  else if (*s == 'm') { mul = 1000000; s++; }
  if (*s || !any) return false;
  uint64_t f = v * mul + frac * mul / div;
  if (f < FREQUENCY_MIN || f > FREQUENCY_MAX) return false;
  *out = (freq_t)f;
  return true;
}

//------------------------------------------------------------------------------
// Measuring
//------------------------------------------------------------------------------
static void sh_default_range(void) {          // until a PC sets one: the screen's own sweep
  if (sh_have) return;
  sh_f0 = frequency0; sh_f1 = frequency1; sh_n = sweep_points; sh_have = 1;
}
static freq_t sh_freq(int i) {
  return sh_n > 1 ? sh_f0 + (freq_t)((uint64_t)(sh_f1 - sh_f0) * (uint32_t)i / (uint32_t)(sh_n - 1)) : sh_f0;
}
static const properties_t *sh_cal(int *slot) {
  *slot = -1;
  if ((cal_status & CALSTAT_APPLY) && cal_frequency0 <= sh_f0 && cal_frequency1 >= sh_f1) return &current_props;
  int id = dt_find_cal_slot(sh_f0, sh_f1);
  *slot = id;
  return id >= 0 ? get_properties(id) : NULL;
}
// One point; a stored calibration is read straight from flash, so the screen's stays as it is
static void sh_point(int i, const properties_t *cal, bool s21) {
  freq_t f = sh_freq(i);
  cf_t g, t = {0, 0};
  rf_set_freq(f);
  rf_measure(&g, s21 ? &t : 0, 1);
  float d[2] = {g.re, g.im}, e[2] = {t.re, t.im};
  if (cal) {
    float c[4][2];
    cal_interpolate_from(cal, f, c);
    apply_error_term(d, c);
    if (s21 && (cal->_cal_status & CALSTAT_ET)) apply_s21(e, d, c[ETERM_ES], c[ETERM_ET]);
  }
  sh_s11[i][0] = d[0]; sh_s11[i][1] = d[1];
  sh_s21[i][0] = e[0]; sh_s21[i][1] = e[1];
  usb_poll();
}
// mask bits: 1 frequency, 2 S11, 4 S21
static void sh_line(int i, uint32_t mask) {
  bool sp = false;
  if (mask & 1) { sh_uint(sh_freq(i)); sp = true; }
  if (mask & 2) { if (sp) usb_putc(' '); sh_num(sh_s11[i][0]); usb_putc(' '); sh_num(sh_s11[i][1]); sp = true; }
  if (mask & 4) { if (sp) usb_putc(' '); sh_num(sh_s21[i][0]); usb_putc(' '); sh_num(sh_s21[i][1]); }
  usb_puts("\r\n");
}
// The whole range, each point printed as it is measured (mask 0: nothing printed); port 2 too
// when s21 (a third more time)
static void sh_measure(uint32_t mask, bool s21) {
  int slot;
  const properties_t *cal = sh_cal(&slot);
  sh_done = 0;
  for (int i = 0; i < sh_n; i++) {
    sh_point(i, cal, s21);
    sh_done = (uint16_t)(i + 1);
    if (mask) sh_line(i, mask);
  }
}

//------------------------------------------------------------------------------
// Commands
//------------------------------------------------------------------------------
static bool sh_set_range(int argc, char **argv) {   // argv: start [stop [points]]
  sh_default_range();
  freq_t a, b; uint32_t n = sh_n;
  if (argc < 1 || !sh_parse_freq(argv[0], &a)) return false;
  if (argc >= 2) { if (!sh_parse_freq(argv[1], &b)) return false; }
  else b = sh_f1 > a ? sh_f1 : a;                 // start only: the stop stays, unless below it
  if (argc >= 3 && (!sh_parse_uint(argv[2], &n) || n < 1 || n > SH_POINTS_MAX)) return false;
  if (b < a) return false;
  sh_f0 = a; sh_f1 = b; sh_n = (uint16_t)n; sh_have = 1; sh_done = 0; sh_fresh = 0;
  return true;
}

static void sh_info(void) {
  usb_puts("Board: LiteVNA 64\r\n"
           "Firmware: DipStick " DT_LV_VERSION " (" DT_VERSION "), an antenna analyzer\r\n"
           "Measures port 1 (S11) and port 2 (S21); S21 is corrected after a THRU (Filter / Loss tool)\r\n"
           "Range: 50 kHz to 6.3 GHz, up to 401 points\r\n"
           "Calibration: the unit's own, chosen to cover the range (command: cal)\r\n"
           "Build: " __DATE__ " " __TIME__ "\r\n");
}

static void sh_cmd_cal(void) {
  int slot;
  sh_default_range();
  const properties_t *p = sh_cal(&slot);
  if (!p) { usb_puts("none: no calibration covers the range, S11 is not corrected\r\n"); return; }
  if (p == &current_props) usb_puts("in use on the screen, ");
  else { usb_puts("saved slot "); sh_uint((uint32_t)slot + 1); usb_puts(", "); }
  sh_mhz(p->_cal_frequency0); usb_puts(" to "); sh_mhz(p->_cal_frequency1); usb_puts(" MHz, ");
  sh_uint(p->_cal_sweep_points); usb_puts(" points, ");
  usb_puts(p->_cal_status & CALSTAT_ET ? "with a THRU (S21 corrected)\r\n" : "no THRU (S21 raw)\r\n");
}

static void shell_run(char *line) {
  char *argv[6]; int argc = 0;
  for (char *p = line; *p && argc < 6;) {
    while (*p == ' ' || *p == '\t') *p++ = 0;
    if (!*p) break;
    argv[argc++] = p;
    while (*p && *p != ' ' && *p != '\t') p++;
  }
  if (!argc) return;
  const char *cmd = argv[0];
  int n = argc - 1; char **a = argv + 1;

  if (!strcmp(cmd, "help"))
    usb_puts("Commands: help info version sweep scan frequencies data cal pause resume reset\r\n");
  else if (!strcmp(cmd, "info")) sh_info();
  else if (!strcmp(cmd, "version")) usb_puts("DipStick " DT_LV_VERSION " for the LiteVNA 64\r\n");
  else if (!strcmp(cmd, "pause") || !strcmp(cmd, "resume")) {}
  else if (!strcmp(cmd, "sweep")) {
    if (!n) { sh_default_range(); sh_uint(sh_f0); usb_putc(' '); sh_uint(sh_f1); usb_putc(' '); sh_uint(sh_n); usb_puts("\r\n"); }
    else if (!sh_set_range(n, a)) usb_puts("usage: sweep start(Hz) [stop(Hz) [points 1-401]]\r\n");
  }
  else if (!strcmp(cmd, "scan")) {
    uint32_t mask = 0;
    if (n < 2 || !sh_set_range(n > 3 ? 3 : n, a) || (n >= 4 && !sh_parse_uint(a[3], &mask)))
      usb_puts("usage: scan start(Hz) stop(Hz) [points 1-401 [outmask: 1 freq, 2 S11, 4 S21]]\r\n");
    else {                                    /* no mask (NanoVNA-Saver): data 0 and 1 follow, so both ports */
      bool s21 = !mask || (mask & 4);
      sh_measure(mask, s21); sh_fresh = s21 ? 3 : 1;
    }
  }
  else if (!strcmp(cmd, "frequencies")) {
    sh_default_range();
    for (int i = 0; i < sh_n; i++) { sh_uint(sh_freq(i)); usb_puts("\r\n"); }
  }
  else if (!strcmp(cmd, "data")) {
    uint32_t ch = 0;
    if (n && (!sh_parse_uint(a[0], &ch) || ch > 1)) { usb_puts("usage: data [0 S11 | 1 S21]\r\n"); return; }
    sh_default_range();
    uint8_t bit = ch ? 2 : 1;
    uint32_t mask = ch ? 4 : 2;
    if ((sh_fresh & bit) && sh_done == sh_n) {  // measured and not yet read (after scan, or the other channel's data)
      for (int i = 0; i < sh_n; i++) sh_line(i, mask);
      sh_fresh &= (uint8_t)~bit;
    } else {                                  // measured now, both ports: the other channel is usually asked next
      sh_measure(mask, true);
      sh_fresh = (uint8_t)(3 & ~bit);
    }
  }
  else if (!strcmp(cmd, "cal")) sh_cmd_cal();
  else if (!strcmp(cmd, "reset")) {
    usb_flush();
    if (n && !strcmp(a[0], "dfu")) ui_enter_dfu();
    chip_reset();
  }
  else { usb_puts(cmd); usb_puts("?\r\n"); }
}

// Called between sweep points and from the main loop: runs a command line, if one came
static void usb_service(void) {
  usb_poll();
  if (sh_running) return;
  const char *l = usb_line();
  if (!l) return;
  sh_running = 1;
  static char buf[96];
  strncpy(buf, l, sizeof buf - 1); buf[sizeof buf - 1] = 0;
  shell_run(buf);
  usb_line_done();
  sh_running = 0;
}
