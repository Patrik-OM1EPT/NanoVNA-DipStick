/*
 * DipStick for the LiteVNA 64: board support.
 *
 * Start-up, clocks, watchdog and boot guard, pins, ADC, SPI, screen and touch controller
 * follow AetherVNA (github.com/aethersdr/AetherVNA, fw/main.c, gpio.c, lcd.c and vna.c),
 * Copyright (C) 2026 the AetherSDR project, GPL v3 or later; they were written there from
 * Artery's AT32F403A reference manual, the chips' datasheets and the board map its probe
 * firmware measured. The anti-aliased text and the second-bank flash routines are the
 * NanoVNA-F V2 port's (NANOVNA_F_V2/hw.c), on the same processor family.
 *
 * GPL v3 or later, like DipStick.
 */
#include <string.h>
#include "hw.h"

/* Cortex-M4 */
#define SCB_VTOR    REG(0xE000ED08)
#define SCB_AIRCR   REG(0xE000ED0C)
#define SCB_CPACR   REG(0xE000ED88)
#define SYST_CSR    REG(0xE000E010)
#define NVIC_ICER(n) REG(0xE000E180 + 4 * (n))
#define NVIC_ICPR(n) REG(0xE000E280 + 4 * (n))
#define DEMCR       REG(0xE000EDFC)
#define DWT_CTRL    REG(0xE0001000)
/* AT32F403A */
#define CRM_CTRL    REG(0x40021000)
#define CRM_CFG     REG(0x40021004)
#define CRM_CLKINT  REG(0x40021008)
#define CRM_APB2RST REG(0x4002100C)
#define CRM_APB1RST REG(0x40021010)
#define CRM_APB2EN  REG(0x40021018)
#define CRM_CTRLSTS REG(0x40021024)
#define CRM_AHBRST  REG(0x40021028)
#define CRM_MISC1   REG(0x40021030)
#define CRM_MISC3   REG(0x40021054)
#define WDT_CMD     REG(0x40003000)
#define WDT_DIV     REG(0x40003004)
#define WDT_RLD     REG(0x40003008)
#define IOMUX_REMAP REG(0x40010004)
#define GPIO_CFG(p, n) REG(0x40010800 + 0x400 * (p) + ((n) < 8 ? 0x00 : 0x04))
#define GPIO_IDT(p) REG(0x40010800 + 0x400 * (p) + 0x08)
#define SPI_CTRL1   REG(0x40013000)
#define SPI_CTRL2   REG(0x40013004)
#define SPI_STS     REG(0x40013008)
#define SPI_DT      REG(0x4001300C)

#define P_SD_CS 0x19                     /* PB9: the microSD slot's select, held high (not used) */

//------------------------------------------------------------------------------
// Start-up. A fault does not feed the watchdog, so it resets the chip; two watchdog
// resets in a row hand over to Zeenko's bootloader, so a broken image can always be
// replaced over USB without opening the case.
//------------------------------------------------------------------------------
extern uint32_t _sidata, _sdata, _edata, _sbss, _ebss, _estack;
int main(void);
void reset_handler(void);
static void fault_handler(void) { for (;;) {} }

__attribute__((section(".vectors"), used))
static void (*const vectors[16 + 68])(void) = {
  (void (*)(void))&_estack, reset_handler,
  [2 ... 16 + 67] = fault_handler,
};

__attribute__((section(".noinit"))) static volatile uint32_t guard_magic, guard_count;
#define GUARD_MAGIC    0x4C564454u       /* "TDVL" */
#define BOOTLOAD_MAGIC 0xDEADBABEu       /* Zeenko's bootloader stays in update mode when it finds this */
static uint8_t guard_tripped;

static void start(void);
__attribute__((naked, noreturn)) void reset_handler(void) {
  __asm volatile ("cpsid i\n movw r0, #:lower16:_estack\n movt r0, #:upper16:_estack\n msr msp, r0\n b start\n");
}

