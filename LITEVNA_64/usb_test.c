/*
 * DipStick for the LiteVNA 64: a PC test of the USB shell (make test).
 *
 * Builds the real usb.c and shell.c against memory standing in for the chip's registers,
 * and plays the host the way NanoVNA-Saver does: it finds the unit with a bare CR, reads
 * info and version, and fetches sweeps with scan / frequencies / data. Packets go through
 * the driver's own endpoint buffers, 64 bytes at a time. The measurement is a stand-in
 * (S11 = f / 4 GHz, -f / 8 GHz), and each calibration source subtracts its own constant,
 * so the test also sees which calibration the shell picked. What it cannot test is the chip:
 * enumeration on a real host is for the unit itself.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>

static uint32_t fake_mem[0x4000];
#define REG(a) (fake_mem[((uint32_t)(a) & 0xFFFF) / 4])
#include "hw.h"
/* An endpoint register as the chip has it: the done flags (CTR) clear when written 0 and
   stay when written 1; the data toggles and the status bits flip where written 1; SETUP is
   read-only; type, kind and address are written plainly */
static void ept_write(int n, uint32_t w) {
  uint32_t old = REG(0x40005C00 + 4 * n);
  REG(0x40005C00 + 4 * n) = (w & 0x070F) | (old & 0x0800) | (old & w & 0x8080) | ((old ^ w) & 0x7070);
}
#define EPT_WRITE(n, v) ept_write((n), (v))

static int fails;
#define CHECK(c, what) do { if (c) printf("  ok   %s\n", what); else { printf("  FAIL %s\n", what); fails++; } } while (0)

/* The board, as far as usb.c needs it */
static uint32_t fake_ms;
uint32_t now_ms(void) { return fake_ms++; }
void delay_us(uint32_t us) { (void)us; }
int clock_on_tcxo(void) { return 1; }
static void host_service(void);
void wdt_feed(void) { host_service(); }
static int dfu_asked, reset_asked;
void chip_reset(void) { reset_asked = 1; }

#include "usb.c"

/* What shell.c takes from dipstick.c */
typedef uint64_t freq_t;
#define FREQUENCY_MIN 50000U
#define FREQUENCY_MAX 6300000000ULL
#define SWEEP_POINTS_MAX 201
#define SAVEAREA_MAX 5
#define CALSTAT_APPLY 0x100
#define CALSTAT_ET 0x080
#define ETERM_ES 1
#define ETERM_ET 3
#define DT_LV_VERSION "V0.5"
#define DT_VERSION "DT-1.14"
#include "rf.h"
typedef struct {
  freq_t _cal_frequency0, _cal_frequency1, _frequency0, _frequency1;
  uint16_t _cal_status, _sweep_points, _cal_sweep_points;
  float _cal_data[5][SWEEP_POINTS_MAX][2];
} properties_t;
static properties_t current_props, slots[SAVEAREA_MAX];
static bool slot_ok[SAVEAREA_MAX];
#define frequency0       current_props._frequency0
#define frequency1       current_props._frequency1
#define sweep_points     current_props._sweep_points
#define cal_frequency0   current_props._cal_frequency0
#define cal_frequency1   current_props._cal_frequency1
#define cal_status       current_props._cal_status
static const properties_t *get_properties(int id) { return id >= 0 && id < SAVEAREA_MAX && slot_ok[id] ? &slots[id] : NULL; }
static int dt_find_cal_slot(freq_t lo, freq_t hi) {     /* as dt_analyzer.c */
  int best = -1; freq_t best_span = 0;
  for (int id = 0; id < SAVEAREA_MAX; id++) {
    const properties_t *p = get_properties(id);
    if (p == NULL || !(p->_cal_status & CALSTAT_APPLY)) continue;
    if (p->_cal_frequency0 > lo || p->_cal_frequency1 < hi) continue;
    freq_t span = p->_cal_frequency1 - p->_cal_frequency0;
    if (best < 0 || span < best_span) { best = id; best_span = span; }
  }
  return best;
}
/* Stand-ins: the "error terms" are offsets each calibration carries, S11's in _cal_data[0][0]
   and S21's in _cal_data[3][0] (the real correction is checked by cal_test.c) */
