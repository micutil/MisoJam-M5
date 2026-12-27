#include <Arduino.h>
#include <SPIFFS.h>
#if defined(CONFIG_BT_ENABLED) && defined(CONFIG_IDF_TARGET_ESP32)
#include <esp_bt.h>
#endif
#include "src/board_config.h"
#include "src/ij_micjack.h"
#include "src/ij_gj.h"

#if IJ_IS_CARDPUTER
#include <M5Cardputer.h>
#elif IJ_HAS_LCD || defined(IJ_USE_M5_SPEAKER)
#include <M5Unified.h>
#endif

#if IJ_EXT_ILI9341
#ifndef IJ_ILI_SCK
#error "External ILI9341 is not supported on this board (insufficient free GPIO pins)."
#endif
#include <M5GFX.h>
#include <Preferences.h>
#include <lgfx/v1/panel/Panel_LCD.hpp>
#include <lgfx/v1/panel/Panel_ST7789.hpp>

class Touch_XPT2046_IJ : public lgfx::ITouch {
public:
  Touch_XPT2046_IJ(void) { _cfg.freq = 1000000; }
  bool init(void) override {
    if (_cfg.pin_cs < 0) return false;
    pinMode(_cfg.pin_cs, OUTPUT);
    digitalWrite(_cfg.pin_cs, HIGH);
    if (_cfg.pin_int >= 0) pinMode(_cfg.pin_int, INPUT_PULLUP);
    _inited = true;
    return true;
  }
  void wakeup(void) override {}
  void sleep(void) override {}
  uint_fast8_t getTouchRaw(lgfx::touch_point_t* tp, uint_fast8_t count) override {
    if (!_inited || !tp || count == 0) return 0;
    lgfx::spi::beginTransaction(_cfg.spi_host, _cfg.freq, 0);
    digitalWrite(_cfg.pin_cs, LOW);
    auto read12 = [&](uint8_t cmd) -> int {
      uint8_t rx[2] = {0, 0};
      lgfx::spi::writeBytes(_cfg.spi_host, &cmd, 1);
      lgfx::spi::readBytes(_cfg.spi_host, rx, 2);
      return (((int)((rx[0] << 8) | rx[1])) >> 3) & 0x0FFF;
    };
    int z1 = read12(0xB1);
    int z2 = read12(0xC1);
    int z = z1 + 4095 - z2;
    int rx = 0, ry = 0;
    if (z >= 250) {
      read12(0xD1); // dummy
      int x0 = read12(0xD1), x1 = read12(0xD1), x2 = read12(0xD0);
      int y0 = read12(0x91), y1 = read12(0x91), y2 = read12(0x90);
      rx = (x0 + x1 + x2) / 3;
      ry = (y0 + y1 + y2) / 3;
    } else {
      read12(0x90); // re-enable PENIRQ
    }
    digitalWrite(_cfg.pin_cs, HIGH);
    lgfx::spi::endTransaction(_cfg.spi_host);
    if (z < 250) return 0;
    tp[0].x = (int16_t)rx;
    tp[0].y = (int16_t)ry;
    tp[0].size = 1;
    tp[0].id = 0;
    return 1;
  }
};

class Panel_ILI9341_IJ : public lgfx::Panel_LCD {
public:
  Panel_ILI9341_IJ(void) {
    _cfg.memory_width  = _cfg.panel_width  = 240;
    _cfg.memory_height = _cfg.panel_height = 320;
  }
protected:
  const uint8_t* getInitCommands(uint8_t listno) const override {
    static constexpr uint8_t list0[] = {
      0xEF, 3, 0x03, 0x80, 0x02,
      0xCF, 3, 0x00, 0xC1, 0x30,
      0xED, 4, 0x64, 0x03, 0x12, 0x81,
      0xE8, 3, 0x85, 0x00, 0x78,
      0xCB, 5, 0x39, 0x2C, 0x00, 0x34, 0x02,
      0xF7, 1, 0x20,
      0xEA, 2, 0x00, 0x00,
      0xC0, 1, 0x23,
      0xC1, 1, 0x10,
      0xC5, 2, 0x3E, 0x28,
      0xC7, 1, 0x86,
      0x3A, 1, 0x55,
      0xB1, 2, 0x00, 0x18,
      0xB6, 3, 0x08, 0x82, 0x27,
      0xF2, 1, 0x00,
      0x26, 1, 0x01,
      0xE0, 15, 0x0F,0x31,0x2B,0x0C,0x0E,0x08,0x4E,0xF1,0x37,0x07,0x10,0x03,0x0E,0x09,0x00,
      0xE1, 15, 0x00,0x0E,0x14,0x03,0x11,0x07,0x31,0xC1,0x48,0x08,0x0F,0x0C,0x31,0x36,0x0F,
      0x11, 0 + 0x80, 120,
      0x29, 0,
      0xFF, 0xFF
    };
    return (listno == 0) ? list0 : nullptr;
  }
  uint8_t getMadCtl(uint8_t r) const override {
    static constexpr uint8_t madctl_table[] = {
      MAD_MX | MAD_MH,
      MAD_MV | MAD_MX | MAD_MY | MAD_MH | MAD_ML,
      MAD_MY | MAD_ML,
      MAD_MV,
      0,
      MAD_MV | MAD_MX | MAD_MH,
      MAD_MX | MAD_MH | MAD_MY | MAD_ML,
      MAD_MV | MAD_MY | MAD_ML,
    };
    return madctl_table[r & 7];
  }
};

class Panel_ST7796_IJ : public lgfx::Panel_LCD {
public:
  Panel_ST7796_IJ(void) {
    _cfg.memory_width  = _cfg.panel_width  = 320;
    _cfg.memory_height = _cfg.panel_height = 480;
  }
protected:
  const uint8_t* getInitCommands(uint8_t listno) const override {
    static constexpr uint8_t list0[] = {
      0xF0, 1, 0xC3,
      0xF0, 1, 0x96,
      0x36, 1, 0x48,
      0x3A, 1, 0x55,
      0xB4, 1, 0x01,
      0xB6, 3, 0x80, 0x02, 0x3B,
      0xE8, 8, 0x40, 0x8A, 0x00, 0x00, 0x29, 0x19, 0xA5, 0x33,
      0xC1, 1, 0x06,
      0xC2, 1, 0xA7,
      0xC5, 1, 0x18,
      0xE0, 14, 0xF0,0x09,0x0B,0x06,0x04,0x15,0x2F,0x54,0x42,0x3C,0x17,0x14,0x18,0x1B,
      0xE1, 14, 0xE0,0x09,0x0B,0x06,0x04,0x03,0x2B,0x43,0x42,0x3B,0x16,0x14,0x17,0x1B,
      0xF0, 1, 0x3C,
      0xF0, 1, 0x69,
      0x11, 0 + 0x80, 120,
      0x29, 0,
      0xFF, 0xFF
    };
    return (listno == 0) ? list0 : nullptr;
  }
  uint8_t getMadCtl(uint8_t r) const override {
    static constexpr uint8_t madctl_table[] = {
      MAD_MX | MAD_MH,
      MAD_MV | MAD_MX | MAD_MY | MAD_MH | MAD_ML,
      MAD_MY | MAD_ML,
      MAD_MV,
      0,
      MAD_MV | MAD_MX | MAD_MH,
      MAD_MX | MAD_MH | MAD_MY | MAD_ML,
      MAD_MV | MAD_MY | MAD_ML,
    };
    return madctl_table[r & 7];
  }
};

