/*
 * DipStick for the LiteVNA 64: signal source and receiver (port 1, and port 2 when asked).
 *
 * From AetherVNA's fw/vna.c (github.com/aethersdr/AetherVNA), Copyright (C) 2026 the
 * AetherSDR project, GPL v3 or later, written there from Silicon Labs AN619 (the MS5351M
 * follows the Si5351's registers), the MAX2871 datasheet, the AT32F403A reference manual
 * and the board map its probe firmware measured. Its tuning, settling times, IF gains and
 * capture are kept as they are; what changed for DipStick: port 2 is captured only when a
 * screen needs it (a third of the time saved otherwise), and the averaging, sweep and
 * calibration are DipStick's own.
 *
 * How it measures: below 100 MHz the MS5351M makes the stimulus (CLK2) and the LO (CLK0),
 * from 100 MHz two MAX2871s do. The LO is exactly 12 kHz above the stimulus in units of the
 * shared 24 MHz TCXO, and the processor is clocked from the same TCXO, so the IF is exactly
 * 41 cycles in every 2000 ADC samples (24 MHz / 41) and needs no frequency estimate. One
 * capture switches the stimulus to the reference path, then to port 1 (then port 2), taking a
 * Hann-windowed DFT of each segment; reflection and transmission are ratios to the reference.
 *
 * GPL v3 or later, like DipStick.
 */
#include "hw.h"
#include "rf.h"

#define FREQ_MIN   50000u
#define FREQ_MAX   6300000000ull        /* AetherVNA: every point to 6.3 GHz tunes and reads (6.0-6.3 past the MAX2871's datasheet) */
#define SPLIT_HZ   100000000u           /* MS5351M below, MAX2871 pair from here */
#define SEG_N      2000                 /* 41 IF cycles at 24 MHz / 41 */
#define IF_STEP    41                   /* (41 * i) mod 2000 is the IF phase index of sample i */
#define SETTLE_N   200                  /* samples dropped after each switch */
#define ADC_PERIOD 82u                  /* core cycles a conversion */
#define TXPOWER    0                    /* the lowest stimulus level: the only clean one below 100 MHz */

/* cos(2 pi k / 2000), built once by rotation in double precision */
static float cos_t[SEG_N];
static void table_init(void) {
  double c = 1, s = 0, cd = 0.99999506520185821, sd = 0.0031415874858795635;
  for (int k = 0; k < SEG_N; k++) {
    cos_t[k] = (float)c;
    double nc = c * cd - s * sd, ns = s * cd + c * sd; c = nc; s = ns;
    if ((k & 255) == 255) { double m = c * c + s * s; m = (3 - m) * 0.5; c *= m; s *= m; }   /* renormalise */
  }
}

//------------------------------------------------------------------------------
// MS5351M on PB10 / PB11 (bit-banged I2C, open drain), address 0x60
//------------------------------------------------------------------------------
#define I2C_HALF() delay_cycles(60)     /* about 400 kHz */
static void scl_high(void) { pin_set(P_I2C_SCL, 1); for (int t = 0; t < 1000 && !pin_read(P_I2C_SCL); t++) delay_cycles(48); }
static void i2c_start(void) { pin_set(P_I2C_SDA, 1); scl_high(); I2C_HALF(); pin_set(P_I2C_SDA, 0); I2C_HALF(); pin_set(P_I2C_SCL, 0); I2C_HALF(); }
static void i2c_stop(void)  { pin_set(P_I2C_SDA, 0); I2C_HALF(); scl_high(); I2C_HALF(); pin_set(P_I2C_SDA, 1); I2C_HALF(); }
static int i2c_bit(int b) { pin_set(P_I2C_SDA, b); I2C_HALF(); scl_high(); I2C_HALF(); int r = pin_read(P_I2C_SDA); pin_set(P_I2C_SCL, 0); I2C_HALF(); return r; }
static int i2c_byte(uint8_t b) { for (int i = 7; i >= 0; i--) i2c_bit(b >> i & 1); return !i2c_bit(1); }

static int ms_write(uint8_t reg, const uint8_t *v, int n) {
  i2c_start();
  int ok = i2c_byte(0x60 << 1) && i2c_byte(reg);
  for (int i = 0; ok && i < n; i++) ok = i2c_byte(v[i]);
  i2c_stop();
  return ok;
}
static int ms_w1(uint8_t reg, uint8_t v) { return ms_write(reg, &v, 1); }