static void cal_interpolate_from(const properties_t *p, freq_t f, float c[4][2]) {
  (void)f; memset(c, 0, sizeof(float) * 8); c[0][0] = p->_cal_data[0][0][0]; c[3][0] = p->_cal_data[3][0][0];
}
static void apply_error_term(float d[2], float c[][2]) { d[0] -= c[0][0]; }
static void apply_s21(float s21[2], const float s11a[2], const float es[2], const float et[2]) { (void)s11a; (void)es; s21[0] -= et[0]; }
/* raw readings: S11 f/4e9 - j f/8e9, S21 f/2e9 + j0.5 */
static freq_t rf_f; static int rf_count, rf_count21;
void rf_set_freq(uint64_t hz) { rf_f = hz; }
int rf_measure(cf_t *g, cf_t *t, int mult) {
  (void)mult; g->re = rf_f / 4e9f; g->im = -(rf_f / 8e9f); rf_count++;
  if (t) { t->re = rf_f / 2e9f; t->im = 0.5f; rf_count21++; }
  return 1;
}
static void ui_enter_dfu(void) { dfu_asked = 1; }

#include "shell.c"

/* The host: takes each IN packet the driver loads, and sends OUT packets */
static char got[200000]; static size_t got_n;
static int packets, zlps, host_away;
#define EPT1 USB_EPT(1)
/* INTSTS as the chip shows it: CTR and the lowest endpoint with a transfer done */
static void intsts_update(void) {
  for (int e = 0; e < 8; e++) if (USB_EPT(e) & 0x8080) { USB_INTSTS = 0x8000u | (USB_EPT(e) & 0x8000 ? 0x10u : 0) | (uint32_t)e; return; }
  USB_INTSTS = 0;
}
/* An IN token on EP1: if the driver has a packet ready (status VALID), the host takes it,
   and the chip sets the done flag and goes back to NAK */
static void host_service(void) {
  if (!host_away && (EPT1 & 0x0030) == TX_VALID) {
    uint16_t n = BT(1, 1) & 0x3FF;
    uint8_t b[64]; pma_read(BUF_EP1_TX, b, n);
    if (got_n + n < sizeof got) { memcpy(got + got_n, b, n); got_n += n; }
    packets++; if (!n) zlps++;
    REG(0x40005C04) = (EPT1 & ~0x0030u) | TX_NAK | EP_CTR_TX;
  }
  intsts_update();
}
/* OUT packets on EP2, each only once the driver has said VALID (else the chip NAKs: wait) */
static void unit_run(void);
static void host_send(const char *s) {
  size_t n = strlen(s);
  for (size_t o = 0; o < n; o += 64) {
    uint16_t k = (uint16_t)(n - o > 64 ? 64 : n - o);
    for (int w = 0; (USB_EPT(2) & 0x3000) != RX_VALID && w < 100; w++) unit_run();
    if ((USB_EPT(2) & 0x3000) != RX_VALID) { printf("  (EP2 never ready for the next packet)\n"); return; }
    pma_write(BUF_EP2_RX, (const uint8_t *)s + o, k);
    BT(2, 3) = (BT(2, 3) & ~0x3FFu) | k;
    REG(0x40005C08) = (USB_EPT(2) & ~0x3000u) | 0x2000 | EP_CTR_RX;   /* received: NAK until set VALID again */
    intsts_update();
    usb_poll(); host_service();
  }
}
/* The firmware's loops: poll and run lines until the reply has gone out */
static void unit_run(void) {
  for (int i = 0; i < 2000; i++) { host_service(); usb_service(); host_service(); usb_poll(); }
}
/* One command: what came back, with the echo line taken off, as NanoVNA-Saver reads it */
static char *exec(const char *cmd) {
  got_n = 0;
  char line[128]; snprintf(line, sizeof line, "%s\r", cmd);
  host_send(line);
  unit_run();
  got[got_n] = 0;
  return got;
}
static int count_lines(const char *s) { int n = 0; for (; *s; s++) if (*s == '\n') n++; return n; }
static bool ends_with_prompt(const char *s) { size_t n = strlen(s); return n >= 4 && !strcmp(s + n - 4, "ch> "); }
/* The lines between the echo and the prompt */
static int body(const char *s, char lines[][96], int max) {
  int n = 0; const char *p = strstr(s, "\r\n");
  if (!p) return 0;
  p += 2;
  while (*p && n < max) {
    const char *e = strstr(p, "\r\n");
    if (!e) break;
    size_t k = (size_t)(e - p); if (k > 95) k = 95;
    memcpy(lines[n], p, k); lines[n][k] = 0; n++;
    p = e + 2;
  }
  return n;
}
static char L[500][96];

