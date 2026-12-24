#include "ij_gj.h"
#include <Arduino.h>
#include <Preferences.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

extern "C" {
  const uint8_t* ij_get_font_rom(void);
  const uint8_t* ij_get_pcg_ram(void);
  int ij_get_pcg_start(void);
}

// 16-color palette (RGB888): PanCake-compatible 16 colors
static const uint32_t kGjPalette[16] = {
  0x000000, // 0: Black  (0, 0, 0)
  0xFFFFFF, // 1: White  (255, 255, 255)
  0xE31B29, // 2: Red    (227, 27, 41)
  0xFF688B, // 3: Pink   (255, 104, 139)
  0xF27E30, // 4: Orange (242, 126, 48)
  0xFFCB3D, // 5: Yellow (255, 203, 61)
  0xFFDEA9, // 6: Peach  (255, 222, 169)
  0x6B4A2B, // 7: Brown  (107, 74, 43)
  0x91CA18, // 8: Lime   (145, 202, 24)
  0x1C4D37, // 9: Green  (28, 77, 55)
  0x43AFD7, // A(10): Sky   (67, 175, 215)
  0x264AD0, // B(11): Blue  (38, 74, 208)
  0x1A2466, // C(12): Navy  (26, 36, 102)
  0x6337BB, // D(13): Violet(99, 55, 187)
  0xB23FAB, // E(14): Purple(178, 63, 171)
  0xCCCCCC  // F(15): Gray  (204, 204, 204)
};

// 12 original 8x8 4-bit preset sprites (each 8 rows of 8 hex nibbles, 0=transparent)
static const char* const kGjPresetSpr[12] = {
  // 0: Strawberry character
  "00888800"
  "02288220"
  "22122222"
  "20222202"
  "22222222"
  "02522520"
  "02222220"
  "00222200",
  // 1: Mini Robot
  "00055000"
  "00FFFF00"
  "0F2FF2F0"
  "0FFFFFF0"
  "00BBBB00"
  "0FBBBBF0"
  "00B00B00"
  "07700770",
  // 2: Rocket
  "00022000"
  "00211200"
  "001AA100"
  "00111100"
  "02111120"
  "22111122"
  "00455400"
  "00044000",
  // 3: Racing Car
  "00000000"
  "00222200"
  "02AAAA20"
  "22222222"
  "22522522"
  "0FF00FF0"
  "00000000"
  "00000000",
  // 4: UFO
  "000AA000"
  "00AAAA00"
  "0FFFFFF0"
  "F5FF5FF5"
  "0FFFFFF0"
  "00400400"
  "00000000"
  "00000000",
  // 5: Coin
  "00555500"
  "05155450"
  "51544545"
  "55544545"
  "55544545"
  "55544545"
  "05444450"
  "00444400",
  // 6: Diamond
  "001AA100"
  "01AAAA10"
  "1AA11AAB"
  "AABBBBBA"
  "0ABBBBA0"
  "00ABBA00"
  "000BB000"
  "00000000",
  // 7: Heart
  "02200220"
  "23322322"
  "23122222"
  "22222222"
  "02222220"
  "00222200"
  "00022000"
  "00000000",
  // 8: Cute Monster
  "00DDDD00"
  "0DDDDDD0"
  "DD10D10D"
  "DD11D11D"
  "DDDDDDDD"
  "DDEEEEDD"
  "D0DD0DD0"
  "00000000",
  // 9: Explosion
  "40050040"
  "04515400"
  "05111540"
  "51111150"
  "05111540"
  "40515404"
  "00404000"
  "00000000",
  // 10: Tropical Fish
  "00044000"
  "00455404"
  "04105544"
  "44555444"
  "04554404"
  "00440000"
  "00000000"
  "00000000",
  // 11: Star
  "00055000"
  "00055000"
  "55515555"
  "05555540"
  "00555400"
  "05500450"
  "54000045"
  "00000000"
};
static uint8_t g_gj_preset_cache[12][32];
static bool g_gj_preset_inited = false;

static void ensure_presets(void) {
  if (g_gj_preset_inited) return;
  for (int p = 0; p < 12; p++) {
    memset(g_gj_preset_cache[p], 0, 32);
    const char* hex = kGjPresetSpr[p];
    for (int i = 0; i < 64 && hex[i]; i++) {
      char hc = hex[i];
      int v = (hc >= '0' && hc <= '9') ? (hc - '0')
            : (hc >= 'A' && hc <= 'F') ? (hc - 'A' + 10)
            : (hc >= 'a' && hc <= 'f') ? (hc - 'a' + 10) : 0;
      if (i & 1) g_gj_preset_cache[p][i >> 1] |= (uint8_t)v;
      else       g_gj_preset_cache[p][i >> 1] |= (uint8_t)(v << 4);
    }
  }
  g_gj_preset_inited = true;
}

static inline void fb_pset(int x, int y, uint8_t c);
static void fb_line(int x0, int y0, int x1, int y1, uint8_t c);
static void fb_box(int x0, int y0, int x1, int y1, uint8_t c, int fill);
static void fb_circle(int xc, int yc, int r, uint8_t c, int fill);

