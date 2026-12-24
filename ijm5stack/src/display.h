#ifndef __DISPLAY_H__
#define __DISPLAY_H__

static int g_custom_screen_w = 0;
static int g_custom_screen_h = 0;

void video_on(void) {
  int big = _g.screen_big;
  if (big < 0) big = 0;
  if (big > 2) big = 2; // 0:32x24, 1:16x12 (VIDEO 3), 2:8x6 (VIDEO 5)
  int base_w = (g_custom_screen_w > 0) ? g_custom_screen_w : 20;
  int base_h = (g_custom_screen_h > 0) ? g_custom_screen_h : 15;
  int sw = base_w >> big;
  int sh = base_h >> big;
  if (sw < 1) sw = 1;
  if (sh < 1) sh = 1;
  SCREEN_W = sw;
  SCREEN_H = sh;
}

INLINE void video_off(int clkdiv) {
  (void)clkdiv;
}

INLINE int video_active(void) {
  return 0;
}

INLINE void IJB_lcd(uint mode) {
  (void)mode;
}

INLINE void video_waitSync(uint n) {
  (void)n;
}

#endif