/* AN619 parameter words: a + b / c */
static void ms_params(uint8_t *o, uint32_t a, uint32_t b, uint32_t c, uint8_t rdiv_log2) {
  uint32_t f = (uint32_t)(((uint64_t)128 * b) / c);
  uint32_t p1 = 128 * a + f - 512, p2 = 128 * b - c * f, p3 = c;
  o[0] = p3 >> 8; o[1] = p3; o[2] = (rdiv_log2 << 4) | ((p1 >> 16) & 3); o[3] = p1 >> 8; o[4] = p1;
  o[5] = ((p3 >> 12) & 0xF0) | ((p2 >> 16) & 0x0F); o[6] = p2 >> 8; o[7] = p2;
}

#define MS_C 1000000u
static uint32_t ms_last_d, ms_last_r;
static void ms_outputs_off(void) { ms_w1(3, 0xFF); uint8_t off[3] = {0x80, 0x80, 0x80}; ms_write(16, off, 3); ms_last_d = 0; }
static void ms_outputs_on(void) {
  uint8_t ctl[3] = {0x6C, 0x80, (uint8_t)(0x4C | TXPOWER)};   /* CLK0: PLL B (LO); CLK1 off; CLK2: PLL A (stimulus) */
  ms_write(16, ctl, 3);
  ms_w1(3, 0xFA);                                             /* CLK0 and CLK2 on */
}
/* Stimulus f on CLK2 (PLL A), LO f + 12 kHz on CLK0 (PLL B) */
static int ms_tune(uint64_t f) {
  uint32_t r = 1, d = 0, rl;
  for (rl = 0, r = 1; rl <= 7; rl++, r <<= 1) {
    d = (uint32_t)(900000000ull / (f * r)); d &= ~1u;
    if (d > 2048) continue;
    if (d >= 8 && f * r * d >= 600000000ull) break;
  }
  if (rl > 7 || d < 8) return -1;
  uint64_t u = (f * r * d + 12) / 24;                         /* PLL multiplier in units of 1e-6 */
  uint64_t ulo = u + 500ull * d * r;                          /* exactly 12 kHz above, in TCXO units */
  uint8_t w[8];
  ms_params(w, (uint32_t)(u / MS_C), (uint32_t)(u % MS_C), MS_C, 0);     ms_write(26, w, 8);
  ms_params(w, (uint32_t)(ulo / MS_C), (uint32_t)(ulo % MS_C), MS_C, 0); ms_write(34, w, 8);
  if (d != ms_last_d || r != ms_last_r) {
    ms_params(w, d, 0, 1, (uint8_t)rl); ms_write(42, w, 8);  /* MS0 (LO) */
    ms_write(58, w, 8);                                       /* MS2 (stimulus) */
    ms_last_d = d; ms_last_r = r;
  }
  ms_w1(177, 0xA0);                                           /* reset both PLLs */
  return 0;
}

//------------------------------------------------------------------------------
// MAX2871 pair: clock PA2, data PA3, LE PA1 (stimulus) / PA4 (LO)
//------------------------------------------------------------------------------
static void mx_write(uint8_t le, uint32_t w) {
  pin_set(le, 0); pin_set(P_SYN_CLK, 0);
  for (int i = 31; i >= 0; i--) {
    pin_set(P_SYN_DATA, w >> i & 1); delay_cycles(4);
    pin_set(P_SYN_CLK, 1); delay_cycles(4); pin_set(P_SYN_CLK, 0);
  }
  delay_cycles(4); pin_set(le, 1); delay_cycles(4); pin_set(le, 0);
}
#define MX_M 4000u
static uint32_t mx_r4(uint32_t diva, int on) {
  /* reserved 011, BS = 480 (VAS clock 50 kHz), fundamental feedback, DIVA, RFA_EN, APWR 0 */
  return (3u << 29) | (1u << 24) | (1u << 23) | (diva << 20) | (0xE0u << 12) | ((on ? 1u : 0u) << 5) | 4u;
}
static const uint32_t MX_R2 = (1u << 14) | (7u << 9) | (1u << 6) | 2u;    /* R = 1, CP = 7, PDP + */
static const uint32_t MX_R1 = (1u << 29) | (1u << 15) | (MX_M << 3) | 1u;  /* CPL = 01, P = 1, M */
static uint32_t mx_last_diva = 99;
static void mx_off(void) {
  for (int k = 0; k < 2; k++) {
    uint8_t le = k ? P_LE_LO : P_LE_STIM;
    mx_write(le, mx_r4(0, 0));
    mx_write(le, MX_R2 | (1u << 5));                          /* shut down */
  }
  mx_last_diva = 99;
}
static void mx_init(void) {
  for (int k = 0; k < 2; k++) {
    uint8_t le = k ? P_LE_LO : P_LE_STIM;
    mx_write(le, 0x00400005u); mx_write(le, mx_r4(0, 1)); mx_write(le, 0x0000000Bu);
    mx_write(le, MX_R2); mx_write(le, MX_R1);
  }
  mx_last_diva = 99;
}
static void mx_tune(uint64_t f) {
  uint32_t diva = 0;
  while (diva < 7 && (f << diva) < 3000000000ull) diva++;
  uint64_t vco = f << diva;
  uint64_t u = (vco + 3000) / 6000;                           /* VCO in 6 kHz units (24 MHz / M) */
  uint64_t ulo = u + (2ull << diva);                          /* exactly 12 kHz above at the output */
  if (diva != mx_last_diva) {
    mx_write(P_LE_STIM, mx_r4(diva, 1) | ((uint32_t)TXPOWER << 3)); mx_write(P_LE_LO, mx_r4(diva, 1));
    mx_last_diva = diva;
  }
  mx_write(P_LE_STIM, (uint32_t)((u / MX_M) << 15) | (uint32_t)((u % MX_M) << 3));
  mx_write(P_LE_LO, (uint32_t)((ulo / MX_M) << 15) | (uint32_t)((ulo % MX_M) << 3));
}