/* Control transfers on EP0, as a host enumerating: SETUP, then IN packets until a short one */
static uint8_t ctl[512]; static int ctl_n;
static void ep0_in_take(void) {               /* one IN token on EP0 */
  uint16_t n = BT(0, 1) & 0x3FF;
  if (ctl_n + n <= (int)sizeof ctl) pma_read(BUF_EP0_TX, ctl + ctl_n, n);
  ctl_n += n;
  REG(0x40005C00) = (USB_EPT(0) & ~0x0030u) | TX_NAK | EP_CTR_TX;
  intsts_update(); usb_poll(); intsts_update();
}
static int control(uint8_t type, uint8_t req, uint16_t value, uint16_t index, uint16_t len) {
  uint8_t st[8] = {type, req, (uint8_t)value, (uint8_t)(value >> 8), (uint8_t)index, (uint8_t)(index >> 8), (uint8_t)len, (uint8_t)(len >> 8)};
  pma_write(BUF_EP0_RX, st, 8);
  BT(0, 3) = (BT(0, 3) & ~0x3FFu) | 8;
  REG(0x40005C00) = (USB_EPT(0) & ~0x3000u) | 0x2000 | EP_CTR_RX | EP_SETUP;
  intsts_update(); usb_poll();
  REG(0x40005C00) &= ~(uint32_t)EP_SETUP; intsts_update();
  ctl_n = 0;
  if ((USB_EPT(0) & 0x30) == TX_STALL) return -1;
  for (int k = 0; k < 20 && (USB_EPT(0) & 0x30) == TX_VALID; k++) {
    uint16_t n = BT(0, 1) & 0x3FF;
    ep0_in_take();
    if (n < 64) break;
  }
  return ctl_n;
}

