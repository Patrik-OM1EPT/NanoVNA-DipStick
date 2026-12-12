/*
 * DipStick for the LiteVNA 64: the USB port, as a serial port (CDC-ACM, polled).
 *
 * Adapted from AetherVNA's fw/usb.c (github.com/aethersdr/AetherVNA), Copyright (C) 2026 the
 * AetherSDR project, GPL v3 or later, which has run on the LiteVNA 64; it was written there
 * from the AT32F403A reference manual (USBFS) and the USB 2.0 / CDC 1.2 specifications.
 * Changes here: USB always runs from the TCXO's PLL (DipStick stops without the TCXO, so the
 * internal oscillator and its trimming are not needed), no chip reset from the enumeration
 * watchdog, the NanoVNA shell's line handling (echo, an empty line answered at once), and
 * output that gives up when nobody reads it instead of holding up the screen.
 *
 * It shows up as the USB serial port every NanoVNA firmware uses (VID 0x0483, PID 0x5740), so
 * PC programs (NanoVNA-Saver, NanoVNA-App) know to talk to it as a NanoVNA. Windows 10 and
 * later need no driver for it.
 *
 * GPL v3 or later, like DipStick.
 */
#include <string.h>
#include "hw.h"

#define USB         0x40005C00
#define USB_EPT(n)  REG(USB + 4 * (n))
#ifndef EPT_WRITE                          /* usb_test.c models the register's write rules */
#define EPT_WRITE(n, v) (USB_EPT(n) = (v))
#endif
#define USB_CTRL    REG(USB + 0x40)
#define USB_INTSTS  REG(USB + 0x44)
#define USB_DEVADDR REG(USB + 0x4C)
#define USB_BUFTBL  REG(USB + 0x50)
#define USB_CFG     REG(USB + 0x60)        /* bit 1: D+ pull-up off */
#define PMA_BASE    0x40006000
#define PMA16(off)  REG(PMA_BASE + 2 * (off))      /* 16 bits used of each 32-bit word */
#define CRM_CFG     REG(0x40021004)
#define CRM_APB1EN  REG(0x4002101C)
#define CRM_MISC3   REG(0x40021054)
#define UID(n)      REG(0x1FFFF7E8 + 4 * (n))

enum { EP0_SIZE = 64, DATA_SIZE = 64 };
static const uint16_t BUF_EP0_TX = 0x40, BUF_EP0_RX = 0x80, BUF_EP1_TX = 0xC0,
                      BUF_EP2_RX = 0x100, BUF_EP3_TX = 0x140;

static const uint8_t dev_desc[18] = {
  18, 1, 0x00, 0x02, 0x02, 0x00, 0x00, EP0_SIZE,
  0x83, 0x04, 0x40, 0x57,                            /* VID 0x0483, PID 0x5740: a NanoVNA's serial port */
  0x00, 0x02, 1, 2, 3, 1,
};
static const uint8_t cfg_desc[67] = {
  9, 2, 67, 0, 2, 1, 0, 0x80, 50,
  9, 4, 0, 0, 1, 0x02, 0x02, 0x01, 0,                /* interface 0: CDC control */
  5, 0x24, 0x00, 0x10, 0x01,                         /* header */
  5, 0x24, 0x01, 0x00, 1,                            /* call management */
  4, 0x24, 0x02, 0x02,                               /* ACM: line coding */
  5, 0x24, 0x06, 0, 1,                               /* union */
  7, 5, 0x83, 0x03, 8, 0, 255,                       /* EP3 IN interrupt */
  9, 4, 1, 0, 2, 0x0A, 0, 0, 0,                      /* interface 1: data */
  7, 5, 0x02, 0x02, DATA_SIZE, 0, 0,                 /* EP2 OUT bulk */
  7, 5, 0x81, 0x02, DATA_SIZE, 0, 0,                 /* EP1 IN bulk */
};
static const char *const strings[] = { "DipStick", "DipStick LiteVNA 64" };