//------------------------------------------------------------------------------
// Band, gain and tuning. Settling measured on AetherVNA's bench unit: the MS5351M needs
// about 6 ms after its PLL reset, the MAX2871 pair 1 ms, a band change 20 ms.
//------------------------------------------------------------------------------
#define SETTLE_LOW_US  6000
#define SETTLE_HIGH_US 1000
#define SETTLE_BAND_US 20000
static int band = -1;                   /* 0 low (MS5351M), 1 high (MAX2871), -1 off */
static uint64_t cur_hz;

/* IF gain by frequency, measured with a thru: keeps the IF well clear of clipping.
   The ratio does not change with gain, so a calibration holds across it. */
static int gain_for(uint64_t f) {      /* PB14 x3 (1), PB15 x1.9 (2), both x8 (3): AetherVNA's table */
  if (f < SPLIT_HZ) return 0;
  if (f < 2800000000u) return 2;
  if (f < 5300000000ull) return 1;
  return 3;
}
/* Captures a point: one below 187.5 MHz, two above (the MAX2871's near-integer states,
   which only a retune draws again) */
static int avg_for(uint64_t f) { return f < 187500000u ? 1 : 2; }

static void tune(uint64_t f) {
  int b = f >= SPLIT_HZ;
  if (b != band) {
    if (b) { ms_outputs_off(); mx_init(); pin_set(P_BAND, 1); }
    else   { mx_off(); ms_outputs_on(); pin_set(P_BAND, 0); }
    band = b;
    delay_us(SETTLE_BAND_US);
  }
  int g = gain_for(f);
  pin_set(P_GAIN_A, g & 1); pin_set(P_GAIN_B, g >> 1 & 1);
  if (b) mx_tune(f); else ms_tune(f);
  delay_us(b ? SETTLE_HIGH_US : SETTLE_LOW_US);
}

void rf_set_freq(uint64_t hz) {
  if (hz < FREQ_MIN) hz = FREQ_MIN;
  if (hz > FREQ_MAX) hz = FREQ_MAX;
  cur_hz = hz;
  wdt_feed();
  tune(hz);
}
void rf_off(void) { ms_outputs_off(); mx_off(); band = -1; }