class Panel_ILI9488_IJ : public lgfx::Panel_LCD {
public:
  Panel_ILI9488_IJ(void) {
    _cfg.memory_width  = _cfg.panel_width  = 320;
    _cfg.memory_height = _cfg.panel_height = 480;
  }
  void setColorDepth_impl(lgfx::color_depth_t depth) override {
    (void)depth;
    _write_depth = lgfx::color_depth_t::rgb666_3Byte;
    _read_depth  = lgfx::color_depth_t::rgb666_3Byte;
  }
protected:
  const uint8_t* getInitCommands(uint8_t listno) const override {
    static constexpr uint8_t list0[] = {
      0xE0, 15, 0x00,0x03,0x09,0x08,0x16,0x0A,0x3F,0x78,0x4C,0x09,0x0A,0x08,0x16,0x1A,0x0F,
      0xE1, 15, 0x00,0x16,0x19,0x03,0x0F,0x05,0x32,0x45,0x46,0x04,0x0E,0x0D,0x35,0x37,0x0F,
      0xC0, 2, 0x17, 0x15,
      0xC1, 1, 0x41,
      0xC5, 3, 0x00, 0x12, 0x80,
      0x36, 1, 0x48,
      0x3A, 1, 0x66,
      0xB0, 1, 0x00,
      0xB1, 1, 0xA0,
      0xB4, 1, 0x02,
      0xB6, 3, 0x02, 0x02, 0x3B,
      0xB7, 1, 0xC6,
      0xF7, 4, 0xA9, 0x51, 0x2C, 0x82,
      0x11, 0 + 0x80, 120,
      0x29, 0,
      0xFF, 0xFF
    };
    return (listno == 0) ? list0 : nullptr;
  }
};

class LGFX_ExtILI9341 : public lgfx::LGFX_Device {
  lgfx::Panel_LCD* _panel_ptr = nullptr;
  lgfx::Bus_SPI    _bus_instance;
  Touch_XPT2046_IJ* _touch_ptr = nullptr;
public:
  LGFX_ExtILI9341(void) {}
  void setupPanel(uint8_t lcd_type) {
    int pin_sck = -1, pin_mosi = -1, pin_dc = -1, pin_cs = -1, pin_rst = -1;
    ij_get_ext_lcd_pins(&pin_sck, &pin_mosi, &pin_dc, &pin_cs, &pin_rst);
    int t_cs = -1, t_irq = -1, t_miso = -1, t_sd = -1;
    ij_get_touch_pins(&t_cs, &t_irq, &t_miso, &t_sd);
    if (t_sd >= 0) {
      pinMode(t_sd, OUTPUT);
      digitalWrite(t_sd, HIGH);
    }
    if (lcd_type == 1 || lcd_type == 5) _panel_ptr = new Panel_ST7796_IJ();
    else if (lcd_type == 2) _panel_ptr = new Panel_ILI9488_IJ();
    else if (lcd_type == 3 || lcd_type == 4) _panel_ptr = new lgfx::Panel_ST7789();
    else _panel_ptr = new Panel_ILI9341_IJ();
    {
      auto cfg = _bus_instance.config();
#if defined(CONFIG_IDF_TARGET_ESP32)
      cfg.spi_host = SPI3_HOST;
#else
      cfg.spi_host = SPI2_HOST;
#endif
      cfg.spi_mode = 0;
      cfg.freq_write = 27000000;
      cfg.freq_read  = 16000000;
      cfg.spi_3wire  = false;
      cfg.use_lock   = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = pin_sck;
      cfg.pin_mosi = pin_mosi;
      cfg.pin_miso = (t_cs >= 0 && t_miso >= 0) ? t_miso : -1;
      cfg.pin_dc   = pin_dc;
      _bus_instance.config(cfg);
      _panel_ptr->setBus(&_bus_instance);
    }
    {
      auto cfg = _panel_ptr->config();
      cfg.pin_cs   = pin_cs;
      cfg.pin_rst  = pin_rst;
      cfg.pin_busy = -1;
      if (lcd_type == 1 || lcd_type == 2 || lcd_type == 5) {
        cfg.panel_width  = 320;
        cfg.panel_height = 480;
        cfg.memory_width  = 320;
        cfg.memory_height = 480;
      } else {
        cfg.panel_width  = 240;
        cfg.panel_height = 320;
        cfg.memory_width  = 240;
        cfg.memory_height = 320;
      }
      cfg.offset_x = 0;
      cfg.offset_y = 0;
      cfg.offset_rotation = 0;
      cfg.readable = false;
      cfg.invert   = (lcd_type == 4 || lcd_type == 5);
      cfg.rgb_order = false;
      cfg.dlen_16bit = false;
      cfg.bus_shared = (t_cs >= 0);
      _panel_ptr->config(cfg);
    }
    if (t_cs >= 0) {
      _touch_ptr = new Touch_XPT2046_IJ();
      auto tcfg = _touch_ptr->config();
#if defined(CONFIG_IDF_TARGET_ESP32)
      tcfg.spi_host = SPI3_HOST;
#else
      tcfg.spi_host = SPI2_HOST;
#endif
      tcfg.freq = 1000000;
      tcfg.pin_sclk = pin_sck;
      tcfg.pin_mosi = pin_mosi;
      tcfg.pin_miso = t_miso;
      tcfg.pin_cs   = t_cs;
      tcfg.pin_int  = t_irq;
      tcfg.bus_shared = true;
      tcfg.x_min = 3800;
      tcfg.x_max = 300;
      tcfg.y_min = 300;
      tcfg.y_max = 3800;
      tcfg.offset_rotation = 0;
      _touch_ptr->config(tcfg);
      _panel_ptr->setTouch(_touch_ptr);
    }
    setPanel(_panel_ptr);
  }
};
static LGFX_ExtILI9341 g_ext_lcd;
#define IJ_DISPLAY g_ext_lcd
#elif IJ_HAS_LCD
#define IJ_DISPLAY M5.Display
#endif

#if IJ_USE_DISPLAY
static M5Canvas g_canvas(&IJ_DISPLAY);
static uint8_t g_prev_vram[32 * 24];
static uint16_t g_prev_vram_w[32 * 24];
static uint8_t g_prev_vram_attr[32 * 24];
static uint8_t g_prev_pcg[32 * 8];
static int g_prev_cx = -1;
static int g_prev_cy = -1;
static int g_prev_sw = -1;
static int g_prev_sh = -1;
static int g_prev_inv = -1;
static int g_prev_disp_mode = -1;
static int g_prev_disp_rot = -1;
static int g_prev_ime_mode = -1;
static int g_prev_font_mode = -1;
static int g_view_x = 0;
static int g_view_y = 0;
static int g_disp_dx = 0;
static int g_disp_dy = 0;
static int g_disp_dw = 256;
static int g_disp_dh = 192;
static float g_disp_scale = 1.0f;
static bool g_force_ui_redraw = false;
static bool g_prev_blink = false;
static uint32_t g_prev_led = 0xFFFFFFFF;
static int g_qr_mode = 0; // 0=normal, 1=Wi-Fi QR, 2=WebKbd URL QR
static bool g_qr_dirty = false;
static uint32_t g_prev_gj_seq = 0;
static bool g_prev_gj_active = false;
static uint32_t g_prev_gj_ui_seq = 0;
static uint32_t g_prev_fg_rgb = 0xFFFFFFFF;
static uint32_t g_prev_bg_rgb = 0xFFFFFFFF;

#include "src/ij_vpad_ui.h"
#include "src/ij_skins.h"
#include "src/mj_jp_font.h"