static uint8_t line_coding[7] = { 0x00, 0xC2, 0x01, 0x00, 0, 0, 8 };   /* 115200 8N1: only reported */
static const uint8_t *ep0_data; static uint16_t ep0_left; static uint8_t ep0_zlp;
static uint8_t pending_addr, configured, setup_req, started;

static void pma_write(uint16_t off, const uint8_t *src, uint16_t n) {
  for (uint16_t i = 0; i < n; i += 2)
    PMA16(off + i) = src[i] | (i + 1 < n ? src[i + 1] << 8 : 0);
}
static void pma_read(uint16_t off, uint8_t *dst, uint16_t n) {
  for (uint16_t i = 0; i < n; i += 2) {
    uint16_t w = (uint16_t)PMA16(off + i);
    dst[i] = (uint8_t)w; if (i + 1 < n) dst[i + 1] = (uint8_t)(w >> 8);
  }
}
#define BT(ep, k) PMA16(8 * (ep) + 2 * (k))           /* TXADDR, TXLEN, RXADDR, RXLEN */

/* Endpoint register writes: the transfer-complete bits are cleared by writing 0, so they
   are written 1; the toggle bits are written 0 unless they are the ones being changed */
#define EP_CTR_RX 0x8000u
#define EP_CTR_TX 0x0080u
#define EP_SETUP  0x0800u
#define EP_KEEP   0x070Fu                             /* type, kind, address */
#define TX_STALL  0x0010
#define TX_NAK    0x0020
#define TX_VALID  0x0030
#define RX_STALL  0x1000
#define RX_VALID  0x3000
static void ep_set_tx(int ep, uint16_t stat) {
  uint16_t r = (uint16_t)USB_EPT(ep);
  EPT_WRITE(ep, (r & EP_KEEP) | EP_CTR_RX | EP_CTR_TX | ((r ^ stat) & 0x0030));
}
static void ep_set_rx(int ep, uint16_t stat) {
  uint16_t r = (uint16_t)USB_EPT(ep);
  EPT_WRITE(ep, (r & EP_KEEP) | EP_CTR_RX | EP_CTR_TX | ((r ^ stat) & 0x3000));
}
static void ep_clear(int ep, uint16_t bit) {
  uint16_t r = (uint16_t)USB_EPT(ep);
  EPT_WRITE(ep, (r & EP_KEEP) | ((EP_CTR_RX | EP_CTR_TX) & ~bit));
}
static void ep_init(int ep, uint16_t type_addr, uint16_t tx_off, uint16_t rx_off, uint16_t rx_cnt) {
  BT(ep, 0) = tx_off; BT(ep, 1) = 0; BT(ep, 2) = rx_off; BT(ep, 3) = rx_cnt;
  uint16_t r = (uint16_t)USB_EPT(ep);
  EPT_WRITE(ep, type_addr | EP_CTR_RX | EP_CTR_TX | (r & 0x4040));   /* data toggles back to 0 */
}

static void ep0_send_next(void) {
  uint16_t n = ep0_left > EP0_SIZE ? EP0_SIZE : ep0_left;
  pma_write(BUF_EP0_TX, ep0_data, n);
  BT(0, 1) = n;
  ep0_data += n; ep0_left -= n;
  if (n < EP0_SIZE) ep0_zlp = 0;
  ep_set_tx(0, TX_VALID);
}
static void ep0_send(const uint8_t *d, uint16_t n, uint16_t wlen) {
  if (n > wlen) n = wlen;
  ep0_data = d; ep0_left = n; ep0_zlp = (n % EP0_SIZE == 0 && n < wlen);
  ep0_send_next();
}
static void ep0_stall(void) { ep_set_tx(0, TX_STALL); ep_set_rx(0, RX_STALL); }