static void fb_image(int id) {
  switch (id) {
    case 0: { // M5 Strawberry & Gradient Sky
      fb_box(0, 0, 255, 63, 12, 1);
      fb_box(0, 64, 255, 115, 11, 1);
      fb_box(0, 116, 255, 149, 10, 1);
      fb_box(0, 150, 255, 191, 9, 1);
      fb_box(0, 150, 255, 158, 8, 1);
      for (int i = 0; i < 30; i++) {
        int sx = (i * 53 + 17) % 256;
        int sy = (i * 29 + 7) % 90;
        fb_pset(sx, sy, (i % 3 == 0) ? 5 : 1);
      }
      // Big Strawberry emblem on center
      fb_circle(128, 96, 36, 2, 1);
      fb_circle(128, 116, 24, 2, 1);
      fb_box(112, 54, 144, 62, 8, 1);
      fb_box(122, 46, 134, 54, 9, 1);
      fb_circle(114, 84, 5, 1, 1);
      for (int y = 76; y <= 124; y += 12) {
        for (int x = 104 + ((y / 12) & 1) * 8; x <= 152; x += 16) {
          if ((x - 128) * (x - 128) + (y - 100) * (y - 100) < 750) fb_pset(x, y, 5);
        }
      }
      break;
    }
    case 1: { // Blue Sky, Mt. Fuji & Meadow
      fb_box(0, 0, 255, 127, 10, 1);
      fb_circle(48, 34, 14, 1, 1); fb_circle(62, 36, 11, 1, 1); fb_circle(36, 38, 10, 1, 1);
      fb_circle(196, 28, 12, 1, 1); fb_circle(210, 30, 15, 1, 1);
      // Mt. Fuji
      for (int dy = 0; dy < 58; dy++) {
        int y = 70 + dy;
        int half = 12 + dy;
        uint8_t col = (dy < 16 || (dy < 22 && ((dy + 1) % 3 == 0))) ? 1 : 11;
        fb_line(128 - half, y, 128 + half, y, col);
      }
      fb_box(0, 128, 255, 191, 8, 1);
      fb_box(0, 156, 255, 191, 9, 1);
      for (int i = 0; i < 18; i++) {
        int fx = (i * 41 + 13) % 248 + 4;
        int fy = 136 + (i * 19) % 48;
        fb_pset(fx, fy, (i & 1) ? 2 : 5);
      }
      break;
    }
    case 2: { // Racing Circuit
      fb_box(0, 0, 255, 191, 8, 1);
      fb_box(52, 0, 203, 191, 0, 1);
      for (int y = 0; y < 192; y += 16) {
        uint8_t kc = ((y / 16) & 1) ? 2 : 1;
        fb_box(46, y, 51, y + 15, kc, 1);
        fb_box(204, y, 209, y + 15, kc, 1);
        if ((y / 16) % 2 == 0) fb_box(126, y + 2, 129, y + 11, 1, 1);
      }
      for (int y = 20; y < 180; y += 44) {
        fb_circle(22, y, 10, 9, 1);
        fb_circle(233, y + 18, 10, 9, 1);
      }
      break;
    }
    case 3: { // Sunset Beach
      fb_box(0, 0, 255, 39, 14, 1);
      fb_box(0, 40, 255, 79, 4, 1);
      fb_box(0, 80, 255, 109, 5, 1);
      fb_circle(128, 96, 22, 1, 1);
      fb_circle(128, 96, 18, 5, 1);
      fb_box(0, 110, 255, 155, 11, 1);
      fb_box(0, 110, 255, 122, 10, 1);
      for (int i = 0; i < 24; i++) {
        int wx = 100 + ((i * 23) % 56);
        int wy = 114 + (i * 7) % 36;
        fb_line(wx, wy, wx + 8, wy, 5);
      }
      fb_box(0, 156, 255, 191, 6, 1);
      break;
    }
    case 4: { // Deep Space
      fb_box(0, 0, 255, 191, 0, 1);
      fb_box(0, 140, 255, 191, 12, 1);
      for (int i = 0; i < 45; i++) {
        int sx = (i * 61 + 11) % 256;
        int sy = (i * 37 + 5) % 180;
        fb_pset(sx, sy, (i % 5 == 0) ? 5 : ((i % 3 == 0) ? 10 : 1));
      }
      // Planet 1 (Earth-like)
      fb_circle(48, 54, 24, 11, 1);
      fb_circle(42, 48, 8, 8, 1);
      fb_circle(56, 62, 6, 9, 1);
      // Planet 2 (Ringed)
      fb_circle(198, 56, 16, 4, 1);
      fb_line(170, 62, 226, 50, 5);
      fb_line(172, 64, 224, 52, 6);
      break;
    }
    default: { // 5: Deep Sea & Coral
      fb_box(0, 0, 255, 63, 10, 1);
      fb_box(0, 64, 255, 127, 11, 1);
      fb_box(0, 128, 255, 175, 12, 1);
      fb_box(0, 176, 255, 191, 6, 1);
      for (int x = 16; x < 248; x += 32) {
        for (int y = 128; y < 176; y += 4) {
          int ox = ((y / 4) & 1) ? 2 : -2;
          fb_box(x + ox, y, x + ox + 3, y + 3, (x & 32) ? 8 : 9, 1);
        }
      }
      for (int i = 0; i < 16; i++) {
        int bx = (i * 37 + 20) % 240 + 8;
        int by = (i * 29 + 12) % 140 + 10;
        fb_circle(bx, by, (i % 3) + 2, (i & 1) ? 1 : 10, 0);
      }
      fb_circle(64, 172, 8, 3, 1);
      fb_circle(192, 172, 10, 4, 1);
      break;
    }
  }
}

static SemaphoreHandle_t g_gj_mtx = NULL;
static uint8_t* g_gj_fb = NULL; // 256*192/2 = 24576 bytes (4bpp packed)
static int g_gj_mode = 0;       // 0=off, 1=gfx+text, 2=gfx only
static volatile uint32_t g_gj_seq = 0;
static ij_gj_spr_t g_gj_spr[IJ_GJ_MAX_SPR];
static uint8_t g_gj_def[IJ_GJ_MAX_DEF][32]; // 8x8 x 4bpp

static ij_gj_ui_t g_gj_ui;
static volatile uint32_t g_gj_ui_seq = 1;

static void set_default_ui(void) {
  memset(&g_gj_ui, 0, sizeof(g_gj_ui));
  g_gj_ui.text_fg = -1;
  g_gj_ui.text_bg = -1;
  g_gj_ui.border_rgb = -1;
  g_gj_ui.skin_id = 0;
  g_gj_ui.vled_mode = 1;
  g_gj_ui.pad_mode = 0;
  g_gj_ui.zoom_mode = 0;
  g_gj_ui.pos_align_x = 0;
  g_gj_ui.pos_align_y = 0;
  g_gj_ui.pos_off_x = 0;
  g_gj_ui.pos_off_y = 0;
  g_gj_ui.margin_top = 0;
  g_gj_ui.margin_right = 0;
  g_gj_ui.margin_bottom = 0;
  g_gj_ui.margin_left = 0;
  g_gj_ui.gap_top = 6;
  g_gj_ui.gap_right = 6;
  g_gj_ui.gap_bottom = 6;
  g_gj_ui.gap_left = 6;
  g_gj_ui.bgimg_path[0] = '\0';
  g_gj_ui.title[0] = '\0';
  g_gj_ui.pad_keys[0] = 30;  // UP
  g_gj_ui.pad_keys[1] = 31;  // DOWN
  g_gj_ui.pad_keys[2] = 28;  // LEFT
  g_gj_ui.pad_keys[3] = 29;  // RIGHT
  g_gj_ui.pad_keys[4] = ' '; // A / Circle
  g_gj_ui.pad_keys[5] = 0;   // B / Cross -> BTN()
  g_gj_ui.pad_keys[6] = 'Z'; // Square / X
  g_gj_ui.pad_keys[7] = 'X'; // Triangle / Y
  strcpy(g_gj_ui.pad_labels[0], "^");
  strcpy(g_gj_ui.pad_labels[1], "v");
  strcpy(g_gj_ui.pad_labels[2], "<");
  strcpy(g_gj_ui.pad_labels[3], ">");
  strcpy(g_gj_ui.pad_labels[4], "A");
  strcpy(g_gj_ui.pad_labels[5], "B");
  strcpy(g_gj_ui.pad_labels[6], "X");
  strcpy(g_gj_ui.pad_labels[7], "Y");
}

