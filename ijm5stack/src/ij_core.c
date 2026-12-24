static int g_m5_disp_mode = 2;
static int g_m5_disp_rot = -1; // -1 = board default

void ij_set_disp_mode(int mode) {
  if (mode < 0) mode = 0;
  if (mode > 3) mode = 3;
  g_m5_disp_mode = mode;
}

int ij_get_disp_mode(void) {
  return g_m5_disp_mode;
}

void ij_set_disp_rot(int rot) {
  if (rot < 0) {
    g_m5_disp_rot = -1;
    return;
  }
  if (rot == 90) rot = 1;
  else if (rot == 180) rot = 2;
  else if (rot == 270) rot = 3;
  g_m5_disp_rot = rot & 3;
}

int ij_get_disp_rot(void) {
  return g_m5_disp_rot;
}

#define N_FLASH_STORAGE 20
#include "../../IchigoJam_BASIC/main.c"

const uint8_t* ij_get_vram(void) {
  return vram;
}

const uint16_t* ij_get_vram_w(void) {
  return g_vram_w;
}

const uint8_t* ij_get_vram_attr(void) {
  return g_vram_attr;
}

void ij_set_ime_mode(int mode) {
  mj_ime_set_mode(mode);
}

int ij_get_ime_mode(void) {
  return mj_ime_get_mode();
}

void ij_set_font_mode(int mode) {
  mj_ime_set_font(mode);
}

int ij_get_font_mode(void) {
  return mj_ime_get_font();
}

int ij_get_cursor_x(void) {
  return _g.cursorx;
}

int ij_get_cursor_y(void) {
  return _g.cursory;
}

int ij_get_cursor_flg(void) {
  return _g.cursorflg;
}

int ij_get_screen_w(void) {
  return SCREEN_W;
}

int ij_get_screen_h(void) {
  return SCREEN_H;
}

int ij_set_screen_size(int w, int h) {
  if (w <= 0 || h <= 0) {
    g_custom_screen_w = 0;
    g_custom_screen_h = 0;
    video_on();
    screen_clear();
    return 0;
  }
  if (w < 4 || h < 4 || w > 64 || h > 48 || (w * h) > SIZE_RAM_VRAM) {
    return -1;
  }
  g_custom_screen_w = w;
  g_custom_screen_h = h;
  video_on();
  screen_clear();
  return 0;
}

int ij_get_screen_invert(void) {
  return _g.screen_invert;
}
const uint8_t* ij_get_font_rom(void) {
  return CHAR_PATTERN;
}
const uint8_t* ij_get_pcg_ram(void) {
  return screen_pcg;
}
int ij_get_pcg_start(void) {
  return 256 - SIZE_PCG;
}
