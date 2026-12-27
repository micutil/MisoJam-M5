#ifndef __KEYBOARD_H__
#define __KEYBOARD_H__

#include <stdint.h>

#define KEY_RING_SIZE 4096
static volatile unsigned char g_key_ring[KEY_RING_SIZE];
static volatile int g_key_head = 0;
static volatile int g_key_tail = 0;

static void mj_ime_raw_push(unsigned char ch) {
  if (ch == '\r') ch = '\n';
  if (ch == 0x1b) _g.key_flg_esc = 1;
  int next = (g_key_head + 1) % KEY_RING_SIZE;
  if (next != g_key_tail) {
    g_key_ring[g_key_head] = ch;
    g_key_head = next;
  }
}

#include "mj_jp_ime.h"

void ij_push_key_raw(unsigned char ch) {
  mj_ime_raw_push(ch);
}

void ij_push_key(unsigned char ch) {
  mj_ime_feed(ch);
}

void ij_push_key_web(unsigned char ch) {
  mj_ime_feed(ch);
}

const char* ij_ime_mode_label(void) {
  return mj_ime_short_label();
}

struct keyflg_def key_flg;

void key_init(void) {
  g_key_head = 0;
  g_key_tail = 0;
}

INLINE void key_enable(int flg) {
  (void)flg;
}

INLINE void key_send_reset(void) {
}

INLINE int key_btn(int n) {
  (void)n;
  return 0;
}

uint key_getKeyboardID(void) {
  return 0;
}

char* keybuf = (char*)RAM_KEYBUF + 1;

int key_getKey(void) {
  ij_poll_serial();
  if (ij_tick_16ms()) {
    psg_tick();
  }
  int ret = -1;
  if (g_key_head != g_key_tail) {
    ret = (int)g_key_ring[g_key_tail];
    g_key_tail = (g_key_tail + 1) % KEY_RING_SIZE;
  }
  if (ret < 0) {
    ij_delay_ms(1);
  }
  return ret;
}

void key_clearKey(void) {
  *keybuf = 0;
  g_key_head = 0;
  g_key_tail = 0;
}

void ij_uart_config(int16_t txd, int16_t rxd);
void ij_uart_bps(int bps);

S_INLINE void uart_init(void) {
  _g.uartmode_txd = 6;
}

INLINE void uart_bps(int uart) {
  ij_uart_bps(uart);
}

INLINE void IJB_uart(int16 txd, int16 rxd) {
  ij_uart_config(txd, rxd);
}

void uart_putc(char c) {
  ij_serial_write_byte((uint8_t)c);
}

void put_chr(char c) {
  screen_putc(c);
  if (_g.uartmode_txd) {
    uart_putc(c);
  }
}

void put_chr_raw(char c) {
  screen_putc_raw(c);
  if (_g.uartmode_txd) {
    uart_putc(c);
  }
}

int stopExecute(void) {
  ij_poll_serial();
  if (ij_tick_16ms()) {
    psg_tick();
  }
  if (_g.key_flg_esc) {
    _g.key_flg_esc = 0;
    return 1;
  }
  return 0;
}

void ij_uart_vram_poke(int cx, int cy, unsigned char ch) {
  if (cx < 0 || cx >= 32 || cy < 0 || cy >= 24) return;
  uint8_t pkt[4];
  pkt[0] = 0x16;
  pkt[1] = (uint8_t)(32 + cx);
  pkt[2] = (uint8_t)(32 + cy);
  pkt[3] = ch;
  ij_serial_write_bytes(pkt, 4);
}

#endif