static void compute_screen_layout(int w, int h, int cw, int ch_px, int sw, int cx, int cy,
                                  int disp_mode, const ij_gj_ui_t& ui, ij_screen_layout_t* out) {
  int mx_l = ui.margin_left;
  int mx_r = ui.margin_right;
  int my_t = ui.margin_top;
  int my_b = ui.margin_bottom;
  if (my_b == 0 && ui.pad_mode >= 3 && h > w) {
    int reserve = (h * 38) / 100;
    if (reserve < 120) reserve = 120;
    if (h - my_t - reserve >= 120) my_b = reserve;
  }
  int area_x = mx_l;
  int area_y = my_t;
  int area_w = w - mx_l - mx_r;
  int area_h = h - my_t - my_b;
  if (area_w < 64) { area_x = 0; area_w = w; }
  if (area_h < 64) { area_y = 0; area_h = h; }

  auto calc_aligned_pos = [&](int zw, int zh, int* ox, int* oy) {
    int base_x = area_x + (area_w - zw) / 2;
    if (ui.pos_align_x == 1) base_x = area_x;
    else if (ui.pos_align_x == 2) base_x = area_x + area_w - zw;
    int base_y = area_y + (area_h - zh) / 2;
    if (ui.pos_align_y == 1) base_y = area_y;
    else if (ui.pos_align_y == 2) base_y = area_y + area_h - zh;
    else if (ui.pad_mode >= 3 && h > w && ui.pos_off_y == 0 && my_t == 0) {
      base_y = (ui.title[0] != '\0') ? 14 : 6;
    }
    *ox = base_x + ui.pos_off_x;
    *oy = base_y + ui.pos_off_y;
  };

  out->src_x0 = 0;
  out->src_y0 = 0;
  out->src_w = cw;
  out->src_h = ch_px;

  if (ui.zoom_mode > 0 || disp_mode >= 2) {
    int zoom = 1;
    if (ui.zoom_mode > 0) {
      zoom = ui.zoom_mode;
    } else {
      int min_zoom = (disp_mode == 3) ? 2 : 1;
      int zx = area_w / cw;
      int zy = area_h / ch_px;
      zoom = (zx < zy) ? zx : zy;
      if (zoom < min_zoom) zoom = min_zoom;
    }
    int zw = cw * zoom;
    int zh = ch_px * zoom;
    out->use_integer_zoom = 1;
    out->zoom = zoom;
    out->scale = (zoom > 0) ? (float)zoom : 1.0f;
    if (area_w >= zw && area_h >= zh) {
      out->dst_w = zw;
      out->dst_h = zh;
      calc_aligned_pos(zw, zh, &out->dst_x, &out->dst_y);
    } else {
      int vw_src = area_w / zoom;
      if (vw_src < 8) vw_src = 8;
      if (vw_src > cw) vw_src = cw;
      int vh_src = area_h / zoom;
      if (vh_src < 8) vh_src = 8;
      if (vh_src > ch_px) vh_src = ch_px;
      int vw = vw_src * zoom;
      int vh = vh_src * zoom;
      int cur_px = cx * 16;
      int cur_py = cy * 16;
      if (cur_px < g_view_x) g_view_x = cur_px;
      if (cur_px + 16 > g_view_x + vw_src) g_view_x = cur_px + 16 - vw_src;
      if (cur_py < g_view_y) g_view_y = cur_py;
      if (cur_py + 16 > g_view_y + vh_src) g_view_y = cur_py + 16 - vh_src;
      if (g_view_x < 0) g_view_x = 0;
      if (g_view_y < 0) g_view_y = 0;
      if (g_view_x > cw - vw_src) g_view_x = cw - vw_src;
      if (g_view_y > ch_px - vh_src) g_view_y = ch_px - vh_src;
      out->src_x0 = g_view_x;
      out->src_y0 = g_view_y;
      out->src_w = vw_src;
      out->src_h = vh_src;
      out->dst_w = vw;
      out->dst_h = vh;
      calc_aligned_pos(vw, vh, &out->dst_x, &out->dst_y);
    }
  } else {
    out->use_integer_zoom = 0;
    out->zoom = 1;
    if (area_w >= cw && area_h >= ch_px && sw == 32 && !(area_w >= 400 && area_h >= 280)) {
      out->dst_w = cw;
      out->dst_h = ch_px;
      out->scale = 1.0f;
      calc_aligned_pos(cw, ch_px, &out->dst_x, &out->dst_y);
    } else {
      float sx = (float)area_w / (float)cw;
      float sy = (float)area_h / (float)ch_px;
      float scale = (sx < sy) ? sx : sy;
      int dw = (int)(cw * scale);
      int dh = (int)(ch_px * scale);
      if (dw < 1) dw = 1;
      if (dh < 1) dh = 1;
      out->dst_w = dw;
      out->dst_h = dh;
      out->scale = scale;
      calc_aligned_pos(dw, dh, &out->dst_x, &out->dst_y);
    }
  }
}

static void draw_outer_ui(int w, int h, int dst_x, int dst_y, int dst_w, int dst_h, int inv, const ij_gj_ui_t& ui) {
  uint32_t b888 = (ui.border_rgb >= 0) ? (uint32_t)ui.border_rgb : ij_skin_default_bg(ui.skin_id, inv);
  uint16_t b565 = IJ_DISPLAY.color565((b888 >> 16) & 0xFF, (b888 >> 8) & 0xFF, b888 & 0xFF);
  IJ_DISPLAY.fillScreen(b565);

  if (ui.bgimg_path[0] != '\0' && SPIFFS.begin(true) && SPIFFS.exists(ui.bgimg_path)) {
    String p(ui.bgimg_path);
    p.toLowerCase();
    if (p.endsWith(".png")) IJ_DISPLAY.drawPngFile(SPIFFS, ui.bgimg_path, 0, 0);
    else if (p.endsWith(".jpg") || p.endsWith(".jpeg")) IJ_DISPLAY.drawJpgFile(SPIFFS, ui.bgimg_path, 0, 0);
    else if (p.endsWith(".bmp")) IJ_DISPLAY.drawBmpFile(SPIFFS, ui.bgimg_path, 0, 0);
  }

  if (ui.skin_id > 0) {
    ij_skin_draw(w, h, dst_x, dst_y, dst_w, dst_h, ui.skin_id, b565);
  }

  if (ui.title[0] != '\0' && dst_y >= 12) {
    uint16_t tcol = (b888 == 0xFFFFFF) ? TFT_BLACK : TFT_WHITE;
    IJ_DISPLAY.setTextColor(tcol, b565);
    IJ_DISPLAY.setFont(&fonts::Font0);
    IJ_DISPLAY.setTextSize(1);
    int ty = (dst_y - 8) / 2;
    if (ty < 2) ty = 2;
    IJ_DISPLAY.drawCenterString(ui.title, w / 2, ty);
  }

  if (ui.pad_mode > 0) {
    ij_vpad_draw(w, h, dst_x, dst_y, dst_w, dst_h, ui);
  }
}
#endif

static bool g_btn_prev = false;
static uint32_t g_btn_down_ms = 0;
static bool g_btn_long_handled = false;

static volatile int g_touch_down = 0;
static volatile int g_touch_x = 0;
static volatile int g_touch_y = 0;
static volatile int g_touch_cx = 0;
static volatile int g_touch_cy = 0;
static volatile bool g_touch_cal_req = false;

extern "C" void ij_touch_start_cal(void) {
  g_touch_cal_req = true;
}

extern "C" int ij_touch_read(int* pressed, int* x, int* y, int* cx, int* cy) {
  int d = g_touch_down;
  if (pressed) *pressed = d;
  if (x) *x = d ? g_touch_x : 0;
  if (y) *y = d ? g_touch_y : 0;
  if (cx) *cx = d ? g_touch_cx : 0;
  if (cy) *cy = d ? g_touch_cy : 0;
  return d;
}