//------------------------------------------------------------------------------
// Capture: reference (PA6 high, PA7 low), port 1 (PA6 low, PA7 low), and with nseg 3 port 2
// (PA6 low, PA7 high: the stimulus still leaves by port 1). The pins switch between
// conversions at fixed sample indices, as two stores of masks worked out beforehand, and the
// windowed DFT runs inside the loop in the time each conversion takes. Returns the
// conversions lost (0 normally), or -1.
//------------------------------------------------------------------------------
#define CTRL2_CONT  (1u << 1)
#define CTRL2_START (1u << 22)
static int capture(int nseg, cf_t out[3], int *clip) {
  static const uint8_t st[3][2] = {{1, 0}, {0, 0}, {0, 1}};   /* PA6, PA7 per segment */
  const int seg = SEG_N + SETTLE_N, total = nseg * seg;
  const uint32_t pa6 = 1u << (P_STIM_PORT & 15), pa7 = 1u << (P_RX_SEL & 15);
  uint32_t set_m[3], clr_m[3];
  for (int q = 0; q < 3; q++) {
    set_m[q] = (st[q][0] ? pa6 : 0) | (st[q][1] ? pa7 : 0);
    clr_m[q] = (st[q][0] ? 0 : pa6) | (st[q][1] ? 0 : pa7);
  }
  volatile uint32_t *gset = &GPIO_SCR(0), *gclr = &GPIO_CLR(0);
  float sre[3], sim[3];
  *gset = set_m[0]; *gclr = clr_m[0];               /* the reference first */
  ADC1_OSQ3 = 0;
  ADC1_CTRL2 |= CTRL2_CONT; ADC1_CTRL2 |= CTRL2_START;
  int c = 0, k = 0, j = 0;
  uint32_t ph = 0, phs = 1500, t0 = 0;              /* IF phase index of the sample, and minus 90 degrees */
  float re = 0, im = 0;
  for (int i = 0; i < total; i++, j++) {
    if (j == seg) {                                 /* no arithmetic here: scaled after the loop */
      sre[k] = re; sim[k] = im; re = im = 0; j = 0; k++;
      *gset = set_m[k]; *gclr = clr_m[k];
    }
    while (!(ADC1_STS & 2)) {}
    uint16_t v = ADC1_ODT & 0xFFF;
    if (!i) t0 = DWT_CYCCNT;
    if (j >= SETTLE_N) {
      int n = j - SETTLE_N;
      if (v == 0 || v == 0xFFF) c = 1;
      float x = ((int)v - 2048) * (0.5f - 0.5f * cos_t[n]);
      re += x * cos_t[ph];
      im -= x * cos_t[phs];                         /* sin(t) = cos(t - pi / 2) */
    }
    ph += IF_STEP; if (ph >= SEG_N) ph -= SEG_N;
    phs += IF_STEP; if (phs >= SEG_N) phs -= SEG_N;
  }
  uint32_t cycles = DWT_CYCCNT - t0;
  sre[k] = re; sim[k] = im;
  for (int q = 0; q < nseg; q++) { out[q].re = sre[q] * (2.0f / 1000.0f); out[q].im = sim[q] * (2.0f / 1000.0f); }
  ADC1_CTRL2 &= ~CTRL2_CONT;
  while (ADC1_CTRL2 & CTRL2_START) {}
  (void)ADC1_ODT;
  *gset = pa6; *gclr = pa7;                         /* back to the reference path between captures */
  *clip = c;
  /* A conversion overwritten before it was read moves every later sample one ADC period */
  uint32_t want = (uint32_t)(total - 1) * ADC_PERIOD;
  return cycles < want ? 0 : (int)((cycles - want) / ADC_PERIOD);
}

int rf_measure(cf_t *s11, cf_t *s21, int mult) {
  int n = avg_for(cur_hz) * (mult < 1 ? 1 : mult), ok = 1, nseg = s21 ? 3 : 2;
  float sr = 0, si = 0, tr = 0, ti = 0;
  for (int k = 0; k < n; k++) {
    cf_t z[3]; int clip;
    if (k) tune(cur_hz);                            /* a fresh synthesizer state for each capture */
    int miss = capture(nseg, z, &clip);
    for (int t = 0; miss && t < 3; t++) miss = capture(nseg, z, &clip);
    float r2 = z[0].re * z[0].re + z[0].im * z[0].im;
    if (r2 < 400.0f) { ok = 0; r2 = r2 > 0 ? r2 : 1; }   /* reference below 20 counts */
    sr += (z[1].re * z[0].re + z[1].im * z[0].im) / r2;
    si += (z[1].im * z[0].re - z[1].re * z[0].im) / r2;
    if (s21) {
      tr += (z[2].re * z[0].re + z[2].im * z[0].im) / r2;
      ti += (z[2].im * z[0].re - z[2].re * z[0].im) / r2;
    }
    wdt_feed();
  }
  s11->re = sr / n; s11->im = si / n;
  if (s21) { s21->re = tr / n; s21->im = ti / n; }
  return ok;
}
int rf_measure_s11(cf_t *g, int mult) { return rf_measure(g, 0, mult); }

int rf_init(void) {
  int flags = 0;
  table_init();
  if (clock_use_tcxo()) flags |= RF_TCXO_RUNNING;
  adc_init();
  i2c_start();                                      /* does the MS5351M answer? */
  if (i2c_byte(0x60 << 1) && i2c_byte(0)) flags |= RF_SOURCE_FOUND;
  i2c_stop();
  rf_off();
  return flags;
}