static void save_ui_prefs(void) {
  Preferences prefs;
  if (prefs.begin("ij_gj", false)) {
    prefs.putChar("tfg", g_gj_ui.text_fg);
    prefs.putChar("tbg", g_gj_ui.text_bg);
    prefs.putInt("bcol", g_gj_ui.border_rgb);
    prefs.putUChar("skin", g_gj_ui.skin_id);
    prefs.putUChar("vled", g_gj_ui.vled_mode);
    prefs.putUChar("pad", g_gj_ui.pad_mode);
    prefs.putUChar("zoom", g_gj_ui.zoom_mode);
    prefs.putUChar("pax", g_gj_ui.pos_align_x);
    prefs.putUChar("pay", g_gj_ui.pos_align_y);
    prefs.putShort("pox", g_gj_ui.pos_off_x);
    prefs.putShort("poy", g_gj_ui.pos_off_y);
    prefs.putShort("mt", g_gj_ui.margin_top);
    prefs.putShort("mr", g_gj_ui.margin_right);
    prefs.putShort("mb", g_gj_ui.margin_bottom);
    prefs.putShort("ml", g_gj_ui.margin_left);
    prefs.putShort("gt", g_gj_ui.gap_top);
    prefs.putShort("gr", g_gj_ui.gap_right);
    prefs.putShort("gb", g_gj_ui.gap_bottom);
    prefs.putShort("gl", g_gj_ui.gap_left);
    prefs.putString("bgimg", g_gj_ui.bgimg_path);
    prefs.putString("title", g_gj_ui.title);
    prefs.putBytes("pkeys", g_gj_ui.pad_keys, sizeof(g_gj_ui.pad_keys));
    prefs.putBytes("plab", g_gj_ui.pad_labels, sizeof(g_gj_ui.pad_labels));
    prefs.end();
  }
}

void ij_gj_init(void) {
  set_default_ui();
  Preferences prefs;
  if (prefs.begin("ij_gj", true)) {
    if (prefs.isKey("tfg")) g_gj_ui.text_fg = prefs.getChar("tfg", -1);
    if (prefs.isKey("tbg")) g_gj_ui.text_bg = prefs.getChar("tbg", -1);
    if (prefs.isKey("bcol")) g_gj_ui.border_rgb = prefs.getInt("bcol", -1);
    if (prefs.isKey("skin")) g_gj_ui.skin_id = prefs.getUChar("skin", 0);
    if (prefs.isKey("vled")) g_gj_ui.vled_mode = prefs.getUChar("vled", 1);
    if (prefs.isKey("pad")) g_gj_ui.pad_mode = prefs.getUChar("pad", 0);
    if (prefs.isKey("zoom")) g_gj_ui.zoom_mode = prefs.getUChar("zoom", 0);
    if (prefs.isKey("pax")) g_gj_ui.pos_align_x = prefs.getUChar("pax", 0);
    if (prefs.isKey("pay")) g_gj_ui.pos_align_y = prefs.getUChar("pay", 0);
    if (prefs.isKey("pox")) g_gj_ui.pos_off_x = prefs.getShort("pox", 0);
    if (prefs.isKey("poy")) g_gj_ui.pos_off_y = prefs.getShort("poy", 0);
    if (prefs.isKey("mt")) g_gj_ui.margin_top = prefs.getShort("mt", 0);
    if (prefs.isKey("mr")) g_gj_ui.margin_right = prefs.getShort("mr", 0);
    if (prefs.isKey("mb")) g_gj_ui.margin_bottom = prefs.getShort("mb", 0);
    if (prefs.isKey("ml")) g_gj_ui.margin_left = prefs.getShort("ml", 0);
    if (prefs.isKey("gt")) g_gj_ui.gap_top = prefs.getShort("gt", 6);
    if (prefs.isKey("gr")) g_gj_ui.gap_right = prefs.getShort("gr", 6);
    if (prefs.isKey("gb")) g_gj_ui.gap_bottom = prefs.getShort("gb", 6);
    if (prefs.isKey("gl")) g_gj_ui.gap_left = prefs.getShort("gl", 6);
    if (prefs.isKey("bgimg")) {
      String s = prefs.getString("bgimg", "");
      strncpy(g_gj_ui.bgimg_path, s.c_str(), sizeof(g_gj_ui.bgimg_path) - 1);
      g_gj_ui.bgimg_path[sizeof(g_gj_ui.bgimg_path) - 1] = '\0';
    }
    if (prefs.isKey("title")) {
      String s = prefs.getString("title", "");
      strncpy(g_gj_ui.title, s.c_str(), sizeof(g_gj_ui.title) - 1);
      g_gj_ui.title[sizeof(g_gj_ui.title) - 1] = '\0';
    }
    if (prefs.isKey("pkeys")) {
      prefs.getBytes("pkeys", g_gj_ui.pad_keys, sizeof(g_gj_ui.pad_keys));
    }
    if (prefs.isKey("plab")) {
      prefs.getBytes("plab", g_gj_ui.pad_labels, sizeof(g_gj_ui.pad_labels));
    }
    prefs.end();
  }
  g_gj_ui_seq++;
}

static void ensure_mtx(void) {
  if (!g_gj_mtx) g_gj_mtx = xSemaphoreCreateMutex();
}