extern "C" {
  void ichigojam_main(void);
  void ij_led_set(int st);
  void ij_push_key(unsigned char ch);
  int ij_btn_get(void);
  int ij_btn_physical_get(void);
  void ij_set_boot_btn(int pressed);
  void ij_set_virtual_btn(int pressed);
  void ij_cardkb_loop(void);
  const uint8_t* ij_get_vram(void);
  const uint16_t* ij_get_vram_w(void);
  const uint8_t* ij_get_vram_attr(void);
  int ij_get_cursor_x(void);
  int ij_get_cursor_y(void);
  int ij_get_cursor_flg(void);
  int ij_get_screen_w(void);
  int ij_get_screen_h(void);
  int ij_get_screen_invert(void);
  int ij_get_disp_mode(void);
  int ij_get_disp_rot(void);
  int ij_get_ime_mode(void);
  int ij_get_font_mode(void);
  const uint8_t* ij_get_font_rom(void);
  const uint8_t* ij_get_pcg_ram(void);
  int ij_get_pcg_start(void);
  uint32_t ij_get_virtual_led_rgb(void);
  int ij_sound_get_vol(void);

  static SemaphoreHandle_t g_ij_spi_mtx = NULL;
  void ij_spi_lock(void) {
    if (!g_ij_spi_mtx) g_ij_spi_mtx = xSemaphoreCreateMutex();
    if (g_ij_spi_mtx) xSemaphoreTake(g_ij_spi_mtx, portMAX_DELAY);
  }
  void ij_spi_unlock(void) {
    if (g_ij_spi_mtx) xSemaphoreGive(g_ij_spi_mtx);
  }
}

static void ij_task(void* arg) {
  (void)arg;
  while (!Serial && millis() < 5000) {
    delay(10);
  }
  delay(200);
  Serial.printf("\n[IJM5Stack %s Boot]\r\n", IJ_BOARD_NAME);
#if IJ_HAS_LCD || defined(IJ_USE_M5_SPEAKER)
  Serial.printf("[M5] board=%d pmic=%d spk=%d vol=%d\r\n",
                (int)M5.getBoard(), (int)M5.Power.getType(),
                (int)M5.Speaker.isEnabled(), (int)M5.Speaker.getVolume());
#endif
  ichigojam_main();
  vTaskDelete(NULL);
}

void setup() {
#if defined(CONFIG_BT_ENABLED) && defined(CONFIG_IDF_TARGET_ESP32)
  esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT);
#endif
#if IJ_IS_CARDPUTER
  auto cfg = M5.config();
#ifdef IJ_BOARD_CARDPUTER_ADV
  cfg.fallback_board = m5::board_t::board_M5CardputerADV;
#else
  cfg.fallback_board = m5::board_t::board_M5Cardputer;
#endif
  M5Cardputer.begin(cfg, true);
  ij_sound_get_vol();
#elif IJ_HAS_LCD || defined(IJ_USE_M5_SPEAKER)
  auto cfg = M5.config();
#ifdef ARDUINO_m5stack_atoms3
  cfg.fallback_board = m5::board_t::board_M5AtomS3;
#endif
#if defined(IJ_BOARD_STICKC) || defined(ARDUINO_m5stack_stickc)
  cfg.fallback_board = m5::board_t::board_M5StickC;
#endif
#if defined(IJ_BOARD_STICKC_PLUS2) || defined(ARDUINO_m5stack_stickc_plus2)
  cfg.fallback_board = m5::board_t::board_M5StickCPlus2;
#endif
#ifdef IJ_BOARD_STICK_S3
  cfg.fallback_board = m5::board_t::board_M5StickS3;
#endif
#if defined(IJ_BOARD_CORE2) || defined(ARDUINO_m5stack_core2)
  cfg.fallback_board = m5::board_t::board_M5StackCore2;
#endif
#if defined(IJ_BOARD_CORES3) || defined(ARDUINO_m5stack_cores3)
  cfg.fallback_board = m5::board_t::board_M5StackCoreS3;
#endif
#ifdef IJ_BOARD_ATOM_ECHO
  cfg.fallback_board = m5::board_t::board_M5AtomEcho;
#endif
#ifdef ARDUINO_m5stack_core
  cfg.internal_spk = false; // Use direct LEDC PWM on GPIO 25 for crisp IchigoJam tone/MML
#endif
  M5.begin(cfg);
#ifdef IJ_BOARD_ATOM_ECHO
  // M5Unified auto-detects Atom Lite (128) for Atom Echo and skips fallback_board,
  // leaving M5.Speaker unconfigured. Apply Atom Echo's internal I2S speaker config directly.
  if (!M5.Speaker.isEnabled()) {
    auto spk_cfg = M5.Speaker.config();
    spk_cfg.pin_bck = GPIO_NUM_19;
    spk_cfg.pin_ws = GPIO_NUM_33;
    spk_cfg.pin_data_out = GPIO_NUM_22;
    spk_cfg.magnification = 12;
    M5.Speaker.config(spk_cfg);
    M5.Speaker.begin();
  }
#endif
#endif
#if IJ_EXT_ILI9341
  {
    Preferences p;
    uint8_t lcd_type = 0;
    uint8_t lcd_pin_mode = 0;
    String lcd_pins_str;
    String touch_pins_str;
    if (p.begin("micjack", true)) {
      lcd_type = p.getUChar("ext_lcd", 0);
      lcd_pin_mode = p.getUChar("ext_lcd_pin", 0);
      // Check isKey() to avoid noisy ESP32 Preferences NOT_FOUND serial logs.
      if (p.isKey("ext_lcd_pins")) lcd_pins_str = p.getString("ext_lcd_pins", "");
      if (p.isKey("touch_pins")) touch_pins_str = p.getString("touch_pins", "");
      p.end();
    }
    if (lcd_pin_mode == 2 && lcd_pins_str.length() > 0) {
      int ps = -1, pm = -1, pd = -1, pc = -1, pr = -1, pb = -1;
      if (sscanf(lcd_pins_str.c_str(), "%d,%d,%d,%d,%d,%d", &ps, &pm, &pd, &pc, &pr, &pb) >= 5) {
        ij_set_ext_lcd_custom_pins(ps, pm, pd, pc, pr, pb);
      } else {
        ij_set_ext_lcd_pin_mode(0);
      }
    } else {
      ij_set_ext_lcd_pin_mode(lcd_pin_mode);
    }
    if (touch_pins_str.length() > 0) {
      int tcs = -1, tirq = -1, tmiso = -1, tsd = -1;
      if (sscanf(touch_pins_str.c_str(), "%d,%d,%d,%d", &tcs, &tirq, &tmiso, &tsd) >= 1 && tcs >= 0) {
        ij_set_touch_pins(tcs, tirq, tmiso, tsd);
      }
    }
    g_ext_lcd.setupPanel(lcd_type);
    int dsck = -1, dmosi = -1, ddc = -1, dcs = -1, drst = -1;
    ij_get_ext_lcd_pins(&dsck, &dmosi, &ddc, &dcs, &drst);
    Serial.printf("[EXTLCD] type=%d sck=%d mosi=%d dc=%d cs=%d rst=%d\r\n",
                  (int)lcd_type, dsck, dmosi, ddc, dcs, drst);
  }
  bool lcd_ok = g_ext_lcd.init();
  Serial.printf("[EXTLCD] init=%d w=%d h=%d\r\n", lcd_ok ? 1 : 0, (int)g_ext_lcd.width(), (int)g_ext_lcd.height());
  {
    Preferences p;
    uint16_t cal[8];
    if (p.begin("micjack", true)) {
      if (false && p.isKey("touch_cal") && p.getBytes("touch_cal", cal, sizeof(cal)) == sizeof(cal)) {
        g_ext_lcd.setTouchCalibrate(cal);
      }
      p.end();
    }
  }
  {
    int pin_bl = ij_get_ext_lcd_bl_pin();
    if (pin_bl >= 0) {
      pinMode(pin_bl, OUTPUT);
      digitalWrite(pin_bl, HIGH);
    }
  }
#endif
#if IJ_USE_DISPLAY
#if IJ_EXT_ILI9341
  IJ_DISPLAY.setRotation(1);
#else
  IJ_DISPLAY.setRotation(IJ_LCD_ROTATION);
  IJ_DISPLAY.setBrightness(200);
