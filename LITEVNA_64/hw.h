/*
 * DipStick for the LiteVNA 64: board support (clock, pins, screen, touch, jog, battery, flash).
 *
 * The board facts and much of the code come from AetherVNA, the open firmware for the
 * LiteVNA 64 by the AetherSDR project (github.com/aethersdr/AetherVNA), which found them
 * with its own probe firmware. GPL v3 or later, like DipStick and AetherVNA.
 *
 *   MCU      Artery AT32F403ACGT7 (Cortex-M4F, 1 MB flash in two banks, 96 KB RAM), run at
 *            48 MHz from the 24 MHz TCXO, so the receiver's sampling is locked to the synthesizers
 *   Screen   480 x 320 SPI panel (ST7796S / ILI9488 type, write only): SPI1 on PB3 / PB5,
 *            CS PA15, D/C PB6; backlight PA5 (high = on)
 *   Touch    HR2046 (TSC2046 type) on the same SPI1, CS PB7, pen down PB8 (low); MISO PB4
 *   Jog      left pulls PB1 to 0 V (read with the ADC), right pulls PB13 low. The push is not
 *            wired to any pin the firmware can read: holding it at a reset may start the
 *            chip's own ROM bootloader, so nothing here ever resets while the jog is held
 *   Battery  the touch controller's VBAT input
 *   Flash    Zeenko's bootloader 0x08000000-0x08003FFF (never written), this image from
 *            0x08004000; DipStick's settings and calibrations in the second bank (0x08080000)
 */
#pragma once
#include <stdint.h>
#include "dt_gfx.h"                         /* the fonts, and dt_glyph_next() for UTF-8 text */

#ifndef REG                                /* usb_test.c points it at memory of its own */
#define REG(a)   (*(volatile uint32_t *)(a))
#endif
#define REG16(a) (*(volatile uint16_t *)(a))

/* Pins: port * 16 + pin (AetherVNA's map, NOTES.md there) */
enum {
  P_ADC_IF = 0x00,    /* PA0: receiver IF, ADC channel 0 */
  P_LE_STIM = 0x01,   /* PA1: MAX2871 #1 (stimulus) LE */
  P_SYN_CLK = 0x02,   /* PA2: MAX2871 clock (shared) */
  P_SYN_DATA = 0x03,  /* PA3: MAX2871 data (shared) */
  P_LE_LO = 0x04,     /* PA4: MAX2871 #2 (LO) LE */
  P_BACKLIGHT = 0x05, /* PA5: backlight, high = on */
  P_STIM_PORT = 0x06, /* PA6: low = stimulus to port 1, high = to the reference path */
  P_RX_SEL = 0x07,    /* PA7: low = port 1 (or the reference with PA6 high), high = port 2 */
  P_BAND = 0x08,      /* PA8: low = MS5351M stimulus, high = MAX2871 stimulus */
  P_LCD_CS = 0x0F,    /* PA15 */
  P_JOG_LADDER = 0x11,/* PB1: jog left (ADC channel 9) */
  P_LCD_SCK = 0x13, P_TOUCH_MISO = 0x14, P_LCD_MOSI = 0x15,   /* PB3 / PB4 / PB5: SPI1, remapped */
  P_LCD_DC = 0x16,    /* PB6 */
  P_TOUCH_CS = 0x17,  /* PB7 */
  P_TOUCH_IRQ = 0x18, /* PB8: low while the panel is touched */
  P_I2C_SCL = 0x1A, P_I2C_SDA = 0x1B,   /* PB10 / PB11: MS5351M at 0x60 */
  P_JOG_RIGHT = 0x1D, /* PB13: jog right, low when pressed */
  P_GAIN_A = 0x1E, P_GAIN_B = 0x1F,     /* PB14 / PB15: IF gain */
};
void pin_cfg(uint8_t pp, uint32_t cfg);
void pin_set(uint8_t pp, int level);
int  pin_read(uint8_t pp);

