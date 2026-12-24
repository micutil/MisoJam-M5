#ifndef __IJ_MICJACK_H__
#define __IJ_MICJACK_H__

#include <stdint.h>
#include <stdbool.h>

void ij_micjack_init(void);
void ij_micjack_loop(void);
void ij_micjack_feed_byte(uint8_t b);
void ij_micjack_start_web_ap(void);
void ij_micjack_get_qr_info(bool* is_ap, char* ap_ssid, int ssid_len, char* url, int url_len);

#ifdef __cplusplus
extern "C" {
#endif
void ij_set_disp_rot(int rot);
int ij_get_disp_rot(void);
int ij_get_screen_w(void);
int ij_get_screen_h(void);
int ij_set_screen_size(int w, int h);
void ij_set_ime_mode(int mode);
int ij_get_ime_mode(void);
void ij_set_font_mode(int mode);
int ij_get_font_mode(void);
void ij_set_ext_lcd_pin_mode(int mode);
int ij_get_ext_lcd_pin_mode(void);
void ij_set_ext_lcd_custom_pins(int sck, int mosi, int dc, int cs, int rst, int bl);
void ij_get_ext_lcd_pins(int* sck, int* mosi, int* dc, int* cs, int* rst);
int ij_get_ext_lcd_bl_pin(void);
void ij_set_touch_pins(int cs, int irq, int miso, int sd_cs);
void ij_get_touch_pins(int* cs, int* irq, int* miso, int* sd_cs);
int ij_touch_read(int* pressed, int* x, int* y, int* cx, int* cy);
void ij_touch_start_cal(void);
#ifdef __cplusplus
}
#endif

#endif