#endif
  IJ_DISPLAY.fillScreen(TFT_BLACK);
  g_canvas.setColorDepth(1);
  g_canvas.createSprite(320, 240);
  g_canvas.setPaletteColor(0, TFT_BLACK);
  g_canvas.setPaletteColor(1, TFT_WHITE);
  g_canvas.setFont(&fonts::Font0);
  g_canvas.setTextSize(1);
#endif
  if (IJ_BTN_PIN >= 0) {
    pinMode(IJ_BTN_PIN, IJ_BTN_PULLUP ? INPUT_PULLUP : INPUT);
  }
#if IJ_IS_CARDPUTER
  M5Cardputer.update();
#elif IJ_HAS_LCD || defined(IJ_USE_M5_SPEAKER)
  delay(30);
  M5.update();
#endif
  {
    bool boot_btn = (ij_btn_get() != 0);
    ij_set_boot_btn(boot_btn ? 1 : 0);
    if (boot_btn) {
      // Suppress 1.5s QR long-press until button is released after boot
      g_btn_prev = true;
      g_btn_long_handled = true;
    }
  }
  ij_led_set(0);
  ij_gj_init();
  ij_micjack_init();
  Serial.begin(115200);
  delay(500);
  xTaskCreate(ij_task, "ij_task", 16384, NULL, 1, NULL);
}

#if IJ_USE_DISPLAY
static void draw_qr_screen(int mode) {
  bool is_ap = true;
  char ssid[48] = {0};
  char url[64] = {0};
  ij_micjack_get_qr_info(&is_ap, ssid, sizeof(ssid), url, sizeof(url));

  char qr_data[96] = {0};
  const char* title = "";
  const char* line1 = "";
  const char* line2 = "";
  if (mode == 1) {
    snprintf(qr_data, sizeof(qr_data), "WIFI:T:nopass;S:%s;;", ssid);
    title = "1/2 Wi-Fi AP";
    line1 = ssid;
    line2 = "BTN: Next URL";
  } else {
    snprintf(qr_data, sizeof(qr_data), "%s", url);
    title = is_ap ? "2/2 WebKbd" : "WebKbd URL";
    line1 = url;
    line2 = "micjack.local";
  }

  int w = IJ_DISPLAY.width();
  int h = IJ_DISPLAY.height();
  IJ_DISPLAY.fillScreen(TFT_BLACK);
  IJ_DISPLAY.setTextDatum(top_center);
  IJ_DISPLAY.setFont(&fonts::Font0);
  IJ_DISPLAY.setTextSize((w >= 200 && h >= 200) ? 2 : 1);
  IJ_DISPLAY.setTextColor(TFT_CYAN, TFT_BLACK);
  int header_h = (w >= 200 && h >= 200) ? 22 : 12;
  int footer_h = (w >= 200 && h >= 200) ? 38 : 22;
  IJ_DISPLAY.drawString(title, w / 2, 2);

  int avail_w = w - 12;
  int avail_h = h - header_h - footer_h - 8;
  int qr_size = (avail_w < avail_h) ? avail_w : avail_h;
  if (h < 100) {
    // Compact landscape (e.g. M5StickC 160x80): fit QR cleanly without clipping
    header_h = 10;
    qr_size = h - header_h - 6;
    if (qr_size > 60) qr_size = 60;
    int qx = 4;
    int qy = header_h + (h - header_h - qr_size) / 2;
    IJ_DISPLAY.fillRect(qx - 2, qy - 2, qr_size + 4, qr_size + 4, TFT_WHITE);
    uint8_t ver = (strlen(qr_data) > 48) ? 4 : 3;
    IJ_DISPLAY.qrcode(qr_data, qx, qy, qr_size, ver);
    IJ_DISPLAY.setTextDatum(top_left);
    IJ_DISPLAY.setTextSize(1);
    int tx = qx + qr_size + 6;
    IJ_DISPLAY.setTextColor(TFT_WHITE, TFT_BLACK);
    IJ_DISPLAY.drawString(line1, tx, qy + 4);
    IJ_DISPLAY.setTextColor(TFT_YELLOW, TFT_BLACK);
    IJ_DISPLAY.drawString(line2, tx, qy + 18);
    return;
  }
  if (qr_size < 58) qr_size = 58;
  int qx = (w - qr_size) / 2;
  int qy = header_h + (avail_h - qr_size) / 2;
  if (qy < header_h + 2) qy = header_h + 2;

  IJ_DISPLAY.fillRect(qx - 4, qy - 4, qr_size + 8, qr_size + 8, TFT_WHITE);
  uint8_t ver = (strlen(qr_data) > 48) ? 4 : 3;
  IJ_DISPLAY.qrcode(qr_data, qx, qy, qr_size, ver);

  IJ_DISPLAY.setTextSize(1);
  IJ_DISPLAY.setTextColor(TFT_WHITE, TFT_BLACK);
  int fy = qy + qr_size + 6;
  if (fy + 8 <= h) IJ_DISPLAY.drawString(line1, w / 2, fy);
  IJ_DISPLAY.setTextColor(TFT_YELLOW, TFT_BLACK);
  if (fy + 18 <= h) IJ_DISPLAY.drawString(line2, w / 2, fy + 10);
  IJ_DISPLAY.setTextDatum(top_left);
}
#endif

void loop() {
  ij_micjack_loop();
  ij_cardkb_loop();
#if IJ_IS_CARDPUTER
  M5Cardputer.update();
  if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
    Keyboard_Class::KeysState status = M5Cardputer.Keyboard.keysState();
    for (auto c : status.word) {
      if (status.fn) {
        if (c == ';') { ij_push_key(30); continue; }       // Up
        if (c == '.') { ij_push_key(31); continue; }       // Down
        if (c == ',') { ij_push_key(28); continue; }       // Left
        if (c == '/') { ij_push_key(29); continue; }       // Right
        if (c == '`') { ij_push_key(27); continue; }       // ESC
      }
      if (status.ctrl && (c == 'c' || c == 'C')) {
        ij_push_key(27); // ESC / STOP
        continue;
      }
      ij_push_key((unsigned char)c);
    }
    if (status.del) ij_push_key(0x08);
    if (status.enter) ij_push_key('\n');
    if (status.tab) ij_push_key('\t');
  }
#elif IJ_HAS_LCD || defined(IJ_USE_M5_SPEAKER)
  M5.update();
#endif
#if IJ_USE_DISPLAY
#if IJ_EXT_ILI9341
  if (g_touch_cal_req) {
    g_touch_cal_req = false;
    uint16_t cal[8] = {0};
    g_ext_lcd.fillScreen(TFT_BLACK);
    g_ext_lcd.calibrateTouch(cal, TFT_WHITE, TFT_BLACK, 12);
    Preferences p;
    if (p.begin("micjack", false)) {
      p.putBytes("touch_cal", cal, sizeof(cal));
      p.end();
    }
    IJ_DISPLAY.fillScreen(TFT_BLACK);
    g_prev_sw = -1;
  }