static uint8_t str_buf[2 + 2 * 32];
static const uint8_t *string_desc(int idx, uint16_t *len) {
  static const char hex[] = "0123456789ABCDEF";
  char tmp[25]; const char *s;
  if (idx == 0) { str_buf[0] = 4; str_buf[1] = 3; str_buf[2] = 0x09; str_buf[3] = 0x04; *len = 4; return str_buf; }
  if (idx == 3) {                                    /* serial number: the chip's unique ID */
    for (int w = 0; w < 3; w++) for (int b = 0; b < 8; b++) tmp[8 * w + b] = hex[(UID(2 - w) >> (28 - 4 * b)) & 15];
    tmp[24] = 0; s = tmp;
  } else if (idx <= 2) s = strings[idx - 1]; else return 0;
  int n = 0; while (s[n] && n < 32) { str_buf[2 + 2 * n] = (uint8_t)s[n]; str_buf[3 + 2 * n] = 0; n++; }
  str_buf[0] = (uint8_t)(2 + 2 * n); str_buf[1] = 3; *len = str_buf[0];
  return str_buf;
}

/* Output: a ring the main code fills, sent 64 bytes at a time */
static uint8_t tx_ring[1024];
static uint16_t tx_head, tx_tail;
static uint8_t tx_busy, tx_last_full, tx_dead;
/* Input: one command line, held until the shell has run it */
static char rx_line[96]; static uint16_t rx_len; static uint8_t line_ready, last_cr;

static int ring_put(uint8_t c) {
  uint16_t n = (uint16_t)((tx_head + 1) % sizeof tx_ring);
  if (n == tx_tail) return 0;
  tx_ring[tx_head] = c; tx_head = n;
  return 1;
}
static void ring_puts(const char *s) { while (*s) ring_put((uint8_t)*s++); }

static void configure_data_eps(void) {
  ep_init(1, 0x0001, BUF_EP1_TX, 0, 0);              /* bulk IN */
  ep_set_tx(1, TX_NAK); tx_busy = 0; tx_last_full = 0;
  ep_init(2, 0x0002, 0, BUF_EP2_RX, 0x8400);         /* bulk OUT, 64 bytes */
  ep_set_rx(2, RX_VALID);
  ep_init(3, 0x0603, BUF_EP3_TX, 0, 0);              /* interrupt IN */
  ep_set_tx(3, TX_NAK);
  tx_head = tx_tail = 0; tx_dead = 0;
  rx_len = 0; line_ready = 0; last_cr = 0;
  configured = 1;
}

static void handle_setup(void) {
  uint8_t s[8]; pma_read(BUF_EP0_RX, s, 8);
  uint8_t type = s[0], req = s[1];
  uint16_t value = (uint16_t)(s[2] | s[3] << 8), wlen = (uint16_t)(s[6] | s[7] << 8);
  setup_req = 0;
  if (type == 0x80 && req == 6) {                    /* GET_DESCRIPTOR */
    uint16_t len;
    switch (value >> 8) {
    case 1: ep0_send(dev_desc, sizeof dev_desc, wlen); return;
    case 2: ep0_send(cfg_desc, sizeof cfg_desc, wlen); return;
    case 3: { const uint8_t *d = string_desc(value & 0xFF, &len); if (d) { ep0_send(d, len, wlen); return; } break; }
    }
  } else if (type == 0x00 && req == 5) {             /* SET_ADDRESS: applied after the status stage */
    pending_addr = value & 0x7F; ep0_send(0, 0, 0); return;
  } else if (type == 0x00 && req == 9) {             /* SET_CONFIGURATION */
    if (value) configure_data_eps(); else configured = 0;
    ep0_send(0, 0, 0); return;
  } else if (type == 0x80 && req == 8) {             /* GET_CONFIGURATION */
    static uint8_t c; c = configured; ep0_send(&c, 1, wlen); return;
  } else if (type == 0x80 && req == 0) {             /* GET_STATUS */
    static const uint8_t z[2]; ep0_send(z, 2, wlen); return;
  } else if (type == 0x21 && req == 0x20) {          /* SET_LINE_CODING: data stage follows */
    setup_req = 0x20; ep_set_rx(0, RX_VALID); return;
  } else if (type == 0xA1 && req == 0x21) {          /* GET_LINE_CODING */
    ep0_send(line_coding, 7, wlen); return;
  } else if (type == 0x21 && (req == 0x22 || req == 0x23)) {  /* SET_CONTROL_LINE_STATE, SEND_BREAK */
    if (req == 0x22) tx_dead = 0;                    /* a program opened the port: output goes again */
    ep0_send(0, 0, 0); return;
  } else if (type == 0x01 && req == 11) {            /* SET_INTERFACE */
    ep0_send(0, 0, 0); return;
  }
  ep0_stall();
}