static void watchdog_start(void) {
  WDT_CMD = 0x5555;                      /* unlock the divider and reload */
  WDT_DIV = 4;                           /* LICK (about 40 kHz) / 64 */
  WDT_RLD = 1250;                        /* about 2 s */
  WDT_CMD = 0xAAAA;
  WDT_CMD = 0xCCCC;
}
void wdt_feed(void) { WDT_CMD = 0xAAAA; }

static void reset_into_bootloader(void) {
  usb_stop();                            /* the host sees DipStick go, then finds the bootloader */
  REG(0x20000000 + 48 * 1024 - 4) = BOOTLOAD_MAGIC;
  REG(0x20000000 + 96 * 1024 - 4) = BOOTLOAD_MAGIC;
  SCB_AIRCR = 0x05FA0004;
  for (;;) {}
}

static void boot_guard(void) {
  uint32_t sts = CRM_CTRLSTS;
  int wdt_reset = (sts >> 29) & 1;
  CRM_CTRLSTS = sts | (1u << 24);        /* clear the reset flags */
  if (guard_magic != GUARD_MAGIC) { guard_magic = GUARD_MAGIC; guard_count = 0; }
  guard_count = wdt_reset ? guard_count + 1 : 0;
  guard_tripped = wdt_reset;
  if (guard_count >= 2) { guard_count = 0; reset_into_bootloader(); }
}
int boot_guard_tripped(void) { return guard_tripped; }

__attribute__((noreturn, used)) static void start(void) {
  SCB_VTOR = 0x08004000;
  watchdog_start();
  for (uint32_t *s = &_sidata, *d = &_sdata; d < &_edata;) *d++ = *s++;
  for (uint32_t *d = &_sbss; d < &_ebss;) *d++ = 0;
  SCB_CPACR |= 0xFu << 20;               /* FPU on */
  __asm volatile ("dsb\n isb");
  boot_guard();
  main();
  for (;;) {}
}

//------------------------------------------------------------------------------
// Clocks: 48 MHz from the internal oscillator, then from the 24 MHz TCXO through the
// PLL (x2), so the ADC's sampling is coherent with the synthesizers
//------------------------------------------------------------------------------
void delay_cycles(uint32_t n) { uint32_t t0 = DWT_CYCCNT; while (DWT_CYCCNT - t0 < n) {} }
void delay_us(uint32_t us) {
  while (us > 10000) { delay_cycles(CORE_HZ / 100); us -= 10000; wdt_feed(); }
  delay_cycles(us * (CORE_HZ / 1000000u));
}
static uint32_t ms_last_cyc, ms_count;
uint32_t now_ms(void) {
  uint32_t k = (DWT_CYCCNT - ms_last_cyc) / (CORE_HZ / 1000u);
  ms_last_cyc += k * (CORE_HZ / 1000u);
  ms_count += k;
  return ms_count;
}
void delay_ms(uint32_t ms) {
  uint32_t t0 = now_ms();
  while (now_ms() - t0 < ms) { wdt_feed(); usb_poll(); }
}

static void clocks_init(void) {
  SYST_CSR = 0;
  for (int i = 0; i < 8; i++) { NVIC_ICER(i) = 0xFFFFFFFF; NVIC_ICPR(i) = 0xFFFFFFFF; }
  CRM_CTRL |= 1;
  while (!(CRM_CTRL & 2)) {}
  CRM_CFG &= ~3u;
  while (CRM_CFG & 0xC) {}
  CRM_CFG = 0;
  CRM_CTRL &= ~(1u << 24);
  CRM_CLKINT = 0x00BF0000;
  CRM_APB2RST = 0xFFFFFFFF; CRM_APB2RST = 0;
  CRM_APB1RST = 0xFFFFFFFF & ~(1u << 11); CRM_APB1RST = 0;   /* not the watchdog's bus bit */
  CRM_AHBRST  = 0xFFFFFFFF; CRM_AHBRST  = 0;
  CRM_MISC1 |= 1u << 25;                 /* internal oscillator at 48 MHz */
  CRM_MISC3 |= (1u << 9) | (1u << 8);
  DEMCR |= 1u << 24; DWT_CYCCNT = 0; DWT_CTRL |= 1;
}