#endif
  {
    int32_t tx = 0, ty = 0;
    bool tdown = false;
#if IJ_EXT_ILI9341
    lgfx::touch_point_t tp;
    if (g_ext_lcd.getTouchRaw(&tp, 1) > 0) {
      int pw = (g_ext_lcd.getRotation() & 1) ? g_ext_lcd.height() : g_ext_lcd.width();
      int ph = (g_ext_lcd.getRotation() & 1) ? g_ext_lcd.width()  : g_ext_lcd.height();
      int px = ((3800 - (int)tp.x) * pw) / (3800 - 300);
      int py = ((3800 - (int)tp.y) * ph) / (3800 - 300);
      if (px < 0) px = 0; else if (px >= pw) px = pw - 1;
      if (py < 0) py = 0; else if (py >= ph) py = ph - 1;
      uint8_t r = g_ext_lcd.getRotation() & 3;
      if (r == 0)      { tx = (pw - 1) - px; ty = py; }
      else if (r == 1) { tx = (ph - 1) - py; ty = (pw - 1) - px; }
      else if (r == 2) { tx = px;            ty = (ph - 1) - py; }
      else             { tx = py;            ty = px; }
      tdown = true;
    }
#elif IJ_HAS_LCD
    if (M5.Touch.isEnabled()) {
      auto td = M5.Touch.getDetail();
      if (td.isPressed()) {
        tdown = true;
        tx = td.x;
        ty = td.y;
      }
    }
#endif
    ij_gj_ui_t ui_now;
    ij_gj_get_ui(&ui_now);
    bool vpad_redraw = false;
    bool vpad_consumed = ij_vpad_touch(tdown, (int)tx, (int)ty,
                                       IJ_DISPLAY.width(), IJ_DISPLAY.height(),
                                       g_disp_dx, g_disp_dy, g_disp_dw, g_disp_dh,
                                       ui_now, &vpad_redraw);
    if (vpad_redraw) g_force_ui_redraw = true;
    if (vpad_consumed) {
      g_touch_down = 0;
    } else {
      if (tdown) {
        g_touch_x = (int)tx;
        g_touch_y = (int)ty;
        int sw = ij_get_screen_w();
        int sh = ij_get_screen_h();
        if (sw <= 0 || sh <= 0 || sw > 64 || sh > 48 || (sw * sh) > 768) { sw = 32; sh = 24; }
        float sc = (g_disp_scale > 0.01f) ? g_disp_scale : 1.0f;
        int vx = (ij_get_disp_mode() >= 2 || ui_now.zoom_mode > 0) ? g_view_x : 0;
        int vy = (ij_get_disp_mode() >= 2 || ui_now.zoom_mode > 0) ? g_view_y : 0;
        int cx = (int)(((float)tx - (float)g_disp_dx) / sc + (float)vx) / 16;
        int cy = (int)(((float)ty - (float)g_disp_dy) / sc + (float)vy) / 16;
        if (cx < 0) cx = 0; else if (cx >= sw) cx = sw - 1;
        if (cy < 0) cy = 0; else if (cy >= sh) cy = sh - 1;
        g_touch_cx = cx;
        g_touch_cy = cy;
        g_touch_down = 1;
      } else {
        g_touch_down = 0;
      }
    }
  }
#endif
  {
    bool btn_now = (ij_btn_physical_get() != 0);
    uint32_t now_ms = millis();
    if (btn_now && !g_btn_prev) {
      g_btn_down_ms = now_ms;
      g_btn_long_handled = false;
    } else if (btn_now && !g_btn_long_handled && (now_ms - g_btn_down_ms >= 1500)) {
      g_btn_long_handled = true;
      ij_micjack_start_web_ap();
#if IJ_USE_DISPLAY
      bool is_ap = true;
      ij_micjack_get_qr_info(&is_ap, NULL, 0, NULL, 0);
      g_qr_mode = is_ap ? 1 : 2;
      g_qr_dirty = true;
#endif
    } else if (!btn_now && g_btn_prev) {
#if IJ_USE_DISPLAY
      if (!g_btn_long_handled && g_qr_mode > 0 && (now_ms - g_btn_down_ms >= 40)) {
        if (g_qr_mode == 1) {
          g_qr_mode = 2;
          g_qr_dirty = true;
        } else {
          g_qr_mode = 0;
          g_prev_sw = -1;
        }
      }
#endif
    }
    g_btn_prev = btn_now;
  }