static void bus_reset(void) {
  USB_BUFTBL = 0;
  ep_init(0, 0x0200, BUF_EP0_TX, BUF_EP0_RX, 0x8400);  /* control, 64 bytes */
  ep_set_rx(0, RX_VALID); ep_set_tx(0, TX_NAK);
  for (int i = 1; i < 8; i++) EPT_WRITE(i, (USB_EPT(i) & 0x7070));   /* the others off */
  USB_DEVADDR = 0x80;
  configured = 0; pending_addr = 0;
}

/* Received characters: echoed, as the NanoVNA shell does. An empty line is answered with
   the prompt at once: PC programs find the unit by sending one and waiting 50 ms. */
static void rx_chars(const uint8_t *buf, uint16_t n) {
  if (n) tx_dead = 0;                                /* someone is there: replies go again */
  for (uint16_t i = 0; i < n && !line_ready; i++) {
    char c = (char)buf[i];
    if (c == '\n' && last_cr) { last_cr = 0; continue; }   /* CR LF: one line */
    last_cr = c == '\r';
    if (c == '\r' || c == '\n') {
      ring_puts("\r\n");
      if (rx_len) { rx_line[rx_len] = 0; line_ready = 1; }
      else ring_puts("ch> ");
    } else if (c == 8 || c == 127) {
      if (rx_len) { rx_len--; ring_puts("\b \b"); }
    } else if (c >= ' ' && rx_len < sizeof rx_line - 1) {
      rx_line[rx_len++] = c; ring_put((uint8_t)c);
    }
  }
}

/* A transfer that ends on a full packet needs a zero-length packet after it, or the host's
   read stays open waiting for more, and the prompt is held there until the next reply */
static void tx_kick(void) {
  if (!configured || tx_busy) return;
  if (tx_head == tx_tail) {
    if (tx_last_full) { tx_last_full = 0; BT(1, 1) = 0; tx_busy = 1; ep_set_tx(1, TX_VALID); }
    return;
  }
  uint8_t chunk[DATA_SIZE]; uint16_t n = 0;
  while (n < DATA_SIZE && tx_tail != tx_head) { chunk[n++] = tx_ring[tx_tail]; tx_tail = (uint16_t)((tx_tail + 1) % sizeof tx_ring); }
  pma_write(BUF_EP1_TX, chunk, n); BT(1, 1) = n;
  tx_last_full = n == DATA_SIZE;
  tx_busy = 1; ep_set_tx(1, TX_VALID);
}

