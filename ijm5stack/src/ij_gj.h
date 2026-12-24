#ifndef __IJ_GJ_H__
#define __IJ_GJ_H__

#include <stdint.h>
#include <stdbool.h>

#define IJ_GJ_W 256
#define IJ_GJ_H 192
#define IJ_GJ_MAX_SPR 16
#define IJ_GJ_MAX_DEF 8

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  uint8_t active;
  uint8_t is_16col; // 0: font/PCG mono, 1: 16-color user def, 2: 16-color built-in preset
  int16_t x;
  int16_t y;
  uint16_t code;    // char code (0..255) or def slot (0..7)
  uint8_t col;      // 0..15 (for mono font/PCG)
  uint8_t scale;    // 1..4
} ij_gj_spr_t;

// Initialize GJ settings from NVS (Preferences)
void ij_gj_init(void);

// Execute a GJ (or PC alias) command line (after "GJ " or "PC ").
// Returns 1 if recognized/handled, 0 otherwise.
int ij_gj_cmd(const char* args);

typedef struct {
  int src_x0;
  int src_y0;
  int src_w;
  int src_h;
  int dst_x;
  int dst_y;
  int dst_w;
  int dst_h;
  float scale;
  uint8_t use_integer_zoom;
  int zoom;
} ij_screen_layout_t;

// UI / Theme / Border / Virtual Pad state
typedef struct {
  int8_t text_fg;      // -1: default, 0..15: palette
  int8_t text_bg;      // -1: default, 0..15: palette
  int32_t border_rgb;  // -1: default, 0..0xFFFFFF: RGB888
  uint8_t skin_id;     // 0: none, 1..9: built-in handheld/monitor skins
  uint8_t vled_mode;   // 0: off, 1: auto (margin/virtual), 2: force on
  uint8_t pad_mode;    // 0: off, 1: side 4+2, 2: side 3+3, 3: bottom GB, 4: bottom KBD, 5: bottom CALC, 6: bottom PS/4BTN
  uint8_t zoom_mode;   // 0: auto, 1..4: fixed integer zoom
  uint8_t pos_align_x; // 0: center, 1: left, 2: right
  uint8_t pos_align_y; // 0: center, 1: top, 2: bottom
  int16_t pos_off_x;   // pixel offset X
  int16_t pos_off_y;   // pixel offset Y
  int16_t margin_top;
  int16_t margin_right;
  int16_t margin_bottom;
  int16_t margin_left;
  int16_t gap_top;
  int16_t gap_right;
  int16_t gap_bottom;
  int16_t gap_left;
  char bgimg_path[64]; // SPIFFS image path or ""
  char title[36];      // Top-center title string or ""
  uint8_t pad_keys[8]; // 0:UP, 1:DOWN, 2:LEFT, 3:RIGHT, 4:A/O, 5:B/X, 6:Sq/X, 7:Tri/Y
  char pad_labels[8][6];
} ij_gj_ui_t;

uint32_t ij_gj_get_ui_seq(void);
void ij_gj_get_ui(ij_gj_ui_t* out);
void ij_gj_get_text_colors(int inv, uint32_t* fg_rgb, uint32_t* bg_rgb);

// Query state for display renderer (called from loopTask)
int ij_gj_is_active(void);
int ij_gj_get_mode(void); // 0=off, 1=gfx+text overlay, 2=gfx only
uint32_t ij_gj_get_dirty_seq(void);
uint32_t ij_gj_get_palette_rgb888(int idx);
uint8_t ij_gj_get_pixel(int x, int y);
int ij_gj_get_spr(int idx, ij_gj_spr_t* out);
const uint8_t* ij_gj_get_def(int slot); // 8x8 4-bit (32 bytes) or NULL
const uint8_t* ij_gj_get_preset_spr(int idx); // 8x8 4-bit built-in preset (32 bytes) or NULL

// Thread-safe lock for loopTask reading fb/spr while ij_task may write
void ij_gj_lock(void);
void ij_gj_unlock(void);

#ifdef __cplusplus
}
#endif

#endif