#if IJ_USE_DISPLAY
  if (g_qr_mode > 0) {
    if (g_qr_dirty) {
      draw_qr_screen(g_qr_mode);
      g_qr_dirty = false;
    }
    delay(5);
    return;
  }
  static uint32_t s_last_draw_ms = 0;
  uint32_t draw_now_ms = millis();
  if (draw_now_ms - s_last_draw_ms < 33) {
    delay(2);
    return;
  }
  s_last_draw_ms = draw_now_ms;
  const uint8_t* v = ij_get_vram();
  const uint16_t* vw = ij_get_vram_w();
  const uint8_t* vattr = ij_get_vram_attr();
  if (v) {
    int sw = ij_get_screen_w();
    int sh = ij_get_screen_h();
    if (sw <= 0 || sh <= 0 || sw > 64 || sh > 48 || (sw * sh) > 768) { sw = 20; sh = 15; }
    int inv = ij_get_screen_invert();
    int disp_mode = ij_get_disp_mode();
    int disp_rot = ij_get_disp_rot();
    int ime_mode = ij_get_ime_mode();
    int font_mode = ij_get_font_mode();
    int cx = ij_get_cursor_x();
    int cy = ij_get_cursor_y();
    bool blink = ij_get_cursor_flg() && ((millis() / 400) % 2 == 0);
    uint32_t led_rgb = ij_get_virtual_led_rgb();
    const uint8_t* font_rom = ij_get_font_rom();
    const uint8_t* pcg_ram = ij_get_pcg_ram();
    int pcg_start = ij_get_pcg_start();
    int pcg_bytes = (256 - pcg_start) * 8;
    if (pcg_bytes > (int)sizeof(g_prev_pcg)) pcg_bytes = (int)sizeof(g_prev_pcg);
    bool pcg_changed = (disp_mode > 0) && pcg_ram && (memcmp(g_prev_pcg, pcg_ram, (size_t)pcg_bytes) != 0);
    bool gj_active = (ij_gj_is_active() != 0);
    uint32_t gj_seq = gj_active ? ij_gj_get_dirty_seq() : 0;
    uint32_t gj_ui_seq = ij_gj_get_ui_seq();
    bool vram_w_changed = (vw != NULL) && (memcmp(g_prev_vram_w, vw, (size_t)(sw * sh) * sizeof(uint16_t)) != 0);
    bool vram_attr_changed = (vattr != NULL) && (memcmp(g_prev_vram_attr, vattr, (size_t)(sw * sh)) != 0);
    if (memcmp(g_prev_vram, v, (size_t)(sw * sh)) != 0 || vram_w_changed || vram_attr_changed || pcg_changed ||
        gj_active != g_prev_gj_active || (gj_active && gj_seq != g_prev_gj_seq) ||
        gj_ui_seq != g_prev_gj_ui_seq || g_force_ui_redraw ||
        cx != g_prev_cx || cy != g_prev_cy || blink != g_prev_blink ||
        sw != g_prev_sw || sh != g_prev_sh || inv != g_prev_inv ||
        disp_mode != g_prev_disp_mode || disp_rot != g_prev_disp_rot ||
        ime_mode != g_prev_ime_mode || font_mode != g_prev_font_mode || led_rgb != g_prev_led) {
      ij_gj_ui_t ui_cfg;
      ij_gj_get_ui(&ui_cfg);
      uint32_t fg_rgb = 0xFFFFFF, bg_rgb = 0x000000;
      ij_gj_get_text_colors(inv, &fg_rgb, &bg_rgb);
      bool rot_changed = (disp_rot != g_prev_disp_rot && (disp_rot >= 0 || g_prev_disp_rot >= 0));
      bool ui_changed = (gj_ui_seq != g_prev_gj_ui_seq) || g_force_ui_redraw;
      g_force_ui_redraw = false;
      memcpy(g_prev_vram, v, (size_t)(sw * sh));
      if (vw) memcpy(g_prev_vram_w, vw, (size_t)(sw * sh) * sizeof(uint16_t));
      if (vattr) memcpy(g_prev_vram_attr, vattr, (size_t)(sw * sh));
      if (pcg_ram && pcg_bytes > 0) memcpy(g_prev_pcg, pcg_ram, (size_t)pcg_bytes);
      g_prev_cx = cx;
      g_prev_cy = cy;
      g_prev_blink = blink;
      g_prev_led = led_rgb;
      g_prev_gj_seq = gj_seq;
      g_prev_gj_ui_seq = gj_ui_seq;
      ij_spi_lock();
      if (rot_changed) {
#if IJ_EXT_ILI9341
        int target_rot = (disp_rot >= 0) ? disp_rot : 1;
#else
        int target_rot = (disp_rot >= 0) ? disp_rot : IJ_LCD_ROTATION;
#endif
        IJ_DISPLAY.setRotation(target_rot);
        g_view_x = 0;
        g_view_y = 0;
      }
      g_prev_disp_rot = disp_rot;
      bool size_changed = (sw != g_prev_sw || sh != g_prev_sh);
      bool gj_toggled = (gj_active != g_prev_gj_active);
      if (size_changed) {
        g_prev_sw = sw;
        g_prev_sh = sh;
        g_view_x = 0;
        g_view_y = 0;
      }
      g_prev_gj_active = gj_active;
      if (size_changed ||
          g_canvas.width() != sw * 16 || g_canvas.height() != sh * 16 || !g_canvas.getBuffer()) {
        g_canvas.deleteSprite();
        g_canvas.setColorDepth(1);
        g_canvas.createSprite(sw * 16, sh * 16);
        g_canvas.setFont(&fonts::Font0);
        g_canvas.setTextSize(1);
        g_prev_fg_rgb = 0xFFFFFFFF;
      }
      if (fg_rgb != g_prev_fg_rgb || bg_rgb != g_prev_bg_rgb) {
        uint16_t fg565 = IJ_DISPLAY.color565((fg_rgb >> 16) & 0xFF, (fg_rgb >> 8) & 0xFF, fg_rgb & 0xFF);
        uint16_t bg565 = IJ_DISPLAY.color565((bg_rgb >> 16) & 0xFF, (bg_rgb >> 8) & 0xFF, bg_rgb & 0xFF);
        g_canvas.setPaletteColor(0, bg565);
        g_canvas.setPaletteColor(1, fg565);
        g_prev_fg_rgb = fg_rgb;
        g_prev_bg_rgb = bg_rgb;
      }

      int w = IJ_DISPLAY.width();
      int h = IJ_DISPLAY.height();
      int cw = sw * 16;
      int ch_px = sh * 16;
      ij_screen_layout_t layout;
      compute_screen_layout(w, h, cw, ch_px, sw, cx, cy, disp_mode, ui_cfg, &layout);
      g_disp_dx = layout.dst_x;
      g_disp_dy = layout.dst_y;
      g_disp_dw = layout.dst_w;
      g_disp_dh = layout.dst_h;
      g_disp_scale = layout.scale;

      if (size_changed || gj_toggled || ui_changed || rot_changed || inv != g_prev_inv || disp_mode != g_prev_disp_mode || ime_mode != g_prev_ime_mode || font_mode != g_prev_font_mode) {
        draw_outer_ui(w, h, layout.dst_x, layout.dst_y, layout.dst_w, layout.dst_h, inv, ui_cfg);
      }
      g_prev_inv = inv;
      g_prev_disp_mode = disp_mode;
      g_prev_ime_mode = ime_mode;
      g_prev_font_mode = font_mode;

      if (gj_active) {
        uint16_t pal565[16];
        for (int pi = 0; pi < 16; pi++) {
          uint32_t c888 = ij_gj_get_palette_rgb888(pi);
          pal565[pi] = IJ_DISPLAY.color565((c888 >> 16) & 0xFF, (c888 >> 8) & 0xFF, c888 & 0xFF);
        }
        int src_x0 = layout.src_x0, src_y0 = layout.src_y0, src_w = layout.src_w, src_h = layout.src_h;
        int dst_x = layout.dst_x, dst_y = layout.dst_y, dst_w = layout.dst_w, dst_h = layout.dst_h;
        if (dst_w > 480) dst_w = 480;

        ij_gj_spr_t sprs[IJ_GJ_MAX_SPR];
        ij_gj_lock();
        for (int si = 0; si < IJ_GJ_MAX_SPR; si++) {
          if (!ij_gj_get_spr(si, &sprs[si])) sprs[si].active = 0;
        }
        int gj_mode_now = ij_gj_get_mode();
        uint8_t idx_row[512];
        uint16_t out_row[480];
        int prev_sy = -1;
        IJ_DISPLAY.startWrite();
        for (int dy = 0; dy < dst_h; dy++) {
          int sy = src_y0 + (dy * src_h) / dst_h;
          if (sy != prev_sy) {
            prev_sy = sy;
            int max_gx = (cw < IJ_GJ_W) ? cw : IJ_GJ_W;
            if (sy >= 0 && sy < IJ_GJ_H) {
              for (int gx = 0; gx < max_gx; gx++) idx_row[gx] = ij_gj_get_pixel(gx, sy);
              if (cw > max_gx) memset(idx_row + max_gx, 0, (size_t)(cw - max_gx));
            } else {
              memset(idx_row, 0, (size_t)cw);
            }
            for (int si = 0; si < IJ_GJ_MAX_SPR; si++) {
              if (!sprs[si].active) continue;
              int sc = (sprs[si].scale < 1) ? 1 : (sprs[si].scale > 4 ? 4 : sprs[si].scale);
              int ry = (sy - sprs[si].y) / sc;
              if (sy < sprs[si].y || ry < 0 || ry >= 8) continue;
              if (sprs[si].is_16col) {
                const uint8_t* def = (sprs[si].is_16col == 2)
                  ? ij_gj_get_preset_spr(sprs[si].code)
                  : ij_gj_get_def(sprs[si].code);
                if (!def) continue;
                for (int rx = 0; rx < 8; rx++) {
                  uint8_t b = def[ry * 4 + (rx >> 1)];
                  uint8_t col = (rx & 1) ? (b & 0x0F) : ((b >> 4) & 0x0F);
                  if (col == 0) continue;
                  for (int sx_i = 0; sx_i < sc; sx_i++) {
                    int dx = sprs[si].x + rx * sc + sx_i;
                    if (dx >= 0 && dx < max_gx) idx_row[dx] = col;
                  }
                }
              } else {
                uint8_t ch = (uint8_t)(sprs[si].code & 0xFF);
                const uint8_t* glyph = (ch >= pcg_start && pcg_ram)
                  ? &pcg_ram[(ch - pcg_start) * 8]
                  : &font_rom[(int)ch * 8];
                uint8_t bits = glyph[ry];
                if (!bits) continue;
                uint8_t col = sprs[si].col & 0x0F;
                for (int rx = 0; rx < 8; rx++) {
                  if (bits & (0x80 >> rx)) {
                    for (int sx_i = 0; sx_i < sc; sx_i++) {
                      int dx = sprs[si].x + rx * sc + sx_i;
                      if (dx >= 0 && dx < max_gx) idx_row[dx] = col;
                    }
                  }
                }
              }
            }
            if (gj_mode_now == 1) {
              int ty = sy >> 3;
              int row = sy & 7;
              if (ty >= 0 && ty < sh) {
                for (int tx = 0; tx < sw; tx++) {
                  uint8_t ch = v[ty * sw + tx];
                  bool is_cur = blink && (tx == cx && ty == cy);
                  if (is_cur) {
                    for (int col = 0; col < 8; col++) idx_row[tx * 8 + col] = 1;
                  }
                  if ((ch == 0 || ch == ' ') && !is_cur) continue;
                  const uint8_t* glyph = (ch >= pcg_start && pcg_ram)
                    ? &pcg_ram[(ch - pcg_start) * 8]
                    : &font_rom[(int)ch * 8];
                  uint8_t bits = glyph[row];
                  if (!bits) continue;
                  uint8_t tc = is_cur ? 0 : 1;
                  for (int col = 0; col < 8; col++) {
                    if (bits & (0x80 >> col)) idx_row[tx * 8 + col] = tc;
                  }
                }
              }
            }
          }
          if (dst_w == src_w) {
            for (int dx = 0; dx < dst_w; dx++) out_row[dx] = pal565[idx_row[src_x0 + dx] & 0x0F];
          } else {
            for (int dx = 0; dx < dst_w; dx++) out_row[dx] = pal565[idx_row[src_x0 + (dx * src_w) / dst_w] & 0x0F];
          }
          IJ_DISPLAY.pushImage(dst_x, dst_y + dy, dst_w, 1, (const lgfx::rgb565_t*)out_row);
        }
        IJ_DISPLAY.endWrite();
        ij_gj_unlock();
      } else {
      uint16_t fg = inv ? 0 : 1;
      uint16_t bg = inv ? 1 : 0;
      g_canvas.fillSprite(bg);
      g_canvas.startWrite();
      bool in_quote = false;
      bool in_rem = false;
      for (int y = 0; y < sh; y++) {
        if (y == 0 || v[(y - 1) * sw + (sw - 1)] == 0 || v[(y - 1) * sw + (sw - 1)] == ' ') {
          in_quote = false;
          in_rem = false;
        }
        for (int x = 0; x < sw; x++) {
          int idx = y * sw + x;
          uint16_t wch = (v[idx] == 0xFE && vw) ? vw[idx] : v[idx];
          bool is_cur = blink && (x == cx && y == cy);
          int px0 = x * 16;
          int py0 = y * 16;
          if (is_cur) {
            g_canvas.fillRect(px0, py0, 16, 16, fg);
          }
          uint16_t c = is_cur ? bg : fg;
          bool is_quote_delim = false;
          if (!in_rem && v[idx] == '"') {
            in_quote = !in_quote;
            is_quote_delim = true;
          } else if (!in_quote && !in_rem && v[idx] == '\'') {
            in_rem = true;
          }
          bool use_multi_ascii = (vattr && vattr[idx] == 1) || (in_quote && !is_quote_delim) || in_rem;
          if ((v[idx] == 0xFE && mj_jp_is_jp_code(wch)) ||
              (use_multi_ascii && ((v[idx] >= 0x20 && v[idx] <= 0x7E) || (v[idx] >= 0xA1 && v[idx] <= 0xDF)))) {
            uint16_t rows16[16];
            uint16_t rcode = (v[idx] == 0xFE) ? wch : mj_ijkana_to_ucs(v[idx]);
            mj_jp_render_16x16(rcode, rows16, font_mode);
            for (int row = 0; row < 16; row++) {
              uint16_t bits = rows16[row];
              if (!bits) continue;
              for (int col = 0; col < 16; col++) {
                if (bits & (0x8000u >> col)) {
                  g_canvas.writePixel(px0 + col, py0 + row, c);
                }
              }
            }
          } else {
            uint8_t ch = (uint8_t)(wch & 0xFF);
            if (disp_mode == 0) {
              if (ch >= 0x20 && ch <= 0x7E) {
                g_canvas.setTextSize(2);
                g_canvas.setTextColor(c, is_cur ? fg : bg);
                g_canvas.drawChar((char)ch, px0 + 2, py0);
              }
            } else {
              const uint8_t* glyph = (ch >= pcg_start && pcg_ram)
                ? &pcg_ram[(ch - pcg_start) * 8]
                : &font_rom[(int)ch * 8];
              for (int row = 0; row < 8; row++) {
                uint8_t bits = glyph[row];
                if (!bits) continue;
                for (int col = 0; col < 8; col++) {
                  if (bits & (0x80 >> col)) {
                    g_canvas.fillRect(px0 + col * 2, py0 + row * 2, 2, 2, c);
                  }
                }
              }
            }
          }
        }
      }
      g_canvas.endWrite();
      }

      if (!gj_active) {
        if (layout.use_integer_zoom) {
          if (layout.src_w == cw && layout.src_h == ch_px) {
            if (layout.zoom <= 1) {
              g_canvas.pushSprite(layout.dst_x, layout.dst_y);
            } else {
              g_canvas.pushRotateZoom((float)layout.dst_x + (float)layout.dst_w * 0.5f,
                                      (float)layout.dst_y + (float)layout.dst_h * 0.5f,
                                      0.0f, (float)layout.zoom, (float)layout.zoom);
            }
          } else {
            IJ_DISPLAY.setClipRect(layout.dst_x, layout.dst_y, layout.dst_w, layout.dst_h);
            if (layout.zoom <= 1) {
              g_canvas.pushSprite(layout.dst_x - layout.src_x0, layout.dst_y - layout.src_y0);
            } else {
              float cx_dst = layout.dst_x - layout.src_x0 * (float)layout.zoom + cw * (float)layout.zoom * 0.5f;
              float cy_dst = layout.dst_y - layout.src_y0 * (float)layout.zoom + ch_px * (float)layout.zoom * 0.5f;
              g_canvas.pushRotateZoom(cx_dst, cy_dst, 0.0f, (float)layout.zoom, (float)layout.zoom);
            }
            IJ_DISPLAY.clearClipRect();
          }
        } else {
          if (layout.scale == 1.0f) {
            g_canvas.pushSprite(layout.dst_x, layout.dst_y);
          } else {
            g_canvas.pushRotateZoom((float)layout.dst_x + (float)layout.dst_w * 0.5f,
                                    (float)layout.dst_y + (float)layout.dst_h * 0.5f,
                                    0.0f, layout.scale, layout.scale);
          }
        }
      } // end if (!gj_active)

      bool vled_overlap = (layout.dst_x + layout.dst_w > w - 15) && (layout.dst_y < 15);
      bool show_vled = (ui_cfg.vled_mode == 2) ||
                       (ui_cfg.vled_mode == 1 && !vled_overlap &&
                        ((w > layout.dst_w || h > layout.dst_h) || (IJ_LED_TYPE == IJ_LED_TYPE_VIRTUAL)));
      if (show_vled && w >= 128 && h >= 128) {
        int lx = w - 8;
        int ly = 8;
        if (led_rgb) {
          uint16_t c565 = IJ_DISPLAY.color565((led_rgb >> 16) & 0xFF, (led_rgb >> 8) & 0xFF, led_rgb & 0xFF);
          IJ_DISPLAY.fillCircle(lx, ly, 4, c565);
          IJ_DISPLAY.drawCircle(lx, ly, 5, TFT_WHITE);
        } else {
          IJ_DISPLAY.fillCircle(lx, ly, 4, TFT_BLACK);
          IJ_DISPLAY.drawCircle(lx, ly, 4, TFT_DARKGREY);
        }
      }
      if ((ime_mode > 0 && ime_mode <= 3 || font_mode == 1) && w >= 128 && h >= 128) {
        const char* badge[4] = {"8x8", "HIRA", "KANA", "KANJ"};
        int bi = (ime_mode > 0 && ime_mode <= 3) ? ime_mode : 0;
        uint16_t bcol = (bi == 3) ? IJ_DISPLAY.color565(180, 50, 70)
                      : (bi > 0)  ? IJ_DISPLAY.color565(30, 110, 190)
                                  : IJ_DISPLAY.color565(60, 130, 70);
        int bw = 34, bh = 12;
        int bx = w - bw - 2, by = h - bh - 2;
        IJ_DISPLAY.fillRoundRect(bx, by, bw, bh, 3, bcol);
        IJ_DISPLAY.setFont(&fonts::Font0);
        IJ_DISPLAY.setTextSize(1);
        IJ_DISPLAY.setTextColor(TFT_WHITE, bcol);
        IJ_DISPLAY.drawCenterString(badge[bi], bx + bw / 2, by + 2);
      }
      ij_spi_unlock();
    }
  }
  delay(2);
#else
  delay(10);
#endif
}