void usb_poll(void) {
  if (!started) return;
  tx_kick();
  uint16_t ists = (uint16_t)USB_INTSTS;
  if (ists & 0x0400) { USB_INTSTS = (uint16_t)~0x0400; bus_reset(); return; }   /* bus reset */
  if (ists & 0x0800) USB_INTSTS = (uint16_t)~0x0800;   /* suspend: the bus went idle */
  if (ists & 0x1000) USB_INTSTS = (uint16_t)~0x1000;   /* wakeup */
  if (ists & 0x0200) USB_INTSTS = (uint16_t)~0x0200;   /* start of frame */
  if (ists & 0x0100) USB_INTSTS = (uint16_t)~0x0100;   /* expected start of frame missing */
  if (ists & 0x2000) USB_INTSTS = (uint16_t)~0x2000;   /* bus error */
  if (ists & 0x4000) USB_INTSTS = (uint16_t)~0x4000;   /* buffer overrun */
  if (!(ists & 0x8000)) return;
  int ep = ists & 0x0F;
  uint16_t r = (uint16_t)USB_EPT(ep);
  if (ep == 0) {
    if (r & EP_CTR_TX) {
      ep_clear(0, EP_CTR_TX);
      if (pending_addr) { USB_DEVADDR = 0x80 | pending_addr; pending_addr = 0; }
      if (ep0_left || ep0_zlp) ep0_send_next();
      else ep_set_rx(0, RX_VALID);
    }
    if (r & EP_CTR_RX) {
      ep_clear(0, EP_CTR_RX);
      if (r & EP_SETUP) handle_setup();
      else if (setup_req == 0x20) {
        pma_read(BUF_EP0_RX, line_coding, 7);
        setup_req = 0; ep0_send(0, 0, 0);
      } else ep_set_rx(0, RX_VALID);                 /* status stage of an IN transfer */
    }
  } else if (ep == 1 && (r & EP_CTR_TX)) {
    ep_clear(1, EP_CTR_TX); tx_busy = 0;
    tx_kick();
  } else if (ep == 2 && (r & EP_CTR_RX)) {
    ep_clear(2, EP_CTR_RX);
    uint16_t n = BT(2, 3) & 0x3FF; uint8_t buf[DATA_SIZE];
    if (n > DATA_SIZE) n = DATA_SIZE;
    pma_read(BUF_EP2_RX, buf, n);
    rx_chars(buf, n);
    if (!line_ready) ep_set_rx(2, RX_VALID);         /* else wait (NAK) until the line has run */
    tx_kick();
  } else if (ep == 3 && (r & EP_CTR_TX)) {
    ep_clear(3, EP_CTR_TX);
  }
}

/* USB from the PLL, which runs at exactly 48 MHz from the TCXO: USBDIV {27, 23:22} = 001
   (undivided), and not from the internal oscillator (CRM_MISC3 bit 8) */
void usb_start(void) {
  if (!clock_on_tcxo()) return;
  CRM_APB1EN |= 1u << 23;
  USB_CFG = 0x0002;                                  /* D+ pull-up off: the host sees nothing yet */
  CRM_CFG = (CRM_CFG & ~((1u << 27) | (3u << 22))) | (1u << 22);
  CRM_MISC3 &= ~(1u << 8);
  USB_CTRL = 0x0001;                                 /* transceiver on, core held in reset */
  delay_us(20000);
  USB_CTRL = 0x0000;
  USB_INTSTS = 0;
  bus_reset();
  started = 1;
  USB_CFG = 0x0000;                                  /* pull-up on: the host sees the unit */
}

/* Before any reset: the host sees the unit go, so Zeenko's bootloader (or DipStick again)
   is found afresh */
void usb_stop(void) {
  if (!started) return;
  USB_CFG = 0x0002;
  USB_CTRL = 0x0003;
  started = 0; configured = 0;
}

int usb_connected(void) { return configured; }

const char *usb_line(void) { return line_ready ? rx_line : 0; }
void usb_line_done(void) {
  rx_len = 0; line_ready = 0;
  ring_puts("ch> ");
  if (configured) ep_set_rx(2, RX_VALID);
  tx_kick();
}

/* Output waits for the host to read; if nothing has been taken for 300 ms (no program has
   the port open), the rest is dropped until the port is opened again */
void usb_putc(char c) {
  if (!configured || tx_dead) return;
  for (uint32_t t0 = now_ms(); !ring_put((uint8_t)c);) {
    usb_poll(); wdt_feed();
    if (!configured || now_ms() - t0 > 300) { tx_dead = 1; return; }
  }
}
void usb_puts(const char *s) { while (*s) usb_putc(*s++); }
void usb_flush(void) {
  for (uint32_t t0 = now_ms(); configured && !tx_dead && (tx_head != tx_tail || tx_busy) && now_ms() - t0 < 300;) { usb_poll(); wdt_feed(); }
}