void ij_gj_lock(void) {
  ensure_mtx();
  if (g_gj_mtx) xSemaphoreTake(g_gj_mtx, portMAX_DELAY);
}

void ij_gj_unlock(void) {
  if (g_gj_mtx) xSemaphoreGive(g_gj_mtx);
}

static bool ensure_fb(void) {
  if (!g_gj_fb) {
    g_gj_fb = (uint8_t*)calloc(1, (IJ_GJ_W * IJ_GJ_H) / 2);
    if (!g_gj_fb) return false;
  }
  if (g_gj_mode == 0) g_gj_mode = 1;
  return true;
}

static void free_fb(void) {
  if (g_gj_fb) {
    free(g_gj_fb);
    g_gj_fb = NULL;
  }
  memset(g_gj_spr, 0, sizeof(g_gj_spr));
  g_gj_mode = 0;
  g_gj_seq++;
}

static inline void fb_pset(int x, int y, uint8_t c) {
  if (!g_gj_fb || x < 0 || x >= IJ_GJ_W || y < 0 || y >= IJ_GJ_H) return;
  c &= 0x0F;
  int idx = (y * IJ_GJ_W + x) >> 1;
  if (x & 1) g_gj_fb[idx] = (g_gj_fb[idx] & 0xF0) | c;
  else       g_gj_fb[idx] = (g_gj_fb[idx] & 0x0F) | (c << 4);
}

uint8_t ij_gj_get_pixel(int x, int y) {
  if (!g_gj_fb || x < 0 || x >= IJ_GJ_W || y < 0 || y >= IJ_GJ_H) return 0;
  int idx = (y * IJ_GJ_W + x) >> 1;
  return (x & 1) ? (g_gj_fb[idx] & 0x0F) : (g_gj_fb[idx] >> 4);
}

static void fb_clear(uint8_t c) {
  if (!g_gj_fb) return;
  c &= 0x0F;
  memset(g_gj_fb, (uint8_t)((c << 4) | c), (IJ_GJ_W * IJ_GJ_H) / 2);
}