/* ADC1: the receiver (channel 0) and, between captures, other channels one at a time */
#define ADC1_STS   REG(0x40012400)
#define ADC1_CTRL2 REG(0x40012408)
#define ADC1_SPT1  REG(0x4001240C)
#define ADC1_SPT2  REG(0x40012410)
#define ADC1_OSQ1  REG(0x4001242C)
#define ADC1_OSQ3  REG(0x40012434)
#define ADC1_ODT   REG(0x4001244C)
#define GPIO_SCR(p) REG(0x40010800 + 0x400 * (p) + 0x10)
#define GPIO_CLR(p) REG(0x40010800 + 0x400 * (p) + 0x14)
#define DWT_CYCCNT REG(0xE0001004)
void adc_init(void);
uint16_t adc_single(int ch);

/* Clock: 48 MHz, first from the internal oscillator, then from the TCXO */
#define CORE_HZ 48000000u
int  clock_use_tcxo(void);       /* 1 when the core runs from the TCXO */
int  clock_on_tcxo(void);
void hw_init(void);              /* clocks, pins, SPI */
void wdt_feed(void);
void delay_cycles(uint32_t n);
void delay_us(uint32_t us);
void delay_ms(uint32_t ms);      /* feeds the watchdog */
uint32_t now_ms(void);           /* call at least every 80 seconds */
void enter_bootloader(void);     /* Zeenko's update mode; waits for the jog to be let go first */
void chip_reset(void);           /* restart DipStick */
int  boot_guard_tripped(void);   /* 1: the last reset was the watchdog's */

/* Screen. Rotation: 0 landscape (480 x 320, touch calibration), 1 and 3 portrait (320 x 480). */
#define LCD_W_LAND 480
#define LCD_H_LAND 320
#define RGB(r, g, b) (uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))
#define C_BG     RGB(0, 0, 0)
#define C_TEXT   RGB(255, 255, 255)
#define C_MUTED  RGB(170, 170, 170)
#define C_ACCENT RGB(255, 200, 0)
#define C_GOOD   RGB(40, 220, 90)
#define C_BAD    RGB(255, 70, 70)
void lcd_init(void);
void lcd_rotate(int r);
int  lcd_w(void);
int  lcd_h(void);
void backlight(int on);
void fill(int x, int y, int w, int h, uint16_t c);
int  text_width(const dt_font_t *f, const char *s);
/* align: 0 left, 1 centre, 2 right (x is the right edge). Uses spi_buffer as scratch. */
void text(int x, int y, const dt_font_t *f, uint16_t fg, uint16_t bg, int align, const char *s);
/* w x h pixels at (x, y); each pixel has its two bytes swapped, as DipStick's drawing makes them */
void lcd_blit_swapped(int x, int y, int w, int h, const uint16_t *px);

/* The drawing buffer: DipStick renders the screen through it in bands of 24 rows */
#define SPI_BUFFER_SIZE (320 * 24)
extern uint16_t spi_buffer[SPI_BUFFER_SIZE];

/* Jog: 1 left, 2 right (held now) */
#define JOG_L 1
#define JOG_R 2
int jog_raw(void);

/* Touch: 1 while pressed, with the raw 12-bit readings */
int touch_raw(int *x, int *y);
int bat_mv(void);                /* battery voltage in mV */

/* USB (usb.c): a serial port speaking the NanoVNA shell. Polled: usb_poll() from the main
   code's loops (delay_ms does it), at least every few milliseconds while a host talks. */
void usb_start(void);            /* once the core runs from the TCXO */
void usb_stop(void);             /* before a reset: the host sees a disconnect */
void usb_poll(void);
int  usb_connected(void);        /* configured by a host */
const char *usb_line(void);      /* a command line received, or NULL */
void usb_line_done(void);        /* after running it: the prompt, and the next line */
void usb_putc(char c);
void usb_puts(const char *s);
void usb_flush(void);

/* DipStick's settings and calibrations: the second flash bank, 2 KB sectors.
   Both return 1 when the flash reads back right. */
#define FLASH2_BASE   0x08080000u
#define FLASH2_SIZE   0x10000u          /* the 64 KB dipstick.c uses, of the 512 KB bank */
#define FLASH2_SECTOR 0x800u
int flash2_erase(uint32_t addr, uint32_t len);
int flash2_write(uint32_t addr, const void *data, uint32_t len);