int clock_on_tcxo(void) { return ((CRM_CFG >> 2) & 3) == 2; }
int clock_use_tcxo(void) {
  if (clock_on_tcxo()) return 1;
  CRM_CTRL |= 1u << 16;
  for (uint32_t t = 0; !(CRM_CTRL & (1u << 17)); t++) { if (t > 2000000) { CRM_CTRL &= ~(1u << 16); return 0; } wdt_feed(); }
  CRM_CTRL &= ~(1u << 24);
  while (CRM_CTRL & (1u << 25)) {}
  uint32_t cfg = CRM_CFG & ~((3u << 29) | (0xFu << 18) | (1u << 17) | (1u << 16) | (1u << 31));
  CRM_CFG = cfg | (1u << 16);            /* PLL from the TCXO, x2 */
  CRM_CTRL |= 1u << 24;
  for (uint32_t t = 0; !(CRM_CTRL & (1u << 25)); t++) { if (t > 2000000) { CRM_CTRL &= ~(1u << 24); return 0; } wdt_feed(); }
  CRM_CFG = (CRM_CFG & ~3u) | 2u;
  while (((CRM_CFG >> 2) & 3) != 2) {}
  return 1;
}

//------------------------------------------------------------------------------
// Pins
//------------------------------------------------------------------------------
void pin_cfg(uint8_t pp, uint32_t cfg) {
  int p = pp >> 4, n = pp & 15, sh = 4 * (n & 7);
  GPIO_CFG(p, n) = (GPIO_CFG(p, n) & ~(0xFu << sh)) | (cfg << sh);
}
void pin_set(uint8_t pp, int level) {
  if (level) GPIO_SCR(pp >> 4) = 1u << (pp & 15); else GPIO_CLR(pp >> 4) = 1u << (pp & 15);
}
int pin_read(uint8_t pp) { return (GPIO_IDT(pp >> 4) >> (pp & 15)) & 1; }
static void pin_out(uint8_t pp, int level) { pin_set(pp, level); pin_cfg(pp, 0x2); }
static void pin_od(uint8_t pp) { pin_set(pp, 1); pin_cfg(pp, 0x6); }
static void pin_pullup(uint8_t pp) { pin_set(pp, 1); pin_cfg(pp, 0x8); }

static void gpio_init(void) {
  CRM_APB2EN |= 1u | (0xFu << 2) | (1u << 9) | (1u << 12);    /* IOMUX, GPIOA-D, ADC1, SPI1 */
  IOMUX_REMAP = (IOMUX_REMAP & ~(7u << 24)) | (2u << 24) | 1u; /* JTAG off (SWD kept), SPI1 on PB3 / PB4 / PB5 */
  pin_out(P_LE_STIM, 0); pin_out(P_LE_LO, 0);
  pin_out(P_SYN_CLK, 0); pin_out(P_SYN_DATA, 0);
  pin_out(P_STIM_PORT, 1);               /* stimulus to the reference path until a measurement */
  pin_out(P_RX_SEL, 0);
  pin_out(P_BAND, 0);
  pin_out(P_GAIN_A, 0); pin_out(P_GAIN_B, 0);
  pin_out(P_BACKLIGHT, 0);
  pin_out(P_LCD_CS, 1); pin_out(P_LCD_DC, 1); pin_out(P_TOUCH_CS, 1); pin_out(P_SD_CS, 1);
  pin_pullup(P_TOUCH_IRQ);
  pin_pullup(P_JOG_RIGHT);
  pin_pullup(P_JOG_LADDER);              /* floats at rest; left pulls it to 0 V. Read with the ADC */
  pin_od(P_I2C_SCL); pin_od(P_I2C_SDA);
  pin_cfg(P_ADC_IF, 0);                  /* analog */
}