static void fb_line(int x0, int y0, int x1, int y1, uint8_t c) {
  int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
  int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  while (1) {
    fb_pset(x0, y0, c);
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}

static void fb_box(int x0, int y0, int x1, int y1, uint8_t c, int fill) {
  if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
  if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
  if (fill) {
    for (int y = y0; y <= y1; y++) {
      for (int x = x0; x <= x1; x++) fb_pset(x, y, c);
    }
  } else {
    fb_line(x0, y0, x1, y0, c);
    fb_line(x0, y1, x1, y1, c);
    fb_line(x0, y0, x0, y1, c);
    fb_line(x1, y0, x1, y1, c);
  }
}

static void fb_circle(int xc, int yc, int r, uint8_t c, int fill) {
  if (r < 0) return;
  if (r == 0) { fb_pset(xc, yc, c); return; }
  int x = 0, y = r;
  int d = 3 - 2 * r;
  auto draw8 = [&](int px, int py) {
    if (fill) {
      for (int i = xc - px; i <= xc + px; i++) {
        fb_pset(i, yc + py, c);
        fb_pset(i, yc - py, c);
      }
      for (int i = xc - py; i <= xc + py; i++) {
        fb_pset(i, yc + px, c);
        fb_pset(i, yc - px, c);
      }
    } else {
      fb_pset(xc + px, yc + py, c); fb_pset(xc - px, yc + py, c);
      fb_pset(xc + px, yc - py, c); fb_pset(xc - px, yc - py, c);
      fb_pset(xc + py, yc + px, c); fb_pset(xc - py, yc + px, c);
      fb_pset(xc + py, yc - px, c); fb_pset(xc - py, yc - px, c);
    }
  };
  while (y >= x) {
    draw8(x, y);
    x++;
    if (d > 0) { y--; d += 4 * (x - y) + 10; }
    else       { d += 4 * x + 6; }
  }
}

static void fb_text(int x, int y, uint8_t c, const char* s, int scale) {
  const uint8_t* font_rom = ij_get_font_rom();
  const uint8_t* pcg_ram = ij_get_pcg_ram();
  int pcg_start = ij_get_pcg_start();
  if (!font_rom || !s) return;
  if (scale < 1) scale = 1;
  if (scale > 4) scale = 4;
  int cx = x;
  while (*s) {
    uint8_t ch = (uint8_t)(*s++);
    const uint8_t* glyph = (pcg_ram && ch >= pcg_start)
      ? &pcg_ram[(ch - pcg_start) * 8]
      : &font_rom[(int)ch * 8];
    for (int row = 0; row < 8; row++) {
      uint8_t bits = glyph[row];
      if (!bits) continue;
      for (int col = 0; col < 8; col++) {
        if (bits & (0x80 >> col)) {
          for (int sy = 0; sy < scale; sy++) {
            for (int sx = 0; sx < scale; sx++) {
              fb_pset(cx + col * scale + sx, y + row * scale + sy, c);
            }
          }
        }
      }
    }
    cx += 8 * scale;
  }
}

static int parse_color(const char* tok) {
  if (!tok || !*tok) return 1;
  // Support 2-digit PanCake-style hex "00".."0F" and single hex "A".."F", while keeping "10".."15" as decimal!
  if (strlen(tok) == 2 && tok[0] == '0' && isxdigit((unsigned char)tok[1])) {
    return (int)strtol(tok, NULL, 16) & 0x0F;
  }
  if (strlen(tok) == 1 && ((tok[0] >= 'A' && tok[0] <= 'F') || (tok[0] >= 'a' && tok[0] <= 'f'))) {
    return (int)strtol(tok, NULL, 16) & 0x0F;
  }
  if (tok[0] == '0' && (tok[1] == 'x' || tok[1] == 'X')) {
    return (int)strtol(tok + 2, NULL, 16) & 0x0F;
  }
  return atoi(tok) & 0x0F;
}

static int32_t parse_rgb_or_pal(const char* tok) {
  if (!tok || !*tok) return -1;
  if (strcmp(tok, "-1") == 0 || strcasecmp(tok, "OFF") == 0 || strcasecmp(tok, "DEF") == 0) {
    return -1;
  }
  if (tok[0] == '#') {
    return (int32_t)(strtol(tok + 1, NULL, 16) & 0xFFFFFF);
  }
  if (tok[0] == '0' && (tok[1] == 'x' || tok[1] == 'X')) {
    uint32_t v = (uint32_t)strtoul(tok + 2, NULL, 16);
    if (strlen(tok + 2) <= 2 && v < 16) return (int32_t)kGjPalette[v & 0x0F];
    return (int32_t)(v & 0xFFFFFF);
  }
  int p = parse_color(tok);
  return (int32_t)kGjPalette[p & 0x0F];
}

static int split_tokens(char* buf, char* argv[], int max_args) {
  int n = 0;
  char* p = buf;
  while (*p && n < max_args) {
    while (*p == ' ' || *p == '\t' || *p == ',') p++;
    if (!*p) break;
    argv[n++] = p;
    while (*p && *p != ' ' && *p != '\t' && *p != ',') p++;
    if (*p) *p++ = '\0';
  }
  return n;
}

int ij_gj_cmd(const char* args) {
  if (!args) return 0;
  char raw[256];
  strncpy(raw, args, sizeof(raw) - 1);
  raw[sizeof(raw) - 1] = '\0';

  // Trim leading spaces
  char* s = raw;
  while (*s == ' ' || *s == '\t') s++;
  if (!*s) return 0;

  // Keep a copy of text payload for TEXT command before tokenizing
  char work[256];
  strncpy(work, s, sizeof(work) - 1);
  work[sizeof(work) - 1] = '\0';

  char* tok[10] = {0};
  int nt = split_tokens(work, tok, 10);
  if (nt <= 0) return 0;

  char cmd[24];
  strncpy(cmd, tok[0], sizeof(cmd) - 1);
  cmd[sizeof(cmd) - 1] = '\0';
  for (int i = 0; cmd[i]; i++) cmd[i] = (char)toupper((unsigned char)cmd[i]);

  ij_gj_lock();

  if (strcmp(cmd, "OFF") == 0) {
    free_fb();
    ij_gj_unlock();
    return 1;
  }

  if (strcmp(cmd, "MODE") == 0 && nt >= 2) {
    int m = atoi(tok[1]);
    if (m <= 0) {
      g_gj_mode = 0;
      memset(g_gj_spr, 0, sizeof(g_gj_spr));
      g_gj_seq++;
    } else {
      if (ensure_fb()) {
        g_gj_mode = (m >= 2) ? 2 : 1;
        g_gj_seq++;
      }
    }
    ij_gj_unlock();
    return 1;
  }

  if (strcmp(cmd, "TCOL") == 0 || strcmp(cmd, "TXTCOL") == 0) {
    if (nt < 2 || atoi(tok[1]) < 0 || strcasecmp(tok[1], "OFF") == 0) {
      g_gj_ui.text_fg = -1;
      g_gj_ui.text_bg = -1;
    } else {
      g_gj_ui.text_fg = (int8_t)parse_color(tok[1]);
      if (nt >= 3) {
        g_gj_ui.text_bg = (atoi(tok[2]) < 0) ? -1 : (int8_t)parse_color(tok[2]);
      }
    }
    g_gj_ui_seq++;
    ij_gj_unlock();
    return 1;
  }

  if (strcmp(cmd, "BORDER") == 0 || strcmp(cmd, "FRAME") == 0) {
    g_gj_ui.border_rgb = (nt >= 2) ? parse_rgb_or_pal(tok[1]) : -1;
    g_gj_ui_seq++;
    ij_gj_unlock();
    return 1;
  }

  if (strcmp(cmd, "TITLE") == 0) {
    const char* p = s;
    while (*p && *p != ' ' && *p != '\t' && *p != ',') p++;
    while (*p == ' ' || *p == '\t' || *p == ',') p++;
    if (!*p || strcasecmp(p, "OFF") == 0) {
      g_gj_ui.title[0] = '\0';
    } else {
      strncpy(g_gj_ui.title, p, sizeof(g_gj_ui.title) - 1);
      g_gj_ui.title[sizeof(g_gj_ui.title) - 1] = '\0';
    }
    g_gj_ui_seq++;
    ij_gj_unlock();
    return 1;
  }

  if (strcmp(cmd, "SKIN") == 0) {
    int sid = 0;
    if (nt >= 2) {
      if (strcasecmp(tok[1], "OFF") == 0 || strcasecmp(tok[1], "NONE") == 0) sid = 0;
      else if (strcasecmp(tok[1], "POCKET") == 0) sid = 1;
      else if (strcasecmp(tok[1], "MONITOR") == 0 || strcasecmp(tok[1], "CRT") == 0) sid = 2;
      else if (strcasecmp(tok[1], "GW") == 0) sid = 3;
      else if (strcasecmp(tok[1], "WIDE") == 0) sid = 4;
      else if (strcasecmp(tok[1], "GG") == 0) sid = 5;
      else if (strcasecmp(tok[1], "GB") == 0) sid = 6;
      else if (strcasecmp(tok[1], "GBC") == 0) sid = 7;
      else if (strcasecmp(tok[1], "GBA") == 0) sid = 8;
      else if (strcasecmp(tok[1], "SW") == 0) sid = 9;
      else sid = atoi(tok[1]);
    }
    if (sid < 0) sid = 0;
    if (sid > 9) sid = 9;
    g_gj_ui.skin_id = (uint8_t)sid;
    g_gj_ui_seq++;
    ij_gj_unlock();
    return 1;
  }

  if (strcmp(cmd, "BGIMG") == 0) {
    if (nt < 2 || strcasecmp(tok[1], "OFF") == 0 || strcmp(tok[1], "0") == 0) {
      g_gj_ui.bgimg_path[0] = '\0';
    } else {
      if (tok[1][0] != '/') {
        snprintf(g_gj_ui.bgimg_path, sizeof(g_gj_ui.bgimg_path), "/%s", tok[1]);
      } else {
        strncpy(g_gj_ui.bgimg_path, tok[1], sizeof(g_gj_ui.bgimg_path) - 1);
        g_gj_ui.bgimg_path[sizeof(g_gj_ui.bgimg_path) - 1] = '\0';
      }
    }
    g_gj_ui_seq++;
    ij_gj_unlock();
    return 1;
  }

  if (strcmp(cmd, "VLED") == 0) {
    int m = (nt >= 2) ? atoi(tok[1]) : 1;
    if (m < 0) m = 0;
    if (m > 2) m = 2;
    g_gj_ui.vled_mode = (uint8_t)m;
    g_gj_ui_seq++;
    ij_gj_unlock();
    return 1;
  }

  if (strcmp(cmd, "PAD") == 0) {
    int m = 0;
    if (nt >= 2) {
      if (strcasecmp(tok[1], "OFF") == 0) m = 0;
      else if (strcasecmp(tok[1], "GB") == 0) m = 3;
      else if (strcasecmp(tok[1], "KBD") == 0) m = 4;
      else if (strcasecmp(tok[1], "CALC") == 0) m = 5;
      else if (strcasecmp(tok[1], "PS") == 0 || strcasecmp(tok[1], "4BTN") == 0) m = 6;
      else m = atoi(tok[1]);
    }
    if (m < 0) m = 0;
    if (m > 6) m = 6;
    g_gj_ui.pad_mode = (uint8_t)m;
    g_gj_ui_seq++;
    ij_gj_unlock();
    return 1;
  }

  if (strcmp(cmd, "MARGIN") == 0) {
    auto clamp_m = [](int v) -> int16_t {
      if (v < 0) return 0;
      if (v > 400) return 400;
      return (int16_t)v;
    };
    if (nt < 2 || strcasecmp(tok[1], "OFF") == 0 || strcasecmp(tok[1], "RESET") == 0) {
      g_gj_ui.margin_top = 0;
      g_gj_ui.margin_right = 0;
      g_gj_ui.margin_bottom = 0;
      g_gj_ui.margin_left = 0;
    } else if (nt >= 3 && (strcasecmp(tok[1], "TOP") == 0 || strcasecmp(tok[1], "RIGHT") == 0 ||
                           strcasecmp(tok[1], "BOTTOM") == 0 || strcasecmp(tok[1], "LEFT") == 0)) {
      int16_t v = clamp_m(atoi(tok[2]));
      if (strcasecmp(tok[1], "TOP") == 0) g_gj_ui.margin_top = v;
      else if (strcasecmp(tok[1], "RIGHT") == 0) g_gj_ui.margin_right = v;
      else if (strcasecmp(tok[1], "BOTTOM") == 0) g_gj_ui.margin_bottom = v;
      else if (strcasecmp(tok[1], "LEFT") == 0) g_gj_ui.margin_left = v;
    } else if (nt == 2) {
      int16_t v = clamp_m(atoi(tok[1]));
      g_gj_ui.margin_top = v;
      g_gj_ui.margin_right = v;
      g_gj_ui.margin_bottom = v;
      g_gj_ui.margin_left = v;
    } else if (nt == 3) {
      int16_t tb = clamp_m(atoi(tok[1]));
      int16_t lr = clamp_m(atoi(tok[2]));
      g_gj_ui.margin_top = tb;
      g_gj_ui.margin_bottom = tb;
      g_gj_ui.margin_right = lr;
      g_gj_ui.margin_left = lr;
    } else {
      g_gj_ui.margin_top = clamp_m(atoi(tok[1]));
      g_gj_ui.margin_right = clamp_m(atoi(tok[2]));
      g_gj_ui.margin_bottom = clamp_m(atoi(tok[3]));
      if (nt >= 5) g_gj_ui.margin_left = clamp_m(atoi(tok[4]));
    }
    g_gj_ui_seq++;
    ij_gj_unlock();
    return 1;
  }

  if (strcmp(cmd, "ZOOM") == 0) {
    int z = 0;
    if (nt >= 2 && strcasecmp(tok[1], "AUTO") != 0) {
      z = atoi(tok[1]);
      if (z < 0) z = 0;
      if (z > 4) z = 4;
    }
    g_gj_ui.zoom_mode = (uint8_t)z;
    g_gj_ui_seq++;
    ij_gj_unlock();
    return 1;
  }

  if (strcmp(cmd, "SCRPOS") == 0 || strcmp(cmd, "VIEWPOS") == 0) {
    uint8_t ax = 0, ay = 0;
    int16_t ox = 0, oy = 0;
    bool has_x_kw = false, has_y_kw = false;
    int nums[2] = {0, 0};
    int n_num = 0;
    for (int i = 1; i < nt; i++) {
      const char* t = tok[i];
      if (strcasecmp(t, "CENTER") == 0 || strcasecmp(t, "RESET") == 0 || strcasecmp(t, "AUTO") == 0) {
        ax = 0; ay = 0;
      } else if (strcasecmp(t, "LEFT") == 0) {
        ax = 1; has_x_kw = true;
      } else if (strcasecmp(t, "RIGHT") == 0) {
        ax = 2; has_x_kw = true;
      } else if (strcasecmp(t, "TOP") == 0) {
        ay = 1; has_y_kw = true;
      } else if (strcasecmp(t, "BOTTOM") == 0) {
        ay = 2; has_y_kw = true;
      } else if (isdigit((unsigned char)t[0]) || ((t[0] == '-' || t[0] == '+') && isdigit((unsigned char)t[1]))) {
        if (n_num < 2) nums[n_num++] = atoi(t);
      }
    }
    if (n_num >= 2) {
      ox = (int16_t)nums[0];
      oy = (int16_t)nums[1];
    } else if (n_num == 1) {
      if (has_y_kw && !has_x_kw) {
        oy = (int16_t)nums[0];
      } else {
        ox = (int16_t)nums[0];
      }
    }
    g_gj_ui.pos_align_x = ax;
    g_gj_ui.pos_align_y = ay;
    g_gj_ui.pos_off_x = ox;
    g_gj_ui.pos_off_y = oy;
    g_gj_ui_seq++;
    ij_gj_unlock();
    return 1;
  }

  if (strcmp(cmd, "GAP") == 0 || strcmp(cmd, "PADGAP") == 0) {
    auto clamp_g = [](int v) -> int16_t {
      if (v < 0) return 0;
      if (v > 200) return 200;
      return (int16_t)v;
    };
    if (nt < 2 || strcasecmp(tok[1], "RESET") == 0 || strcasecmp(tok[1], "DEFAULT") == 0) {
      g_gj_ui.gap_top = 6;
      g_gj_ui.gap_right = 6;
      g_gj_ui.gap_bottom = 6;
      g_gj_ui.gap_left = 6;
    } else if (nt >= 3 && (strcasecmp(tok[1], "TOP") == 0 || strcasecmp(tok[1], "RIGHT") == 0 ||
                           strcasecmp(tok[1], "BOTTOM") == 0 || strcasecmp(tok[1], "LEFT") == 0)) {
      int16_t v = clamp_g(atoi(tok[2]));
      if (strcasecmp(tok[1], "TOP") == 0) g_gj_ui.gap_top = v;
      else if (strcasecmp(tok[1], "RIGHT") == 0) g_gj_ui.gap_right = v;
      else if (strcasecmp(tok[1], "BOTTOM") == 0) g_gj_ui.gap_bottom = v;
      else if (strcasecmp(tok[1], "LEFT") == 0) g_gj_ui.gap_left = v;
    } else if (nt == 2) {
      int16_t v = clamp_g(atoi(tok[1]));
      g_gj_ui.gap_top = v;
      g_gj_ui.gap_right = v;
      g_gj_ui.gap_bottom = v;
      g_gj_ui.gap_left = v;
    } else if (nt == 3) {
      int16_t tb = clamp_g(atoi(tok[1]));
      int16_t lr = clamp_g(atoi(tok[2]));
      g_gj_ui.gap_top = tb;
      g_gj_ui.gap_bottom = tb;
      g_gj_ui.gap_right = lr;
      g_gj_ui.gap_left = lr;
    } else {
      g_gj_ui.gap_top = clamp_g(atoi(tok[1]));
      g_gj_ui.gap_right = clamp_g(atoi(tok[2]));
      g_gj_ui.gap_bottom = clamp_g(atoi(tok[3]));
      if (nt >= 5) g_gj_ui.gap_left = clamp_g(atoi(tok[4]));
    }
    g_gj_ui_seq++;
    ij_gj_unlock();
    return 1;
  }

  if (strcmp(cmd, "PADKEY") == 0 && nt >= 3) {
    int idx = atoi(tok[1]);
    if (idx >= 0 && idx < 8) {
      int k = 0;
      if (strlen(tok[2]) == 1 && !isdigit((unsigned char)tok[2][0])) {
        k = (unsigned char)tok[2][0];
      } else {
        k = (int)strtol(tok[2], NULL, 0);
      }
      g_gj_ui.pad_keys[idx] = (uint8_t)(k & 0xFF);
      if (nt >= 4) {
        strncpy(g_gj_ui.pad_labels[idx], tok[3], 5);
        g_gj_ui.pad_labels[idx][5] = '\0';
      }
      g_gj_ui_seq++;
    }
    ij_gj_unlock();
    return 1;
  }

  if (strcmp(cmd, "SAVE") == 0) {
    save_ui_prefs();
    ij_gj_unlock();
    return 1;
  }

  if (strcmp(cmd, "RESET") == 0) {
    set_default_ui();
    Preferences prefs;
    if (prefs.begin("ij_gj", false)) {
      prefs.clear();
      prefs.end();
    }
    g_gj_ui_seq++;
    ij_gj_unlock();
    return 1;
  }

  if (!ensure_fb()) {
    ij_gj_unlock();
    return 1;
  }

  if (strcmp(cmd, "CLS") == 0 || strcmp(cmd, "CLEAR") == 0) {
    uint8_t c = (nt >= 2) ? (uint8_t)parse_color(tok[1]) : 0;
    fb_clear(c);
    g_gj_seq++;
  } else if ((strcmp(cmd, "IMAGE") == 0 || strcmp(cmd, "IMG") == 0) && nt >= 2) {
    int img_id = (int)strtol(tok[1], NULL, 0);
    if (strlen(tok[1]) == 2 && tok[1][0] == '0' && isxdigit((unsigned char)tok[1][1])) {
      img_id = (int)strtol(tok[1], NULL, 16);
    }
    fb_image(img_id % 6);
    g_gj_seq++;
  } else if ((strcmp(cmd, "PSPR") == 0 || strcmp(cmd, "ISPR") == 0) && nt >= 5) {
    int id = atoi(tok[1]);
    if (id >= 0 && id < IJ_GJ_MAX_SPR) {
      int x = atoi(tok[2]), y = atoi(tok[3]);
      int pnum = atoi(tok[4]);
      int sc = (nt >= 6) ? atoi(tok[5]) : (g_gj_spr[id].scale ? (int)g_gj_spr[id].scale : 1);
      if (pnum < 0) {
        g_gj_spr[id].active = 0;
      } else {
        ensure_presets();
        g_gj_spr[id].active = 1;
        g_gj_spr[id].is_16col = 2; // 2 = built-in preset
        g_gj_spr[id].x = (int16_t)x;
        g_gj_spr[id].y = (int16_t)y;
        g_gj_spr[id].code = (uint16_t)(pnum % 12);
        g_gj_spr[id].scale = (uint8_t)((sc < 1) ? 1 : (sc > 4 ? 4 : sc));
      }
      g_gj_seq++;
    }
  } else if ((strcmp(cmd, "PSET") == 0 || strcmp(cmd, "DOT") == 0) && nt >= 3) {
    int x = atoi(tok[1]);
    int y = atoi(tok[2]);
    uint8_t c = (nt >= 4) ? (uint8_t)parse_color(tok[3]) : 1;
    fb_pset(x, y, c);
    g_gj_seq++;
  } else if (strcmp(cmd, "LINE") == 0 && nt >= 5) {
    int x0 = atoi(tok[1]), y0 = atoi(tok[2]);
    int x1 = atoi(tok[3]), y1 = atoi(tok[4]);
    uint8_t c = (nt >= 6) ? (uint8_t)parse_color(tok[5]) : 1;
    fb_line(x0, y0, x1, y1, c);
    g_gj_seq++;
  } else if ((strcmp(cmd, "BOX") == 0 || strcmp(cmd, "RECT") == 0) && nt >= 5) {
    int x0 = atoi(tok[1]), y0 = atoi(tok[2]);
    int x1 = atoi(tok[3]), y1 = atoi(tok[4]);
    uint8_t c = (nt >= 6) ? (uint8_t)parse_color(tok[5]) : 1;
    int fill = (nt >= 7) ? atoi(tok[6]) : 0;
    fb_box(x0, y0, x1, y1, c, fill);
    g_gj_seq++;
  } else if (strcmp(cmd, "CIRCLE") == 0 && nt >= 4) {
    int xc = atoi(tok[1]), yc = atoi(tok[2]), r = atoi(tok[3]);
    uint8_t c = (nt >= 5) ? (uint8_t)parse_color(tok[4]) : 1;
    int fill = (nt >= 6) ? atoi(tok[5]) : 0;
    fb_circle(xc, yc, r, c, fill);
    g_gj_seq++;
  } else if (strcmp(cmd, "TEXT") == 0 && nt >= 5) {
    int x = atoi(tok[1]), y = atoi(tok[2]);
    uint8_t c = (uint8_t)parse_color(tok[3]);
    // Find 4th argument start in raw string to preserve spaces in text
    const char* p = s;
    for (int skip = 0; skip < 4; skip++) {
      while (*p && *p != ' ' && *p != '\t' && *p != ',') p++;
      while (*p == ' ' || *p == '\t' || *p == ',') p++;
    }
    if (*p) fb_text(x, y, c, p, 1);
    g_gj_seq++;
  } else if (strcmp(cmd, "SPR") == 0 && nt >= 4) {
    int id = atoi(tok[1]);
    if (id >= 0 && id < IJ_GJ_MAX_SPR) {
      int x = atoi(tok[2]), y = atoi(tok[3]);
      int ch = (nt >= 5) ? atoi(tok[4]) : (int)g_gj_spr[id].code;
      int col = (nt >= 6) ? parse_color(tok[5]) : (int)g_gj_spr[id].col;
      int sc = (nt >= 7) ? atoi(tok[6]) : (g_gj_spr[id].scale ? (int)g_gj_spr[id].scale : 1);
      if (ch < 0 || (nt >= 6 && atoi(tok[5]) < 0)) {
        g_gj_spr[id].active = 0;
      } else {
        g_gj_spr[id].active = 1;
        g_gj_spr[id].is_16col = 0;
        g_gj_spr[id].x = (int16_t)x;
        g_gj_spr[id].y = (int16_t)y;
        g_gj_spr[id].code = (uint16_t)(ch & 0xFF);
        g_gj_spr[id].col = (uint8_t)(col & 0x0F);
        g_gj_spr[id].scale = (uint8_t)((sc < 1) ? 1 : (sc > 4 ? 4 : sc));
      }
      g_gj_seq++;
    }
  } else if (strcmp(cmd, "DEF") == 0 && nt >= 3) {
    int slot = atoi(tok[1]);
    const char* hex = tok[2];
    if (slot >= 0 && slot < IJ_GJ_MAX_DEF && hex) {
      memset(g_gj_def[slot], 0, 32);
      int len = (int)strlen(hex);
      if (len > 64) len = 64;
      for (int i = 0; i < len; i++) {
        char hc = hex[i];
        int v = (hc >= '0' && hc <= '9') ? (hc - '0')
              : (hc >= 'a' && hc <= 'f') ? (hc - 'a' + 10)
              : (hc >= 'A' && hc <= 'F') ? (hc - 'A' + 10) : 0;
        if (i & 1) g_gj_def[slot][i >> 1] |= (uint8_t)v;
        else       g_gj_def[slot][i >> 1] |= (uint8_t)(v << 4);
      }
    }
  } else if (strcmp(cmd, "DSPR") == 0 && nt >= 4) {
    int id = atoi(tok[1]);
    if (id >= 0 && id < IJ_GJ_MAX_SPR) {
      int x = atoi(tok[2]), y = atoi(tok[3]);
      int slot = (nt >= 5) ? atoi(tok[4]) : (int)g_gj_spr[id].code;
      int sc = (nt >= 6) ? atoi(tok[5]) : (g_gj_spr[id].scale ? (int)g_gj_spr[id].scale : 1);
      if (slot < 0 || slot >= IJ_GJ_MAX_DEF) {
        g_gj_spr[id].active = 0;
      } else {
        g_gj_spr[id].active = 1;
        g_gj_spr[id].is_16col = 1;
        g_gj_spr[id].x = (int16_t)x;
        g_gj_spr[id].y = (int16_t)y;
        g_gj_spr[id].code = (uint16_t)slot;
        g_gj_spr[id].scale = (uint8_t)((sc < 1) ? 1 : (sc > 4 ? 4 : sc));
      }
      g_gj_seq++;
    }
  }

  ij_gj_unlock();
  return 1;
}

int ij_gj_is_active(void) {
  return (g_gj_mode > 0 && g_gj_fb != NULL) ? 1 : 0;
}

int ij_gj_get_mode(void) {
  return g_gj_mode;
}

uint32_t ij_gj_get_dirty_seq(void) {
  return g_gj_seq;
}

uint32_t ij_gj_get_palette_rgb888(int idx) {
  return kGjPalette[idx & 0x0F];
}

int ij_gj_get_spr(int idx, ij_gj_spr_t* out) {
  if (idx < 0 || idx >= IJ_GJ_MAX_SPR || !out) return 0;
  *out = g_gj_spr[idx];
  return out->active ? 1 : 0;
}

const uint8_t* ij_gj_get_def(int slot) {
  if (slot < 0 || slot >= IJ_GJ_MAX_DEF) return NULL;
  return g_gj_def[slot];
}

const uint8_t* ij_gj_get_preset_spr(int idx) {
  if (idx < 0 || idx >= 12) return NULL;
  ensure_presets();
  return g_gj_preset_cache[idx];
}

uint32_t ij_gj_get_ui_seq(void) {
  return g_gj_ui_seq;
}

void ij_gj_get_ui(ij_gj_ui_t* out) {
  if (!out) return;
  ij_gj_lock();
  *out = g_gj_ui;
  ij_gj_unlock();
}

void ij_gj_get_text_colors(int inv, uint32_t* fg_rgb, uint32_t* bg_rgb) {
  uint32_t def_fg = inv ? 0x000000 : 0xFFFFFF;
  uint32_t def_bg = inv ? 0xFFFFFF : 0x000000;
  int8_t fg_i = g_gj_ui.text_fg;
  int8_t bg_i = g_gj_ui.text_bg;
  if (fg_rgb) *fg_rgb = (fg_i >= 0 && fg_i < 16) ? kGjPalette[fg_i] : def_fg;
  if (bg_rgb) *bg_rgb = (bg_i >= 0 && bg_i < 16) ? kGjPalette[bg_i] : def_bg;
}