int main(void) {
  usb_start();
  printf("Enumeration:\n");
  CHECK(!(USB_CFG & 2) && (USB_DEVADDR & 0x80), "started: pull-up on, the core answers at address 0");
  CHECK((CRM_CFG >> 22 & 3) == 1 && !(CRM_CFG >> 27 & 1) && !(CRM_MISC3 >> 8 & 1), "USB clock: the PLL (48 MHz from the TCXO) undivided");
  int n = control(0x80, 6, 0x0100, 0, 64);
  CHECK(n == 18 && ctl[0] == 18 && ctl[1] == 1 && ctl[7] == 64 && ctl[8] == 0x83 && ctl[9] == 0x04 && ctl[10] == 0x40 && ctl[11] == 0x57,
        "device descriptor: 18 bytes, 64-byte EP0, VID 0483 PID 5740");
  n = control(0x00, 5, 9, 0, 0);
  CHECK(n == 0 && (USB_DEVADDR & 0x7F) == 9 && (USB_DEVADDR & 0x80), "SET_ADDRESS 9 takes effect after its status stage");
  n = control(0x80, 6, 0x0200, 0, 255);
  { int sum = 0, ok = n == 67 && ctl[2] == 67 && ctl[4] == 2;
    for (int i = 0; ok && i < n; i += ctl[i]) { if (!ctl[i]) { ok = 0; break; } sum += ctl[i]; }
    CHECK(ok && sum == 67, "configuration descriptor: 67 bytes in two packets, its parts adding up to 67"); }
  n = control(0x80, 6, 0x0200, 0, 9);
  CHECK(n == 9, "asked for its first 9 bytes only, it sends 9");
  n = control(0x80, 6, 0x0302, 0x0409, 255);
  { char nm[40] = {0}; for (int i = 2, k = 0; i < n && k < 39; i += 2) nm[k++] = (char)ctl[i];
    CHECK(!strcmp(nm, "DipStick LiteVNA 64"), "product name: DipStick LiteVNA 64"); }
  n = control(0x80, 6, 0x0303, 0x0409, 255);
  CHECK(n == 2 + 2 * 24, "serial number: the chip's 24-digit ID");
  n = control(0x80, 6, 0x0600, 0, 10);
  CHECK(n < 0, "a request it does not know (device qualifier) is stalled, as USB 2.0 full speed wants");
  n = control(0x00, 9, 1, 0, 0);
  CHECK(n == 0 && configured, "SET_CONFIGURATION 1: configured");
  n = control(0x21, 0x22, 3, 0, 0);
  CHECK(n == 0, "SET_CONTROL_LINE_STATE (a program opens the port)");
  printf("Data:\n");
  CHECK((USB_EPT(1) & 0x30) == TX_NAK && (USB_EPT(2) & 0x3000) == RX_VALID && (USB_EPT(1) & 0x0F) == 1 && (USB_EPT(2) & 0x0F) == 2,
        "configured: EP1 IN waits (NAK), EP2 OUT takes data (VALID)");
  frequency0 = 13825000; frequency1 = 14525000; sweep_points = 101;
  current_props._cal_status = CALSTAT_APPLY; cal_frequency0 = 1000000; cal_frequency1 = 30000000;
  current_props._cal_data[0][0][0] = 0.1f;
  slots[2]._cal_status = CALSTAT_APPLY | CALSTAT_ET; slots[2]._cal_frequency0 = 50000000; slots[2]._cal_frequency1 = 300000000;
  slots[2]._cal_sweep_points = 101; slots[2]._cal_data[0][0][0] = 0.2f; slots[2]._cal_data[3][0][0] = 0.05f; slot_ok[2] = true;
  slots[3]._cal_status = CALSTAT_APPLY; slots[3]._cal_frequency0 = 50000; slots[3]._cal_frequency1 = 900000000;
  slots[3]._cal_data[0][0][0] = 0.3f; slot_ok[3] = true;

  printf("Finding the unit:\n");
  got_n = 0; host_send("\r"); for (int i = 0; i < 5; i++) { host_service(); usb_poll(); } got[got_n] = 0;
  CHECK(!strncmp(got, "\r\nch> ", 6), "a bare CR gets \"\\r\\nch> \" back at once, before any loop runs (NanoVNA-Saver: \"vh\")");

  printf("info, version, help:\n");
  char *r = exec("info");
  CHECK(!strncmp(r, "info\r\n", 6) && ends_with_prompt(r), "info is echoed and ends with the prompt");
  CHECK(strstr(r, "LiteVNA 64") && !strstr(r, "NanoVNA-H") && !strstr(r, "NanoVNA-F") && !strstr(r, "tinySA") && !strstr(r, "AVNA"),
        "info names the LiteVNA 64 and no other device NanoVNA-Saver looks for");
  r = exec("version");
  { int n = body(r, L, 4); const char *p = L[0]; while (*p && (*p < '0' || *p > '9')) p++;
    int ma = -1, mi = -1; sscanf(p, "%d.%d", &ma, &mi);
    CHECK(n == 1 && ma == 0 && mi >= 2 && mi < 7, "version parses as 0.x, from 0.2 to 0.7 (NanoVNA-Saver then uses scan, frequencies, data)"); }
  r = exec("help");
  CHECK(strstr(r, "scan") && !strstr(r, "capture") && !strstr(r, "bandwidth") && !strstr(r, "sn:"),
        "help lists scan, and nothing NanoVNA-Saver would then call that is not there");

  printf("Sweeps, the way NanoVNA-Saver fetches them:\n");
  int before = rf_count, before21 = rf_count21;
  r = exec("scan 1000000 30000000 101");
  CHECK(body(r, L, 4) == 0 && rf_count - before == 101 && rf_count21 - before21 == 101 && ends_with_prompt(r),
        "scan measures 101 points on both ports and prints nothing");
  r = exec("frequencies");
  { int n = body(r, L, 500); bool ok = n == 101;
    for (int i = 0; ok && i < n; i++) ok = (uint32_t)strtoul(L[i], 0, 10) == 1000000u + (uint32_t)((uint64_t)29000000u * i / 100);
    CHECK(ok, "frequencies: 101 lines, 1 MHz to 30 MHz evenly"); }
  before = rf_count;
  r = exec("data 0");
  { int n = body(r, L, 500); bool ok = n == 101 && rf_count == before;
    for (int i = 0; ok && i < n; i++) { float a, b; freq_t f = 1000000u + (uint32_t)((uint64_t)29000000u * i / 100);
      ok = sscanf(L[i], "%f %f", &a, &b) == 2 && fabsf(a - (f / 4e9f - 0.1f)) < 2e-6f && fabsf(b + f / 8e9f) < 2e-6f; }
    CHECK(ok, "data 0 after scan: the scan's 101 points, corrected with the calibration in use (offset 0.1)"); }
  r = exec("data 1");
  { int n = body(r, L, 500); bool ok = n == 101 && rf_count == before;
    for (int i = 0; ok && i < n; i++) { float a, b; freq_t f = 1000000u + (uint32_t)((uint64_t)29000000u * i / 100);
      ok = sscanf(L[i], "%f %f", &a, &b) == 2 && fabsf(a - f / 2e9f) < 2e-6f && fabsf(b - 0.5f) < 2e-6f; }
    CHECK(ok, "data 1 after scan: the same scan's S21, raw (the calibration in use has no THRU)"); }
  before = rf_count;
  r = exec("data 0");
  CHECK(body(r, L, 500) == 101 && rf_count - before == 101, "data 0 again measures afresh");
  r = exec("data 1");
  CHECK(body(r, L, 500) == 101 && rf_count - before == 101, "...and data 1 right after reads what that measured");
  r = exec("data 1");
  CHECK(body(r, L, 500) == 101 && rf_count - before == 202, "...but a second data 1 measures again");

  r = exec("scan 100000000 200000000 101 0b110");
  { int n = body(r, L, 500); bool ok = n == 101;
    for (int i = 0; ok && i < n; i++) { float a, b, c, d; freq_t f = 100000000u + (uint32_t)((uint64_t)100000000u * i / 100);
      ok = sscanf(L[i], "%f %f %f %f", &a, &b, &c, &d) == 4 && fabsf(a - (f / 4e9f - 0.2f)) < 2e-6f &&
           fabsf(c - (f / 2e9f - 0.05f)) < 2e-6f && fabsf(d - 0.5f) < 2e-6f; }
    CHECK(ok, "scan with mask 0b110: S11 and S21 on each line, corrected with saved slot 3 (the closest that covers 100-200 MHz) and its THRU"); }
  r = exec("cal");
  CHECK(strstr(r, "saved slot 3") != NULL && strstr(r, "with a THRU") != NULL, "cal says so, with a THRU");
  before21 = rf_count21;
  r = exec("scan 100000000 200000000 101 3");
  CHECK(body(r, L, 500) == 101 && rf_count21 == before21, "a scan that prints no S21 doesn't measure port 2 (a third faster)");
  r = exec("scan 5650000000 6300000000 11 3");
  { int n = body(r, L, 500); unsigned long long f = 0; float a, b; bool ok = n == 11 && sscanf(L[10], "%llu %f %f", &f, &a, &b) == 3 && f == 6300000000ull && fabsf(a - 1.575f) < 1e-5f;
    CHECK(ok, "5.65-6.3 GHz (past 32 bits): frequencies whole, nothing covers it, so S11 comes uncorrected"); }
  r = exec("cal");
  CHECK(strstr(r, "none") != NULL, "cal says none");

  printf("401 points with frequencies (more than the output buffer holds):\n");
  packets = zlps = 0;
  r = exec("scan 50000 900000000 401 7");
  { int n = body(r, L, 500); unsigned long f = 0; float a, b, c, d;
    CHECK(n == 401 && sscanf(L[400], "%lu %f %f %f %f", &f, &a, &b, &c, &d) == 5 && f == 900000000ul && ends_with_prompt(r),
          "401 lines come through whole, the last at 900 MHz, then the prompt");
    CHECK(packets > 200, "sent in 64-byte packets, the driver waiting for the host as it goes"); }

  printf("sweep, then data, as older programs do:\n");
  r = exec("sweep 14000000 14350000 51");
  CHECK(body(r, L, 4) == 0 && ends_with_prompt(r), "sweep sets the range quietly");
  r = exec("sweep");
  CHECK(strstr(r, "14000000 14350000 51") != NULL, "sweep alone shows it");
  r = exec("data");
  CHECK(body(r, L, 500) == 51, "data measures the 51 points");
  r = exec("sweep 7.0M 7.3M 11");
  CHECK(strstr(exec("sweep"), "7000000 7300000 11") != NULL, "frequencies can be written 7.0M");

  printf("Mistakes and typing:\n");
  r = exec("scan 5 10");
  CHECK(strstr(r, "usage: scan") && ends_with_prompt(r), "a frequency out of range gets the usage line");
  CHECK(strstr(exec("scan 6000000000 6400000000 11"), "usage: scan") != NULL, "past 6.3 GHz is refused");
  CHECK(strstr(exec("sweep 5.65G 5.85G 21"), "usage") == NULL && strstr(exec("sweep"), "5650000000 5850000000 21") != NULL, "5.65G written with G");
  CHECK(strstr(exec("sweep 3000000 1000000"), "usage: sweep") != NULL, "stop below start is refused");
  CHECK(strstr(exec("scan 1000000 2000000 402"), "usage: scan") != NULL, "more than 401 points is refused");
  r = exec("bogus");
  CHECK(strstr(r, "bogus?") && ends_with_prompt(r), "an unknown command is named back with a ?");
  r = exec("verx\bsion");
  CHECK(strstr(r, "DipStick " DT_LV_VERSION) != NULL, "backspace works, for typing in a terminal");
  got_n = 0; host_send("info\r\n"); unit_run(); got[got_n] = 0;
  { int prompts = 0; for (char *p = got; (p = strstr(p, "ch> ")); p++) prompts++;
    CHECK(prompts == 1, "CR LF runs the line once"); }
  got_n = 0; host_send("ver"); host_send("sion\r"); unit_run(); got[got_n] = 0;
  CHECK(strstr(got, "DipStick " DT_LV_VERSION) != NULL, "a line split across two packets");
  exec("reset dfu");
  CHECK(dfu_asked && reset_asked, "reset dfu: update mode");

  printf("Nobody reading:\n");
  host_away = 1; tx_dead = 0;
  CHECK((USB_EPT(2) & 0x3000) == RX_VALID, "after each line EP2 takes data again");
  uint32_t t0 = fake_ms;
  for (int i = 0; i < 3000; i++) usb_putc('x');
  /* the test clock moves 1 ms each time it is read, once a character here: 1024 fill the ring */
  CHECK(tx_dead && fake_ms - t0 < 1024 + 400, "output with no program reading is dropped after 300 ms, not waited on");
  host_away = 0;
  got_n = 0; host_send("version\r"); unit_run(); got[got_n] = 0;
  CHECK(strstr(got, "DipStick " DT_LV_VERSION) != NULL, "and replies go again once a line comes in");

  printf(fails ? "FAILED: %d failure(s)\n" : "ALL PASSED: 0 failure(s)\n", fails);
  return fails != 0;
}