//------------------------------------------------------------------------------
// ADC1: 28.5-cycle samples at 24 MHz, so a conversion takes 41 ADC clocks (82 core clocks)
//------------------------------------------------------------------------------
static uint8_t adc_up;
void adc_init(void) {
  ADC1_SPT1 = 3u * 0x00249249u; ADC1_SPT2 = 3u * 0x09249249u;
  ADC1_CTRL2 = (7u << 17) | (1u << 20) | 1u;
  delay_us(100);
  ADC1_CTRL2 |= 1u << 3; for (uint32_t t = 0; (ADC1_CTRL2 & 8) && t < 1000000; t++) {}
  ADC1_CTRL2 |= 1u << 2; for (uint32_t t = 0; (ADC1_CTRL2 & 4) && t < 1000000; t++) {}
  ADC1_OSQ1 = 0; ADC1_OSQ3 = 0;
  adc_up = 1;
}
uint16_t adc_single(int ch) {
  if (!adc_up) adc_init();
  ADC1_CTRL2 &= ~(1u << 1);
  ADC1_OSQ3 = (uint32_t)ch;
  (void)ADC1_ODT;
  ADC1_CTRL2 |= 1u << 22;
  for (uint32_t t = 0; !(ADC1_STS & 2) && t < 100000; t++) {}
  uint16_t v = ADC1_ODT & 0xFFF;
  ADC1_OSQ3 = 0;
  return v;
}

/* Jog: left reads below about 0.8 V on the ladder; right is a plain low */
int jog_raw(void) {
  return (adc_single(9) < 1000 ? JOG_L : 0) | (!pin_read(P_JOG_RIGHT) ? JOG_R : 0);
}

void chip_reset(void) {
  usb_stop();                            /* the host sees DipStick go, then come back */
  SCB_AIRCR = 0x05FA0004;
  for (;;) {}
}

void enter_bootloader(void) {
  /* A reset with the jog held can start the chip's ROM bootloader instead, which could erase
     Zeenko's: wait until it has been let go for a while (the push cannot be seen, sadly) */
  for (uint32_t t0 = now_ms(); now_ms() - t0 < 300;) { wdt_feed(); if (jog_raw()) t0 = now_ms(); }
  pin_set(P_BACKLIGHT, 0);
  reset_into_bootloader();
}

//------------------------------------------------------------------------------
// SPI1: the screen at 12 MHz, the touch controller at 375 kHz
//------------------------------------------------------------------------------
static void spi_init(void) {
  pin_cfg(P_LCD_SCK, 0xB); pin_cfg(P_LCD_MOSI, 0xB);
  pin_pullup(P_TOUCH_MISO);
  SPI_CTRL1 = 0;
  SPI_CTRL2 = 0;
  SPI_CTRL1 = (1u << 9) | (1u << 8) | (1u << 2) | (1u << 3);   /* software select, master, /4 */
  SPI_CTRL1 |= 1u << 6;
}
static inline void spi_tx(uint8_t b) { while (!(SPI_STS & 2)) {} SPI_DT = b; }
static void spi_idle(void) { while (!(SPI_STS & 2)) {} while (SPI_STS & 0x80) {} }
static void spi_speed(int slow) {
  spi_idle();
  SPI_CTRL1 &= ~(1u << 6);
  SPI_CTRL1 = (SPI_CTRL1 & ~(7u << 3)) | ((slow ? 6u : 1u) << 3);
  SPI_CTRL1 |= 1u << 6;
}
static uint8_t spi_xfer(uint8_t b) {
  while (SPI_STS & 1) (void)SPI_DT;
  while (!(SPI_STS & 2)) {}
  SPI_DT = b;
  while (!(SPI_STS & 1)) {}
  return (uint8_t)SPI_DT;
}

void hw_init(void) {
  clocks_init();
  gpio_init();
  spi_init();
}

//------------------------------------------------------------------------------
// Screen (MIPI DCS). MADCTL: 0x28 landscape as AetherVNA draws it (row/column exchange,
// BGR so red is red); the two portrait ways up are that picture turned a quarter turn
// each way, matching how dt_ui.c turns touch positions (dt_touch_to_portrait).
//------------------------------------------------------------------------------
uint16_t spi_buffer[SPI_BUFFER_SIZE];
static int lcd_rot_w = LCD_W_LAND, lcd_rot_h = LCD_H_LAND;
int lcd_w(void) { return lcd_rot_w; }
int lcd_h(void) { return lcd_rot_h; }

static void lcd_cmd(uint8_t c, const uint8_t *d, int n) {
  spi_idle();
  pin_set(P_LCD_CS, 0); pin_set(P_LCD_DC, 0);
  spi_tx(c); spi_idle();
  pin_set(P_LCD_DC, 1);
  for (int i = 0; i < n; i++) spi_tx(d[i]);
  spi_idle();
  pin_set(P_LCD_CS, 1);
}
void lcd_rotate(int r) {
  uint8_t m = r == 3 ? 0x48 : r == 1 ? 0x88 : 0x28;
  lcd_cmd(0x36, &m, 1);
  lcd_rot_w = r ? LCD_H_LAND : LCD_W_LAND;
  lcd_rot_h = r ? LCD_W_LAND : LCD_H_LAND;
}
void lcd_init(void) {
  spi_speed(0);
  pin_set(P_TOUCH_CS, 1); pin_set(P_LCD_CS, 1);
  lcd_cmd(0x01, 0, 0); delay_ms(150);    /* software reset */
  lcd_cmd(0x11, 0, 0); delay_ms(150);    /* sleep out */
  uint8_t v = 0x55; lcd_cmd(0x3A, &v, 1);   /* 16 bits a pixel */
  lcd_rotate(0);
  lcd_cmd(0x20, 0, 0);                   /* inversion off */
  lcd_cmd(0x29, 0, 0);                   /* display on */
}
void backlight(int on) { pin_set(P_BACKLIGHT, on); }

/* Opens a window and leaves the panel taking pixels: send them, then lcd_end() */
static void lcd_window(int x, int y, int w, int h) {
  int x1 = x + w - 1, y1 = y + h - 1;
  uint8_t ca[4] = {(uint8_t)(x >> 8), (uint8_t)x, (uint8_t)(x1 >> 8), (uint8_t)x1};
  uint8_t ra[4] = {(uint8_t)(y >> 8), (uint8_t)y, (uint8_t)(y1 >> 8), (uint8_t)y1};
  lcd_cmd(0x2A, ca, 4); lcd_cmd(0x2B, ra, 4);
  spi_idle();
  pin_set(P_LCD_CS, 0); pin_set(P_LCD_DC, 0);
  spi_tx(0x2C); spi_idle();
  pin_set(P_LCD_DC, 1);
}
static void lcd_end(void) { spi_idle(); pin_set(P_LCD_CS, 1); wdt_feed(); }

void fill(int x, int y, int w, int h, uint16_t c) {
  if (x < 0) { w += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  if (x + w > lcd_rot_w) w = lcd_rot_w - x;
  if (y + h > lcd_rot_h) h = lcd_rot_h - y;
  if (w <= 0 || h <= 0) return;
  lcd_window(x, y, w, h);
  for (int32_t n = (int32_t)w * h; n > 0; n--) { spi_tx((uint8_t)(c >> 8)); spi_tx((uint8_t)c); }
  lcd_end();
}
void lcd_blit_swapped(int x, int y, int w, int h, const uint16_t *px) {
  if (w <= 0 || h <= 0) return;
  const uint8_t *b = (const uint8_t *)px;   /* swapped pixels are already in the panel's byte order */
  lcd_window(x, y, w, h);
  for (int32_t n = (int32_t)w * h * 2; n > 0; n--) spi_tx(*b++);
  lcd_end();
}

static uint16_t blend(uint16_t fg, uint16_t bg, int a) {   /* a = 0..15 */
  int r = (((fg >> 11) & 31) * a + ((bg >> 11) & 31) * (15 - a)) / 15;
  int g = (((fg >> 5) & 63) * a + ((bg >> 5) & 63) * (15 - a)) / 15;
  int b = ((fg & 31) * a + (bg & 31) * (15 - a)) / 15;
  return (uint16_t)(r << 11 | g << 5 | b);
}
/* dt_glyph_next (dt_gfx.c) reads UTF-8, so the Slovak letters come from their companion fonts */
int text_width(const dt_font_t *f, const char *s) {
  int w = 0;
  while (*s) { const dt_font_t *gf = f; const dt_glyph_t *g = dt_glyph_next(&gf, &s); if (g) w += g->adv; }
  return w;
}
/* Glyph coverage is gathered in spi_buffer first (free outside DipStick's drawing),
   so glyphs can overlap without erasing each other */
#define TBUF_PX ((int)sizeof spi_buffer)
void text(int x, int y, const dt_font_t *f, uint16_t fg, uint16_t bg, int align, const char *s) {
  uint8_t *tbuf = (uint8_t *)spi_buffer;
  if (align == 1) x -= text_width(f, s) / 2;
  if (align == 2) x -= text_width(f, s);
  uint16_t ramp[16];
  for (int a = 0; a < 16; a++) ramp[a] = blend(fg, bg, a);
  int top = 1 << 30, bot = -(1 << 30), lft = 1 << 30, rgt = -(1 << 30), cx = x;
  for (const char *c = s; *c;) {
    const dt_font_t *gf = f;
    const dt_glyph_t *g = dt_glyph_next(&gf, &c);
    if (!g) continue;
    if (g->w && g->h) {
      if (cx + g->xo < lft) lft = cx + g->xo;
      if (cx + g->xo + g->w > rgt) rgt = cx + g->xo + g->w;
      if (y + g->yo < top) top = y + g->yo;
      if (y + g->yo + g->h > bot) bot = y + g->yo + g->h;
    }
    cx += g->adv;
  }
  if (lft < 0) lft = 0;
  if (top < 0) top = 0;
  if (rgt > lcd_rot_w) rgt = lcd_rot_w;
  if (bot > lcd_rot_h) bot = lcd_rot_h;
  int bw = rgt - lft, bh = bot - top;
  if (bw <= 0 || bh <= 0 || bw * bh > TBUF_PX) return;
  memset(tbuf, 0, (size_t)(bw * bh));
  while (*s) {
    const dt_font_t *gf = f;
    const dt_glyph_t *g = dt_glyph_next(&gf, &s);
    if (!g) continue;
    int w = g->w, h = g->h, gx = x + g->xo - lft, gy = y + g->yo - top;
    x += g->adv;
    const uint8_t *d = gf->bits + g->off;
    for (int pos = 0, n = w * h; pos < n;) {
      int a, run;
      if (!gf->rle) { a = (pos & 1) ? (d[pos >> 1] & 15) : (d[pos >> 1] >> 4); run = 1; }
      else { uint8_t v = *d++; a = v >> 4; run = (v & 15) + 1; }
      for (int k = 0; k < run && pos < n; k++, pos++) {
        int px = gx + pos % w, py = gy + pos / w;
        if (px >= 0 && px < bw && py >= 0 && py < bh) {
          uint8_t *t = &tbuf[py * bw + px];
          if (a > *t) *t = (uint8_t)a;
        }
      }
    }
  }
  lcd_window(lft, top, bw, bh);
  for (int i = 0; i < bw * bh; i++) { uint16_t c = ramp[tbuf[i]]; spi_tx((uint8_t)(c >> 8)); spi_tx((uint8_t)c); }
  lcd_end();
}

//------------------------------------------------------------------------------
// Touch controller (HR2046): X, Y, pressure and the battery input
//------------------------------------------------------------------------------
static uint16_t tsc_read(uint8_t cmd) {
  spi_speed(1);
  pin_set(P_LCD_CS, 1); pin_set(P_TOUCH_CS, 0);
  spi_xfer(cmd);
  uint8_t a = spi_xfer(0), b = spi_xfer(0);
  pin_set(P_TOUCH_CS, 1);
  spi_speed(0);
  return (uint16_t)(((a << 8 | b) >> 3) & 0xFFF);
}
int touch_raw(int *x, int *y) {
  if (pin_read(P_TOUCH_IRQ)) return 0;              /* pen up: no need to ask the controller */
  if (tsc_read(0xB0) < 40) return 0;                /* Z1: not pressed firmly */
  int sx = 0, sy = 0, lo = 4095, hi = 0;
  for (int k = 0; k < 4; k++) {
    int a = tsc_read(0xD0), b = tsc_read(0x90);
    sx += a; sy += b;
    if (a < lo) lo = a;
    if (a > hi) hi = a;
  }
  if (hi - lo > 80) return 0;                       /* still settling */
  if (pin_read(P_TOUCH_IRQ)) return 0;              /* let go while we were reading */
  *x = sx / 4; *y = sy / 4;
  return 1;
}
/* VBAT goes in through a divide-by-4; 1299 counts read as 4.07 V, as the stock firmware
   showed for the same state (AetherVNA's measurement) */
int bat_mv(void) {
  uint32_t s = 0;
  for (int i = 0; i < 4; i++) s += tsc_read(0xA4);
  return (int)(s / 4 * 4070u / 1299u);
}

//------------------------------------------------------------------------------
// Flash, second bank only (0x08080000 up): Zeenko's bootloader, the firmware image and
// whatever the stock firmware keeps are all in the first bank
//------------------------------------------------------------------------------
#define FL_UNLOCK2 REG(0x40022044)
#define FL_STS2    REG(0x4002204C)
#define FL_CTRL2   REG(0x40022050)
#define FL_ADDR2   REG(0x40022054)
static int fl_wait(void) {
  for (uint32_t n = 0; n < 4000000u; n++) {
    uint32_t st = FL_STS2;
    if (!(st & 1)) {                              /* not busy */
      FL_STS2 = 0x34;                             /* clear done and error flags */
      return !(st & 0x14);                        /* no program or protection error */
    }
    if ((n & 0xFFF) == 0) wdt_feed();
  }
  return 0;
}
static void fl_unlock(void) {
  if (FL_CTRL2 & 0x80) { FL_UNLOCK2 = 0x45670123; FL_UNLOCK2 = 0xCDEF89AB; }
}
static int fl_inside(uint32_t addr, uint32_t len) {
  return addr >= FLASH2_BASE && len <= FLASH2_SIZE && addr + len <= FLASH2_BASE + FLASH2_SIZE;
}
int flash2_erase(uint32_t addr, uint32_t len) {
  if (!fl_inside(addr, len) || (addr & (FLASH2_SECTOR - 1))) return 0;
  int ok = 1;
  fl_unlock();
  for (uint32_t a = addr; a < addr + len && ok; a += FLASH2_SECTOR) {
    FL_CTRL2 = 2;                                 /* sector erase */
    FL_ADDR2 = a;
    FL_CTRL2 = 2 | 0x40;                          /* start */
    ok = fl_wait();
    FL_CTRL2 = 0;
  }
  FL_CTRL2 = 0x80;                                /* lock again */
  for (const uint32_t *p = (const uint32_t *)addr; ok && p < (const uint32_t *)(addr + len); p++) ok = *p == 0xFFFFFFFFu;
  return ok;
}
int flash2_write(uint32_t addr, const void *data, uint32_t len) {
  if (!fl_inside(addr, len) || (addr & 1)) return 0;
  const uint8_t *d = (const uint8_t *)data;
  int ok = 1;
  fl_unlock();
  FL_CTRL2 = 1;                                   /* program */
  for (uint32_t i = 0; i < len && ok; i += 2) {
    uint16_t v = (uint16_t)(d[i] | ((i + 1 < len ? d[i + 1] : 0xFF) << 8));
    *(volatile uint16_t *)(addr + i) = v;
    ok = fl_wait();
  }
  FL_CTRL2 = 0;
  FL_CTRL2 = 0x80;
  for (uint32_t i = 0; ok && i < len; i++) ok = ((const uint8_t *)addr)[i] == d[i];
  return ok;
}
