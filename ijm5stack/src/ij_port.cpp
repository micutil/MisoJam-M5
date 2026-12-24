#include <Arduino.h>
#include <Preferences.h>
#include <Wire.h>
#include <SPIFFS.h>
#include <driver/rmt.h>
#include "board_config.h"
#ifndef IJ_4K_MODE
#define IJ_4K_MODE 0
#endif
#include "ij_micjack.h"
#if IJ_HAS_LCD || defined(IJ_USE_M5_SPEAKER)
#include <M5Unified.h>
#endif

static Preferences g_prefs;

#if defined(CONFIG_IDF_TARGET_ESP32C3)
static const uint8_t kBuzzerChannel = 5;
#else
static const uint8_t kBuzzerChannel = 6; // Avoid LEDC ch 7 used by M5GFX Light_PWM backlight
#endif

static bool g_pwm_active[6] = {false};
static bool g_out_active[6] = {false};
static bool g_wire_begun = false;
static bool g_i2c_disabled = false;
static bool g_cardkb_present = false;
static uint32_t g_cardkb_last_ms = 0;
static bool g_boot_btn_pressed = false;
enum FacesMode {
  FACES_OFF = 0,
  FACES_KBD = 1,
  FACES_GB  = 2,
  FACES_GBK = 3
};
static FacesMode g_faces_mode = FACES_KBD;
static bool g_faces_kbd_present = false;
static bool g_faces_joy_present = false;
static uint8_t g_faces_gb_state = 0xFF;
static uint8_t g_faces_gb_prev = 0xFF;
static uint16_t g_faces_joy_x = 512;
static uint16_t g_faces_joy_y = 512;
static bool g_faces_joy_btn = false;
static uint8_t g_ext_lcd_pin_mode = 0; // 0=STD(board_config), 1=OUT(kOutPins[0..4]), 2=CUSTOM
static int g_ext_lcd_custom_pins[6] = { -1, -1, -1, -1, -1, -1 }; // sck,mosi,dc,cs,rst,bl
static int g_touch_pins[4] = { -1, -1, -1, -1 }; // cs,irq,miso,sd_cs
enum GroveJoyType {
  GROVE_JOY_NONE = 0,
  GROVE_JOY_V1_0x52,    // Unit Joystick / V1.1 (0x52, 3 bytes: X, Y, Btn)
  GROVE_JOY_V2_0x63,    // Unit Joystick2 (0x63, reg 0x10 XY8, reg 0x20 active-low Btn)
  GROVE_JOY_MINI_0x54   // Unit MiniJoyC (0x54, reg 0x10 int16 XY, reg 0x30 Btn)
};
static GroveJoyType g_grove_joy_type = GROVE_JOY_NONE;
static uint16_t g_grove_joy_x = 512;
static uint16_t g_grove_joy_y = 512;
static bool g_grove_joy_btn = false;

static void decode_minijoyc(const uint8_t* xy4, uint8_t btn, uint16_t* out_x, uint16_t* out_y, bool* out_btn) {
  int16_t rx = (int16_t)((uint16_t)xy4[0] | ((uint16_t)xy4[1] << 8));
  int16_t ry = (int16_t)((uint16_t)xy4[2] | ((uint16_t)xy4[3] << 8));
  *out_x = (uint16_t)constrain((int)rx + 512, 0, 1023);
  *out_y = (uint16_t)constrain((int)ry + 512, 0, 1023);
  *out_btn = (btn != 0);
}
#if IJ_HAS_HAT_I2C
static bool g_hat_cardkb_present = false;
static bool g_hat_joyc_present = false;
static bool g_hat_minijoyc_present = false;
static uint8_t g_joyc_adc[5] = {100, 100, 100, 100, 0};
static uint16_t g_hat_minijoyc_x = 512;
static uint16_t g_hat_minijoyc_y = 512;
static bool g_hat_minijoyc_btn = false;
static uint32_t g_hat_probe_start_ms = 0;
static uint32_t g_hat_last_probe_ms = 0;

static inline void hat_sda_high(void) { pinMode(IJ_HAT_I2C_SDA, INPUT_PULLUP); }
static inline void hat_sda_low(void)  { digitalWrite(IJ_HAT_I2C_SDA, LOW); pinMode(IJ_HAT_I2C_SDA, OUTPUT); }
static inline void hat_scl_low(void)  { digitalWrite(IJ_HAT_I2C_SCL, LOW); pinMode(IJ_HAT_I2C_SCL, OUTPUT); }
static inline void hat_delay(void)    { delayMicroseconds(5); }

static void hat_scl_high(void) {
  pinMode(IJ_HAT_I2C_SCL, INPUT_PULLUP);
  uint32_t t0 = micros();
  while (digitalRead(IJ_HAT_I2C_SCL) == LOW && (micros() - t0) < 500) {}
}

static void hat_i2c_start(void) {
  hat_sda_high(); hat_scl_high(); hat_delay();
  hat_sda_low(); hat_delay();
  hat_scl_low(); hat_delay();
}

static void hat_i2c_stop(void) {
  hat_sda_low(); hat_delay();
  hat_scl_high(); hat_delay();
  hat_sda_high(); hat_delay();
}

static bool hat_i2c_write_byte(uint8_t b) {
  for (int i = 0; i < 8; i++) {
    if (b & 0x80) hat_sda_high(); else hat_sda_low();
    hat_delay();
    hat_scl_high(); hat_delay();
    hat_scl_low();
    b <<= 1;
  }
  hat_sda_high(); hat_delay();
  hat_scl_high(); hat_delay();
  bool ack = (digitalRead(IJ_HAT_I2C_SDA) == LOW);
  hat_scl_low(); hat_delay();
  return ack;
}

static uint8_t hat_i2c_read_byte(bool ack) {
  uint8_t b = 0;
  hat_sda_high();
  for (int i = 0; i < 8; i++) {
    hat_delay();
    hat_scl_high(); hat_delay();
    b = (uint8_t)((b << 1) | (digitalRead(IJ_HAT_I2C_SDA) ? 1 : 0));
    hat_scl_low();
  }
  if (ack) hat_sda_low(); else hat_sda_high();
  hat_delay();
  hat_scl_high(); hat_delay();
  hat_scl_low(); hat_sda_high();
  return b;
}

static bool hat_i2c_probe(uint8_t addr) {
  hat_i2c_start();
  bool ack = hat_i2c_write_byte((uint8_t)(addr << 1));
  hat_i2c_stop();
  return ack;
}

static bool hat_i2c_read_reg(uint8_t addr, uint8_t reg, uint8_t* buf, int len) {
  hat_i2c_start();
  if (!hat_i2c_write_byte((uint8_t)(addr << 1))) { hat_i2c_stop(); return false; }
  if (!hat_i2c_write_byte(reg)) { hat_i2c_stop(); return false; }
  hat_i2c_start();
  if (!hat_i2c_write_byte((uint8_t)((addr << 1) | 1))) { hat_i2c_stop(); return false; }
  for (int i = 0; i < len; i++) {
    buf[i] = hat_i2c_read_byte(i < len - 1);
  }
  hat_i2c_stop();
  return true;
}

static bool hat_i2c_read_raw(uint8_t addr, uint8_t* buf, int len) {
  hat_i2c_start();
  if (!hat_i2c_write_byte((uint8_t)((addr << 1) | 1))) { hat_i2c_stop(); return false; }
  for (int i = 0; i < len; i++) {
    buf[i] = hat_i2c_read_byte(i < len - 1);
  }
  hat_i2c_stop();
  return true;
}

static void hat_i2c_scan_devices(void) {
  g_hat_cardkb_present = hat_i2c_probe(0x5F);
  g_hat_joyc_present = hat_i2c_probe(0x38);
  g_hat_minijoyc_present = !g_hat_joyc_present && hat_i2c_probe(0x54);
  if (!g_hat_cardkb_present && !g_hat_joyc_present && !g_hat_minijoyc_present) {
    pinMode(IJ_HAT_I2C_SDA, INPUT);
    pinMode(IJ_HAT_I2C_SCL, INPUT);
  }
}
#endif
static SemaphoreHandle_t g_wire_mutex = NULL;

static void ensure_wire_mutex(void) {
  if (!g_wire_mutex) {
    g_wire_mutex = xSemaphoreCreateMutex();
  }
}

static void wire_lock(void) {
  ensure_wire_mutex();
  if (g_wire_mutex) xSemaphoreTake(g_wire_mutex, portMAX_DELAY);
}

static void wire_unlock(void) {
  if (g_wire_mutex) xSemaphoreGive(g_wire_mutex);
}
static bool g_uart1_begun = false;
static bool g_uart1_tx_en = false;
static bool g_uart1_rx_en = false;
static uint32_t g_uart1_baud = 115200;

static bool g_pins_init = false;
static uint8_t g_out_pins[6];
static uint8_t g_in_pins[4];
static uint8_t g_ana_pins[6];
static bool g_in_override[4] = {false};
static bool g_ana_override[6] = {false};
static int g_uart_tx_pin = IJ_UART_TX;
static int g_uart_rx_pin = IJ_UART_RX;

static void init_default_pins(void) {
  for (int i = 0; i < 6; i++) {
    g_out_pins[i] = kOutPins[i];
    g_ana_pins[i] = kAnaPins[i];
    g_ana_override[i] = false;
  }
  for (int i = 0; i < 4; i++) {
    g_in_pins[i] = kInPins[i];
    g_in_override[i] = false;
  }
  g_uart_tx_pin = IJ_UART_TX;
  g_uart_rx_pin = IJ_UART_RX;
  g_pins_init = true;
}

static void ensure_pins_init(void) {
  if (!g_pins_init) init_default_pins();
}

static bool is_board_default_pin(int p) {
  for (int i = 0; i < 6; i++) {
    if ((int)kOutPins[i] == p || (int)kAnaPins[i] == p) return true;
  }
  for (int i = 0; i < 4; i++) {
    if ((int)kInPins[i] == p) return true;
  }
  if (p == IJ_UART_TX || p == IJ_UART_RX || p == IJ_LED_PIN) return true;
  if (p == IJ_I2C_SDA || p == IJ_I2C_SCL) return true;
  return false;
}

static bool is_board_reserved_gpio(int p) {
  if (is_board_default_pin(p)) return false;
#ifdef IJ_SD_CS_PIN
  if (p == IJ_SD_CS_PIN) return true;
#endif
#ifdef IJ_SD_SCK_PIN
  if (p == IJ_SD_SCK_PIN) return true;
#endif
#ifdef IJ_SD_MISO_PIN
  if (p == IJ_SD_MISO_PIN) return true;
#endif
#ifdef IJ_SD_MOSI_PIN
  if (p == IJ_SD_MOSI_PIN) return true;
#endif
  return false;
}

static bool is_valid_input_gpio(int p) {
#if defined(CONFIG_IDF_TARGET_ESP32)
  if (p < 0 || p > 39) return false;
  if (p >= 6 && p <= 11) return false;  // SPI Flash
  if (p == 20 || p == 24 || (p >= 28 && p <= 31)) return false;
#elif defined(CONFIG_IDF_TARGET_ESP32C3)
  if (p < 0 || p > 21) return false;
  if (p >= 12 && p <= 17) return false; // SPI Flash
  if (p == 18 || p == 19) return false; // USB-CDC
#elif defined(CONFIG_IDF_TARGET_ESP32S3)
  if (p < 0 || p > 48) return false;
  if (p >= 22 && p <= 32) return false; // Non-existent / Flash / PSRAM
  if (p >= 33 && p <= 37 && !is_board_default_pin(p)) return false; // Octal Flash/PSRAM
  if (p == 19 || p == 20) return false; // USB-CDC
#else
  if (p < 0 || p > 48) return false;
#endif
  return !is_board_reserved_gpio(p);
}

static bool is_valid_output_gpio(int p) {
  if (!is_valid_input_gpio(p)) return false;
#if defined(CONFIG_IDF_TARGET_ESP32)
  if (p >= 34) return false; // Input-only GPIO 34..39
#elif defined(CONFIG_IDF_TARGET_ESP32S3)
  if (p == 46) return false; // Input-only GPIO 46 on ESP32-S3
#endif
  return true;
}

static bool is_valid_ana_gpio(int p) {
  return is_valid_input_gpio(p) && (digitalPinToAnalogChannel((uint8_t)p) >= 0);
}

static bool g_sound_init = false;
static int g_sound_freq = 0;
static bool g_sound_on = false;
static int g_sound_vol = 13; // 0..100 (default ~13% -> ~33/255)
static uint32_t g_last_psg_ms = 0;

static uint32_t g_virtual_led_rgb = 0;

static const int kMaxRgbSegs = 2;
static const int kMaxRgbTotal = 300;
struct RgbSeg {
  int pin;
  int count;
};
static bool g_rgb_override = false;
static int g_rgb_seg_count = 0;
static RgbSeg g_rgb_segs[kMaxRgbSegs] = { {-1, 0}, {-1, 0} };

static bool g_rmt_driver_ok = false;
static int g_rmt_cur_pin = -1;

static void IRAM_ATTR ws2812_rmt_adapter(const void* src, rmt_item32_t* dest,
                                         size_t src_size, size_t wanted_num,
                                         size_t* translated_size, size_t* item_num) {
  if (!src || !dest) {
    *translated_size = 0;
    *item_num = 0;
    return;
  }
  const uint8_t* psrc = (const uint8_t*)src;
  rmt_item32_t bit0 = {{{ 4, 1, 8, 0 }}}; // 400ns HIGH, 800ns LOW (100ns tick)
  rmt_item32_t bit1 = {{{ 8, 1, 4, 0 }}}; // 800ns HIGH, 400ns LOW
  size_t size = 0;
  size_t num = 0;
  while (size < src_size && num + 8 <= wanted_num) {
    uint8_t val = psrc[size];
    for (int bit = 7; bit >= 0; bit--) {
      dest[num++].val = (val & (1 << bit)) ? bit1.val : bit0.val;
    }
    size++;
  }
  *translated_size = size;
  *item_num = num;
}

static bool ensure_rmt_installed(int initial_pin) {
  if (g_rmt_driver_ok) return true;
  if (!is_valid_output_gpio(initial_pin)) return false;
  rmt_config_t cfg = RMT_DEFAULT_CONFIG_TX((gpio_num_t)initial_pin, RMT_CHANNEL_0);
  cfg.clk_div = 8; // 80 MHz / 8 = 10 MHz -> 100 ns tick
  cfg.mem_block_num = 1;
  cfg.tx_config.idle_output_en = true;
  cfg.tx_config.idle_level = RMT_IDLE_LEVEL_LOW;
  if (rmt_config(&cfg) != ESP_OK) return false;
  if (rmt_driver_install(RMT_CHANNEL_0, 0, 0) != ESP_OK) return false;
  if (rmt_translator_init(RMT_CHANNEL_0, ws2812_rmt_adapter) != ESP_OK) {
    rmt_driver_uninstall(RMT_CHANNEL_0);
    return false;
  }
  g_rmt_driver_ok = true;
  g_rmt_cur_pin = initial_pin;
  return true;
}

static bool ws2812_send_grb_pin(int pin, const uint8_t* grb, int num_leds) {
  if (!grb || num_leds <= 0 || num_leds > kMaxRgbTotal) return false;
  if (!is_valid_output_gpio(pin)) return false;
  if (!ensure_rmt_installed(pin)) return false;
  if (g_rmt_cur_pin != pin) {
    if (g_rmt_cur_pin >= 0) {
      digitalWrite(g_rmt_cur_pin, LOW);
      pinMode(g_rmt_cur_pin, OUTPUT);
    }
    if (rmt_set_gpio(RMT_CHANNEL_0, RMT_MODE_TX, (gpio_num_t)pin, false) != ESP_OK) {
      return false;
    }
    g_rmt_cur_pin = pin;
  }
  if (rmt_write_sample(RMT_CHANNEL_0, grb, (size_t)num_leds * 3, true) != ESP_OK) {
    return false;
  }
  rmt_wait_tx_done(RMT_CHANNEL_0, portMAX_DELAY);
  delayMicroseconds(100); // >= 80 us reset time for SK6812/WS2812
  return true;
}

static void blank_rgb_strip(int pin, int count) {
  if (pin < 0 || count <= 0 || count > kMaxRgbTotal) return;
  uint8_t stack_buf[32 * 3];
  uint8_t* buf = stack_buf;
  bool heap_used = false;
  if (count > 32) {
    buf = (uint8_t*)calloc((size_t)count, 3);
    if (!buf) return;
    heap_used = true;
  } else {
    memset(buf, 0, (size_t)count * 3);
  }
  ws2812_send_grb_pin(pin, buf, count);
  if (heap_used) free(buf);
}

static void release_rmt_driver(void) {
  if (g_rmt_driver_ok) {
    rmt_tx_stop(RMT_CHANNEL_0);
    rmt_driver_uninstall(RMT_CHANNEL_0);
    g_rmt_driver_ok = false;
  }
  if (g_rmt_cur_pin >= 0) {
    pinMode(g_rmt_cur_pin, INPUT);
    g_rmt_cur_pin = -1;
  }
}

static uint8_t in_pin_mode(uint8_t pin) {
#if defined(CONFIG_IDF_TARGET_ESP32)
  // On classic ESP32, GPIO 34..39 are input-only without internal pull-up
  return (pin >= 34) ? INPUT : INPUT_PULLUP;
#else
  return INPUT_PULLUP;
#endif
}

static void apply_sound_vol(void) {
#if defined(IJ_USE_M5_SPEAKER)
  M5.Speaker.setVolume((uint8_t)((g_sound_vol * 255) / 100));
#endif
}

static bool is_pin_used_by_ext_lcd(int p) {
#if IJ_EXT_ILI9341
  int sck = -1, mosi = -1, dc = -1, cs = -1, rst = -1;
  ij_get_ext_lcd_pins(&sck, &mosi, &dc, &cs, &rst);
  int bl = ij_get_ext_lcd_bl_pin();
  int t_cs = -1, t_irq = -1, t_miso = -1, t_sd = -1;
  ij_get_touch_pins(&t_cs, &t_irq, &t_miso, &t_sd);
  if (p >= 0 && (p == sck || p == mosi || p == dc || p == cs ||
                 (rst >= 0 && p == rst) || (bl >= 0 && p == bl) ||
                 (t_cs >= 0 && (p == t_cs || (t_irq >= 0 && p == t_irq) ||
                                (t_miso >= 0 && p == t_miso) || (t_sd >= 0 && p == t_sd))))) {
    return true;
  }
#else
  (void)p;
#endif
  return false;
}

static bool is_pin_used_by_faces(int p) {
#if IJ_FACES_INT_PIN >= 0
  return (g_faces_mode != FACES_OFF) && g_faces_kbd_present && (p == IJ_FACES_INT_PIN);
#else
  (void)p;
  return false;
#endif
}

static int g_ir_tx_pin = IJ_IR_TX_PIN;
static int g_ir_rx_pin = IJ_IR_RX_PIN;
static bool g_ir_inv = (IJ_IR_TX_ACTIVE_LOW != 0);
static bool g_ir_custom_pins = false;
static const int kMaxIrRawPairs = 196;
static uint16_t g_ir_raw_m[kMaxIrRawPairs];
static uint16_t g_ir_raw_s[kMaxIrRawPairs];
static int g_ir_raw_cnt = 0;
static uint32_t g_ir_raw_carrier = 38000;
static char g_ir_last_label[80] = "NONE";

static bool is_pin_used_by_ir(int p) {
  return g_ir_custom_pins && p >= 0 && (p == g_ir_tx_pin || p == g_ir_rx_pin);
}

static void ensure_buzzer_init(void) {
  if (!g_sound_init) {
    if (g_prefs.begin("ichigojam", true)) {
      g_sound_vol = g_prefs.getInt("vol", 13);
      if (g_sound_vol < 0) g_sound_vol = 0;
      if (g_sound_vol > 100) g_sound_vol = 100;
      g_prefs.end();
    }
#if defined(IJ_USE_M5_SPEAKER)
    apply_sound_vol();
#elif IJ_BUZZER_PIN >= 0
    if (!is_pin_used_by_ext_lcd(IJ_BUZZER_PIN)) {
      pinMode(IJ_BUZZER_PIN, OUTPUT);
      digitalWrite(IJ_BUZZER_PIN, LOW);
      ledcSetup(kBuzzerChannel, 1000, 8);
    }
#endif
    g_sound_init = true;
  }
}

extern "C" {
  void ij_push_key(unsigned char ch);

  void ij_delay_ms(uint32_t ms) {
    delay(ms);
  }

  int ij_tick_16ms(void) {
    uint32_t now = millis();
    if (now - g_last_psg_ms >= 16) {
      g_last_psg_ms = now;
      return 1;
    }
    return 0;
  }

  void ij_poll_serial(void) {
    while (Serial.available() > 0) {
      int c = Serial.read();
      if (c >= 0) {
        ij_push_key((unsigned char)c);
      }
    }
    if (g_uart1_begun && g_uart1_rx_en) {
      while (Serial1.available() > 0) {
        int c = Serial1.read();
        if (c >= 0) {
          ij_push_key((unsigned char)c);
        }
      }
    }
  }

  void ij_serial_write_byte(uint8_t b) {
    Serial.write(b);
    if (g_uart1_begun && g_uart1_tx_en) {
      Serial1.write(b);
    }
    ij_micjack_feed_byte(b);
  }

  void ij_serial_write_bytes(const uint8_t* buf, int len) {
    Serial.write(buf, (size_t)len);
    if (g_uart1_begun && g_uart1_tx_en) {
      Serial1.write(buf, (size_t)len);
    }
    for (int i = 0; i < len; i++) {
      ij_micjack_feed_byte(buf[i]);
    }
  }

  int ij_serial_read_byte(void) {
    if (Serial.available() > 0) {
      return Serial.read();
    }
    if (g_uart1_begun && g_uart1_rx_en && Serial1.available() > 0) {
      return Serial1.read();
    }
    return -1;
  }

  void ij_uart_config(int16_t txd, int16_t rxd) {
    ensure_pins_init();
    g_uart1_tx_en = (txd != 0) && !is_pin_used_by_ext_lcd(g_uart_tx_pin) && !is_pin_used_by_faces(g_uart_tx_pin);
    g_uart1_rx_en = (rxd != 0) && !is_pin_used_by_ext_lcd(g_uart_rx_pin) && !is_pin_used_by_faces(g_uart_rx_pin);
    if ((g_uart1_tx_en || g_uart1_rx_en) && !g_uart1_begun) {
      int rxp = g_uart1_rx_en ? g_uart_rx_pin : -1;
      int txp = g_uart1_tx_en ? g_uart_tx_pin : -1;
      Serial1.begin(g_uart1_baud, SERIAL_8N1, rxp, txp);
      g_uart1_begun = true;
    }
  }

  void ij_uart_bps(int bps) {
    if (bps > 0) {
      g_uart1_baud = (uint32_t)bps;
      if (g_uart1_begun) {
        Serial1.updateBaudRate(g_uart1_baud);
      }
    }
  }

  uint32_t ij_get_virtual_led_rgb(void) {
    return g_virtual_led_rgb;
  }

  static void blank_active_rgb_strips(void) {
    if (g_rgb_override && g_rgb_seg_count > 0) {
      for (int s = 0; s < g_rgb_seg_count; s++) {
        blank_rgb_strip(g_rgb_segs[s].pin, g_rgb_segs[s].count);
      }
    } else {
#if IJ_LED_TYPE == IJ_LED_TYPE_RGB
      if (g_rmt_driver_ok) blank_rgb_strip(IJ_LED_PIN, IJ_LED_COUNT);
#endif
    }
  }

  static bool send_solid_rgb(int pin, int count, uint8_t g, uint8_t r, uint8_t bl) {
    if (count <= 0 || count > kMaxRgbTotal) return false;
    uint8_t stack_buf[32 * 3];
    uint8_t* buf = stack_buf;
    bool heap_used = false;
    if (count > 32) {
      buf = (uint8_t*)malloc((size_t)count * 3);
      if (!buf) return false;
      heap_used = true;
    }
    for (int i = 0; i < count; i++) {
      buf[i * 3 + 0] = g;
      buf[i * 3 + 1] = r;
      buf[i * 3 + 2] = bl;
    }
    bool ok = ws2812_send_grb_pin(pin, buf, count);
    if (heap_used) free(buf);
    return ok;
  }

  void ij_led_set(int st) {
    uint8_t b = IJ_LED_BRIGHTNESS;
    uint8_t g = 0, r = 0, bl = 0;
    uint8_t vg = 0, vr = 0, vbl = 0;
    switch (st) {
      case 0: break;
      case 1: r = b; vr = 255; break;
      case 2: g = b; vg = 255; break;
      case 3: r = b; g = (uint8_t)(b * 3 / 4); vr = 255; vg = 192; break;
      case 4: bl = b; vbl = 255; break;
      case 5: r = b; bl = b; vr = 255; vbl = 255; break;
      case 6: g = b; bl = b; vg = 255; vbl = 255; break;
      default: r = b; g = b; bl = b; vr = 255; vg = 255; vbl = 255; break;
    }
    g_virtual_led_rgb = ((uint32_t)vr << 16) | ((uint32_t)vg << 8) | vbl;

    if (g_rgb_override && g_rgb_seg_count > 0) {
      for (int s = 0; s < g_rgb_seg_count; s++) {
        send_solid_rgb(g_rgb_segs[s].pin, g_rgb_segs[s].count, g, r, bl);
      }
      return;
    }

#if IJ_LED_TYPE == IJ_LED_TYPE_RGB
    send_solid_rgb(IJ_LED_PIN, IJ_LED_COUNT, g, r, bl);
#elif IJ_LED_TYPE == IJ_LED_TYPE_GPIO_LOW
    if (is_pin_used_by_ext_lcd(IJ_LED_PIN)) return;
    pinMode(IJ_LED_PIN, OUTPUT);
    digitalWrite(IJ_LED_PIN, st ? LOW : HIGH);
#elif IJ_LED_TYPE == IJ_LED_TYPE_GPIO_HIGH
    if (is_pin_used_by_ext_lcd(IJ_LED_PIN)) return;
    pinMode(IJ_LED_PIN, OUTPUT);
    digitalWrite(IJ_LED_PIN, st ? HIGH : LOW);
#endif
  }

  void ij_ws_led(int nled, int repeat, const int16_t* arr, int max_len) {
    if (!arr || nled <= 0 || repeat <= 0 || max_len < 3) return;
    uint8_t g0 = (uint8_t)constrain(arr[0], 0, 255);
    uint8_t r0 = (uint8_t)constrain(arr[1], 0, 255);
    uint8_t b0 = (uint8_t)constrain(arr[2], 0, 255);
    g_virtual_led_rgb = ((uint32_t)r0 << 16) | ((uint32_t)g0 << 8) | b0;

    int target_total = 0;
    if (g_rgb_override && g_rgb_seg_count > 0) {
      for (int s = 0; s < g_rgb_seg_count; s++) target_total += g_rgb_segs[s].count;
    } else {
#if IJ_LED_TYPE == IJ_LED_TYPE_RGB
      target_total = IJ_LED_COUNT;
#else
      return;
#endif
    }
    if (target_total <= 0 || target_total > kMaxRgbTotal) return;

    uint8_t stack_buf[32 * 3];
    uint8_t* buf = stack_buf;
    bool heap_used = false;
    if (target_total > 32) {
      buf = (uint8_t*)malloc((size_t)target_total * 3);
      if (!buf) return;
      heap_used = true;
    }
    memset(buf, 0, (size_t)target_total * 3);

    int total = 0;
    for (int r = 0; r < repeat && total < target_total; r++) {
      for (int i = 0; i < nled && total < target_total; i++) {
        int base = i * 3;
        if (base + 2 >= max_len) break;
        buf[total * 3 + 0] = (uint8_t)constrain(arr[base + 0], 0, 255);
        buf[total * 3 + 1] = (uint8_t)constrain(arr[base + 1], 0, 255);
        buf[total * 3 + 2] = (uint8_t)constrain(arr[base + 2], 0, 255);
        total++;
      }
    }

    if (total > 0) {
      if (g_rgb_override && g_rgb_seg_count > 0) {
        int offset = 0;
        for (int s = 0; s < g_rgb_seg_count; s++) {
          int cnt = g_rgb_segs[s].count;
          ws2812_send_grb_pin(g_rgb_segs[s].pin, buf + offset * 3, cnt);
          offset += cnt;
        }
      } else {
#if IJ_LED_TYPE == IJ_LED_TYPE_RGB
        ws2812_send_grb_pin(IJ_LED_PIN, buf, total);
#endif
      }
    }
    if (heap_used) free(buf);
  }

  int ij_btn_physical_get(void) {
#if defined(IJ_USE_M5_TOUCH_BTN)
    return M5.BtnA.isPressed() ? 1 : 0;
#else
    return (IJ_BTN_PIN >= 0 && digitalRead(IJ_BTN_PIN) == LOW) ? 1 : 0;
#endif
  }

  static volatile int g_virtual_touch_btn = 0;
  void ij_set_virtual_btn(int pressed) {
    g_virtual_touch_btn = pressed ? 1 : 0;
  }

  int ij_btn_get(void) {
    int b = ij_btn_physical_get();
    if (g_virtual_touch_btn) b = 1;
#if IJ_HAS_HAT_I2C
    if (g_hat_joyc_present && (g_joyc_adc[4] & 0x10)) b = 1;
    if (g_hat_minijoyc_present && g_hat_minijoyc_btn) b = 1;
#endif
    if (g_grove_joy_type != GROVE_JOY_NONE && g_grove_joy_btn) b = 1;
    if (g_faces_joy_present && g_faces_joy_btn) b = 1;
    if (g_faces_kbd_present && (g_faces_mode == FACES_GB || g_faces_mode == FACES_GBK) &&
        ((~g_faces_gb_state) & 0x90)) b = 1;
    return b;
  }

  static bool is_pin_used_by_rgb(int p) {
    if (!g_rgb_override) return false;
    for (int s = 0; s < g_rgb_seg_count; s++) {
      if (g_rgb_segs[s].pin == p) return true;
    }
    return false;
  }

  static bool is_pin_used_by_wire(int p) {
    return g_wire_begun && (p == IJ_I2C_SDA || p == IJ_I2C_SCL);
  }

  static void release_out_pin(int idx) {
    if (idx < 0 || idx >= 6) return;
    if (is_pin_used_by_ext_lcd(g_out_pins[idx]) || is_pin_used_by_ir(g_out_pins[idx]) ||
        is_pin_used_by_faces(g_out_pins[idx])) {
      g_pwm_active[idx] = false;
      g_out_active[idx] = false;
      return;
    }
    if (g_pwm_active[idx]) {
      ledcDetachPin(g_out_pins[idx]);
      g_pwm_active[idx] = false;
    }
    g_out_active[idx] = false;
    pinMode(g_out_pins[idx], INPUT);
  }

  void ij_io_init(void) {
    ensure_pins_init();
    blank_active_rgb_strips();
    release_rmt_driver();
    wire_lock();
    if (g_wire_begun) {
      Wire.end();
      g_wire_begun = false;
    }
    wire_unlock();
    for (int i = 0; i < 6; i++) {
      release_out_pin(i);
    }
    for (int i = 0; i < 4; i++) {
      if (!is_pin_used_by_rgb(g_in_pins[i]) && !is_pin_used_by_ext_lcd(g_in_pins[i]) &&
          !is_pin_used_by_ir(g_in_pins[i]) && !is_pin_used_by_faces(g_in_pins[i])) {
        pinMode(g_in_pins[i], in_pin_mode(g_in_pins[i]));
      }
    }
    if (IJ_BTN_PIN >= 0) {
      pinMode(IJ_BTN_PIN, IJ_BTN_PULLUP ? INPUT_PULLUP : INPUT);
    }
    extern void ij_cardkb_init(void);
    ij_cardkb_init();
  }

  void ij_out_set(int port, int st) {
    ensure_pins_init();
    if (port == 0) {
      for (int i = 0; i < 6; i++) {
        if (is_pin_used_by_wire(g_out_pins[i]) || is_pin_used_by_rgb(g_out_pins[i]) ||
            is_pin_used_by_ext_lcd(g_out_pins[i]) || is_pin_used_by_ir(g_out_pins[i]) ||
            is_pin_used_by_faces(g_out_pins[i])) {
          continue;
        }
        if (g_pwm_active[i]) {
          ledcDetachPin(g_out_pins[i]);
          g_pwm_active[i] = false;
        }
        g_out_active[i] = true;
        pinMode(g_out_pins[i], OUTPUT);
        digitalWrite(g_out_pins[i], (st & (1 << i)) ? HIGH : LOW);
      }
    } else if (port >= 1 && port <= 6) {
      int idx = port - 1;
      if (is_pin_used_by_ext_lcd(g_out_pins[idx]) || is_pin_used_by_ir(g_out_pins[idx]) ||
          is_pin_used_by_faces(g_out_pins[idx])) return;
      if (g_pwm_active[idx]) {
        ledcDetachPin(g_out_pins[idx]);
        g_pwm_active[idx] = false;
      }
      g_out_active[idx] = true;
      pinMode(g_out_pins[idx], OUTPUT);
      digitalWrite(g_out_pins[idx], st ? HIGH : LOW);
    } else if (port == 7) {
      ij_led_set(st);
    }
  }

  int ij_in_get(void) {
    ensure_pins_init();
    int val = 0;
    for (int i = 0; i < 4; i++) {
#if defined(IJ_USE_M5_TOUCH_BTN)
      if (!g_in_override[i]) {
        if (i == 0) {
          if (!M5.BtnB.isPressed()) val |= (1 << 0);
          continue;
        }
        if (i == 1) {
          if (!M5.BtnC.isPressed()) val |= (1 << 1);
          continue;
        }
      }
#endif
      bool conflict = is_pin_used_by_rgb(g_in_pins[i]) ||
                      is_pin_used_by_wire(g_in_pins[i]) ||
                      is_pin_used_by_ext_lcd(g_in_pins[i]) ||
                      is_pin_used_by_ir(g_in_pins[i]) ||
                      is_pin_used_by_faces(g_in_pins[i]) ||
                      (g_uart1_begun && (g_in_pins[i] == g_uart_tx_pin || g_in_pins[i] == g_uart_rx_pin));
      for (int o = 0; o < 6 && !conflict; o++) {
        if (g_out_active[o] && g_out_pins[o] == g_in_pins[i]) {
          conflict = true;
        }
      }
      if (!conflict) {
        pinMode(g_in_pins[i], in_pin_mode(g_in_pins[i]));
      }
      if (digitalRead(g_in_pins[i])) val |= (1 << i);
    }
#if IJ_HAS_HAT_I2C
    if (g_hat_joyc_present) {
      if (!g_in_override[1]) {
        if (g_joyc_adc[4] & 0x10) val &= ~(1 << 1); else val |= (1 << 1); // IN(2): Left stick press (active-low)
      }
      if (!g_in_override[2]) {
        if (g_joyc_adc[4] & 0x01) val &= ~(1 << 2); else val |= (1 << 2); // IN(3): Right stick press (active-low)
      }
    } else if (g_hat_minijoyc_present) {
      if (!g_in_override[1]) {
        if (g_hat_minijoyc_btn) val &= ~(1 << 1); else val |= (1 << 1);   // IN(2): MiniJoyC press (active-low)
      }
    } else
#endif
    if (g_grove_joy_type != GROVE_JOY_NONE && !g_in_override[1]) {
      if (g_grove_joy_btn) val &= ~(1 << 1); else val |= (1 << 1);      // IN(2): Grove joystick press (active-low)
    }
    if (g_faces_joy_present && !g_in_override[1]) {
      if (g_faces_joy_btn) val &= ~(1 << 1); else val |= (1 << 1);
    }
    if (g_faces_kbd_present && (g_faces_mode == FACES_GB || g_faces_mode == FACES_GBK)) {
      for (int i = 0; i < 4; i++) {
        if (!g_in_override[i]) {
          if ((g_faces_gb_state & (1 << i)) == 0) val &= ~(1 << i);
          else val |= (1 << i);
        }
      }
    }
    return val;
  }

  int ij_ana_get(int n) {
    ensure_pins_init();
    if (n >= 10 && n <= 14) {
      int tp = 0, tx = 0, ty = 0, tcx = 0, tcy = 0;
      if (ij_touch_read(&tp, &tx, &ty, &tcx, &tcy)) {
        if (n == 10) return tp;
        if (n == 11) return tx;
        if (n == 12) return ty;
        if (n == 13) return tcx;
        if (n == 14) return tcy;
      }
      return 0;
    }
    if (n < 0 || n >= 6) return 0;
    if (!g_ana_override[n]) {
#if IJ_HAS_HAT_I2C
      if (g_hat_joyc_present && n < 4) {
        int v = ((int)g_joyc_adc[n] * 1023) / 200;
        return constrain(v, 0, 1023);
      }
      if (g_hat_minijoyc_present && n < 2) {
        return (n == 0) ? (int)g_hat_minijoyc_x : (int)g_hat_minijoyc_y;
      }
#endif
      if (g_grove_joy_type != GROVE_JOY_NONE && n < 2) {
        return (n == 0) ? (int)g_grove_joy_x : (int)g_grove_joy_y;
      }
      if (g_faces_joy_present && n < 2) {
        return (n == 0) ? (int)g_faces_joy_x : (int)g_faces_joy_y;
      }
    }
    if (is_pin_used_by_wire(g_ana_pins[n]) || is_pin_used_by_rgb(g_ana_pins[n]) ||
        is_pin_used_by_ext_lcd(g_ana_pins[n]) || is_pin_used_by_ir(g_ana_pins[n]) ||
        is_pin_used_by_faces(g_ana_pins[n])) return 0;
    return analogRead(g_ana_pins[n]) >> 2;
  }

  void ij_pwm_set(int port, int plen, int len) {
    ensure_pins_init();
    if (port < 1 || port > 6) return;
    int idx = port - 1;
    uint8_t pin = g_out_pins[idx];
    if (is_pin_used_by_ext_lcd(pin) || is_pin_used_by_ir(pin) || is_pin_used_by_faces(pin)) return;
    if (plen <= 0) {
      if (g_pwm_active[idx]) {
        ledcDetachPin(pin);
        g_pwm_active[idx] = false;
      }
      pinMode(pin, OUTPUT);
      digitalWrite(pin, LOW);
      return;
    }
    int period = (len > 0) ? len : 2000;
    uint32_t duty = (uint32_t)constrain((plen * 255) / period, 0, 255);
    if (!g_pwm_active[idx]) {
      ledcSetup(idx, 1000, 8);
      ledcAttachPin(pin, idx);
      g_pwm_active[idx] = true;
      g_out_active[idx] = true;
    }
    ledcWrite(idx, duty);
  }

  static bool wire_write_slice(const uint8_t* buf, int len) {
    for (int i = 0; i < len; i++) {
      if (Wire.write(buf[i]) != 1) return false;
    }
    return true;
  }

  int ij_i2c_xfer(uint8_t writemode, uint16_t* param, uint8_t* ram_area, int offset_ramrom, int ram_size) {
    static const int kWireMaxBytes = 128; // Arduino-ESP32 TwoWire buffer limit
    if (!param || !ram_area || ram_size <= 0) return 2;
    if (param[0] > 0x7F) return 2;
    uint8_t addr = (uint8_t)param[0];
    int cmd_off = (int)param[1] - offset_ramrom;
    int cmd_len = (int)param[2];
    int dat_off = (int)param[3] - offset_ramrom;
    int dat_len = (int)param[4];

    if (cmd_len > 0 && (cmd_off < 0 || cmd_off > ram_size - cmd_len)) return 2;
    if (dat_len > 0 && (dat_off < 0 || dat_off > ram_size - dat_len)) return 2;
    if (cmd_len > kWireMaxBytes || dat_len > kWireMaxBytes) return 2;
    if (!writemode && (cmd_len + dat_len) > kWireMaxBytes) return 2;

    wire_lock();
    if (g_i2c_disabled || is_pin_used_by_ext_lcd(IJ_I2C_SDA) || is_pin_used_by_ext_lcd(IJ_I2C_SCL) ||
        is_pin_used_by_ir(IJ_I2C_SDA) || is_pin_used_by_ir(IJ_I2C_SCL) ||
        is_pin_used_by_rgb(IJ_I2C_SDA) || is_pin_used_by_rgb(IJ_I2C_SCL)) {
      wire_unlock();
      return 1;
    }
    if (!g_wire_begun) {
      if (!Wire.begin(IJ_I2C_SDA, IJ_I2C_SCL)) {
        wire_unlock();
        return 1;
      }
      Wire.setTimeOut(50);
      if (g_grove_joy_type == GROVE_JOY_V1_0x52) Wire.setClock(50000);
      g_wire_begun = true;
    }

    // Note: basic.h sets writemode = (t.code == TOKEN_I2CR), so 1 = I2CR (read), 0 = I2CW (write).
    // Return value follows IchigoJam convention: 0 = success, 1 = I2C error, 2 = parameter error.
    int ret = 0;
    if (writemode) {
      if (cmd_len > 0) {
        Wire.beginTransmission(addr);
        bool ok = wire_write_slice(ram_area + cmd_off, cmd_len);
        uint8_t err = Wire.endTransmission(dat_len == 0 && ok);
        if (!ok || err != 0) {
          wire_unlock();
          return 1;
        }
      }
      if (dat_len > 0) {
        int got = Wire.requestFrom((int)addr, dat_len);
        if (got != dat_len) {
          while (Wire.available()) (void)Wire.read();
          wire_unlock();
          return 1;
        }
        for (int i = 0; i < dat_len && Wire.available(); i++) {
          ram_area[dat_off + i] = (uint8_t)Wire.read();
        }
      }
    } else {
      Wire.beginTransmission(addr);
      bool ok = true;
      if (cmd_len > 0) ok = wire_write_slice(ram_area + cmd_off, cmd_len);
      if (ok && dat_len > 0) ok = wire_write_slice(ram_area + dat_off, dat_len);
      uint8_t err = Wire.endTransmission(true);
      ret = (ok && err == 0) ? 0 : 1;
    }
    wire_unlock();
    return ret;
  }

  void ij_sound_init(void) {
    ensure_buzzer_init();
  }

  void ij_sound_set_vol(int vol) {
    if (vol < 0) vol = 0;
    if (vol > 100) vol = 100;
    g_sound_vol = vol;
    if (g_prefs.begin("ichigojam", false)) {
      g_prefs.putInt("vol", g_sound_vol);
      g_prefs.end();
    }
    ensure_buzzer_init();
    apply_sound_vol();
  }

  int ij_sound_get_vol(void) {
    ensure_buzzer_init();
    return g_sound_vol;
  }

  static void buzzer_play_freq(int freq) {
#if defined(IJ_USE_M5_SPEAKER)
    static bool s_prev_playing = false;
    static int s_prev_freq = 0;
    bool should_play = (g_sound_on && freq > 0 && g_sound_vol > 0);
    if (should_play) {
      if (!s_prev_playing || s_prev_freq != freq) {
        apply_sound_vol();
        M5.Speaker.setChannelVolume(0, 255);
        M5.Speaker.tone((float)freq, UINT32_MAX, 0, true);
        s_prev_playing = true;
        s_prev_freq = freq;
      }
    } else if (s_prev_playing) {
      M5.Speaker.setChannelVolume(0, 0);
      s_prev_playing = false;
      s_prev_freq = 0;
    }
#elif IJ_BUZZER_PIN >= 0
    if (is_pin_used_by_ext_lcd(IJ_BUZZER_PIN)) return;
    if (g_sound_on && freq > 0 && g_sound_vol > 0) {
      ledcAttachPin(IJ_BUZZER_PIN, kBuzzerChannel);
      ledcWriteTone(kBuzzerChannel, (double)freq);
      if (g_sound_vol < 100) {
        int duty = (g_sound_vol * 128) / 100;
        if (duty < 1) duty = 1;
        ledcWrite(kBuzzerChannel, (uint32_t)duty);
      }
    } else {
      ledcWriteTone(kBuzzerChannel, 0);
      ledcDetachPin(IJ_BUZZER_PIN);
      pinMode(IJ_BUZZER_PIN, OUTPUT);
      digitalWrite(IJ_BUZZER_PIN, LOW);
    }
#endif
  }

  void ij_sound_tone(int period_us) {
    ensure_buzzer_init();
    g_sound_freq = (period_us > 0) ? (1000000 / period_us) : 0;
    buzzer_play_freq(g_sound_freq);
  }

  void ij_sound_switch(int on) {
    ensure_buzzer_init();
    g_sound_on = (on != 0);
    buzzer_play_freq(g_sound_freq);
  }

  int ij_nvs_save(int n, const uint8_t* list, int size) {
    if (SPIFFS.begin(true)) {
      SPIFFS.mkdir("/slots");
      char path[24];
      snprintf(path, sizeof(path), "/slots/slot%d.bin", n);
      File f = SPIFFS.open(path, "w");
      if (f) {
        size_t written = f.write(list, (size_t)size);
        f.close();
        if (written == (size_t)size) return 0;
      }
    }
    return -1;
  }

  int ij_nvs_load(int n, uint8_t* list, int max_size) {
    if (SPIFFS.begin(true)) {
      char path[24];
      snprintf(path, sizeof(path), "/slots/slot%d.bin", n);
      if (SPIFFS.exists(path)) {
        File f = SPIFFS.open(path, "r");
        if (f) {
          size_t len = f.size();
          if (len > 0) {
            size_t to_read = (len < (size_t)max_size) ? len : (size_t)max_size;
            size_t read_len = f.read(list, to_read);
            f.close();
            return (int)read_len;
          }
          f.close();
        }
      }
    }
    char key[16];
    snprintf(key, sizeof(key), "slot%d", n);
    if (!g_prefs.begin("ichigojam", true)) return -1;
    // Check isKey() to avoid noisy ESP32 Preferences NOT_FOUND serial logs.
    size_t len = g_prefs.isKey(key) ? g_prefs.getBytesLength(key) : 0;
    if (len == 0) {
      g_prefs.end();
      return -1;
    }
    if ((int)len <= max_size) {
      size_t read_len = g_prefs.getBytes(key, list, len);
      g_prefs.end();
      return (int)read_len;
    } else {
      uint8_t* tmp = (uint8_t*)malloc(len);
      if (!tmp) {
        g_prefs.end();
        return -1;
      }
      size_t read_len = g_prefs.getBytes(key, tmp, len);
      g_prefs.end();
      if (read_len > 0) {
        size_t cp = (read_len < (size_t)max_size) ? read_len : (size_t)max_size;
        memcpy(list, tmp, cp);
        free(tmp);
        return (int)cp;
      }
      free(tmp);
      return -1;
    }
  }

  void ij_set_boot_btn(int pressed) {
    g_boot_btn_pressed = (pressed != 0);
  }

  int ij_get_sleep_flag(void) {
    uint8_t hdr[32] = {0};
    size_t total_len = 0;
#if IJ_4K_MODE
    if (SPIFFS.begin(true)) {
      if (SPIFFS.exists("/slots/slot0.bin")) {
        File f = SPIFFS.open("/slots/slot0.bin", "r");
        if (f) {
          total_len = f.size();
          if (total_len > 0) {
            f.read(hdr, total_len < sizeof(hdr) ? total_len : sizeof(hdr));
          }
          f.close();
        }
      }
    }
#endif
    if (total_len == 0 && g_prefs.begin("ichigojam", true)) {
      total_len = g_prefs.isKey("slot0") ? g_prefs.getBytesLength("slot0") : 0;
      if (total_len > 0 && total_len <= 4096) {
        uint8_t* tmp = (uint8_t*)malloc(total_len);
        if (tmp) {
          if (g_prefs.getBytes("slot0", tmp, total_len) > 0) {
            memcpy(hdr, tmp, total_len < sizeof(hdr) ? total_len : sizeof(hdr));
          }
          free(tmp);
        }
      }
      g_prefs.end();
    }

    if (total_len < 4) return 0;

    // 1. Official IchigoJam compatible: boot while holding main button -> LRUN 0
    if (g_boot_btn_pressed || ij_btn_get()) {
      return 1;
    }

    // 2. Official IchigoJam 1.3.2+ compatible: auto-run if line 1 starts with @ARUN or 'ARUN
    uint16_t line_no = (uint16_t)hdr[0] | ((uint16_t)hdr[1] << 8);
    uint8_t line_len = hdr[2];
    if (line_no != 0 && line_len >= 5) {
      int pos = 3;
      int max_pos = (total_len < sizeof(hdr)) ? (int)total_len : (int)sizeof(hdr);
      while (pos < max_pos && hdr[pos] == ' ') pos++;
      if (pos + 5 <= max_pos && (hdr[pos] == '@' || hdr[pos] == '\'')) {
        char c1 = (char)toupper(hdr[pos + 1]);
        char c2 = (char)toupper(hdr[pos + 2]);
        char c3 = (char)toupper(hdr[pos + 3]);
        char c4 = (char)toupper(hdr[pos + 4]);
        if (c1 == 'A' && c2 == 'R' && c3 == 'U' && c4 == 'N') {
          return 1;
        }
      }
    }
    return 0;
  }

  static void cardkb_push_code(uint8_t c) {
    if (c == 0) return;
    switch (c) {
      case 0x0A:
      case 0x0D: ij_push_key('\n'); break; // Enter
      case 0x7F:
      case 0x08: ij_push_key(0x08); break; // Backspace
      case 0x09: ij_push_key('\t'); break; // Tab
      case 0x1B: ij_push_key(27);   break; // ESC
      case 28: case 29: case 30: case 31: ij_push_key(c); break; // Direct IchigoJam arrows
      case 0xB4: ij_push_key(28);   break; // Left
      case 0xB5: ij_push_key(30);   break; // Up
      case 0xB6: ij_push_key(31);   break; // Down
      case 0xB7: ij_push_key(29);   break; // Right
      default:
        if (c >= 0x20 && c <= 0x7E) {
          ij_push_key(c);
        }
        break;
    }
  }

  static void faces_push_code(uint8_t c) {
    if (c == 0) return;
    // FACES QWERTY Alt+0 (0xAF) / Alt+Fn (0xB2) -> ESC (27)
    if (c == 0xAF || c == 0xB2) {
      ij_push_key(27);
      return;
    }
    cardkb_push_code(c);
  }

  static bool wire_probe(uint8_t addr) {
    Wire.beginTransmission(addr);
    return (Wire.endTransmission() == 0);
  }

  static bool wire_read_reg(uint8_t addr, uint8_t reg, uint8_t* buf, int len) {
    Wire.beginTransmission(addr);
    if (Wire.write(reg) != 1 || Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom((int)addr, len) != len) {
      while (Wire.available()) (void)Wire.read();
      return false;
    }
    for (int i = 0; i < len && Wire.available(); i++) {
      buf[i] = (uint8_t)Wire.read();
    }
    return true;
  }

  static void poll_grove_joy_locked(void) {
    if (!g_wire_begun) return;
    if (g_grove_joy_type == GROVE_JOY_V1_0x52) {
      uint8_t b[3] = {127, 127, 0};
      if (Wire.requestFrom(0x52, 3) == 3) {
        for (int i = 0; i < 3 && Wire.available(); i++) b[i] = (uint8_t)Wire.read();
        g_grove_joy_x = (uint16_t)(((int)b[0] * 1023) / 255);
        g_grove_joy_y = (uint16_t)(((int)b[1] * 1023) / 255);
        g_grove_joy_btn = (b[2] != 0);
      } else {
        while (Wire.available()) (void)Wire.read();
        g_grove_joy_btn = false;
      }
    } else if (g_grove_joy_type == GROVE_JOY_V2_0x63) {
      uint8_t xy[2] = {127, 127};
      uint8_t btn = 1;
      if (wire_read_reg(0x63, 0x10, xy, 2)) {
        g_grove_joy_x = (uint16_t)(((int)xy[0] * 1023) / 255);
        g_grove_joy_y = (uint16_t)(((int)xy[1] * 1023) / 255);
      }
      if (wire_read_reg(0x63, 0x20, &btn, 1)) {
        g_grove_joy_btn = (btn == 0); // Active-LOW on Unit Joystick2
      } else {
        g_grove_joy_btn = false;
      }
    } else if (g_grove_joy_type == GROVE_JOY_MINI_0x54) {
      uint8_t xy[4] = {0};
      uint8_t btn = 0;
      if (wire_read_reg(0x54, 0x10, xy, 4) && wire_read_reg(0x54, 0x30, &btn, 1)) {
        decode_minijoyc(xy, btn, &g_grove_joy_x, &g_grove_joy_y, &g_grove_joy_btn);
      } else {
        g_grove_joy_btn = false;
      }
    }
  }

  void ij_set_ext_lcd_pin_mode(int mode) {
    if (mode == 2) g_ext_lcd_pin_mode = 2;
    else if (mode == 1) g_ext_lcd_pin_mode = 1;
    else g_ext_lcd_pin_mode = 0;
  }

  int ij_get_ext_lcd_pin_mode(void) {
    return (int)g_ext_lcd_pin_mode;
  }

  void ij_set_ext_lcd_custom_pins(int sck, int mosi, int dc, int cs, int rst, int bl) {
    g_ext_lcd_custom_pins[0] = sck;
    g_ext_lcd_custom_pins[1] = mosi;
    g_ext_lcd_custom_pins[2] = dc;
    g_ext_lcd_custom_pins[3] = cs;
    g_ext_lcd_custom_pins[4] = rst;
    g_ext_lcd_custom_pins[5] = bl;
    g_ext_lcd_pin_mode = 2;
  }

  void ij_get_ext_lcd_pins(int* sck, int* mosi, int* dc, int* cs, int* rst) {
    int p_sck = -1, p_mosi = -1, p_dc = -1, p_cs = -1, p_rst = -1;
#if IJ_EXT_ILI9341
    if (g_ext_lcd_pin_mode == 2 && g_ext_lcd_custom_pins[0] >= 0) {
      p_sck  = g_ext_lcd_custom_pins[0];
      p_mosi = g_ext_lcd_custom_pins[1];
      p_dc   = g_ext_lcd_custom_pins[2];
      p_cs   = g_ext_lcd_custom_pins[3];
      p_rst  = g_ext_lcd_custom_pins[4];
    } else if (g_ext_lcd_pin_mode == 1) {
      p_sck  = (int)kOutPins[0];
      p_mosi = (int)kOutPins[1];
      p_dc   = (int)kOutPins[2];
      p_cs   = (int)kOutPins[3];
      p_rst  = (int)kOutPins[4];
    } else {
#ifdef IJ_ILI_SCK
      p_sck  = IJ_ILI_SCK;
      p_mosi = IJ_ILI_MOSI;
      p_dc   = IJ_ILI_DC;
      p_cs   = IJ_ILI_CS;
      p_rst  = IJ_ILI_RST;
#endif
    }
#endif
    if (sck)  *sck  = p_sck;
    if (mosi) *mosi = p_mosi;
    if (dc)   *dc   = p_dc;
    if (cs)   *cs   = p_cs;
    if (rst)  *rst  = p_rst;
  }

  int ij_get_ext_lcd_bl_pin(void) {
#if IJ_EXT_ILI9341
    if (g_ext_lcd_pin_mode == 2) return g_ext_lcd_custom_pins[5];
#endif
    return -1;
  }

  void ij_set_touch_pins(int cs, int irq, int miso, int sd_cs) {
    g_touch_pins[0] = cs;
    g_touch_pins[1] = irq;
    g_touch_pins[2] = miso;
    g_touch_pins[3] = sd_cs;
  }

  void ij_get_touch_pins(int* cs, int* irq, int* miso, int* sd_cs) {
    if (cs)    *cs    = g_touch_pins[0];
    if (irq)   *irq   = g_touch_pins[1];
    if (miso)  *miso  = g_touch_pins[2];
    if (sd_cs) *sd_cs = g_touch_pins[3];
  }

  static void poll_faces_joy_locked(void) {
    if (!g_faces_joy_present || !g_wire_begun) return;
    if (Wire.requestFrom(0x5E, 5) == 5 && Wire.available() >= 5) {
      uint8_t yL = (uint8_t)Wire.read();
      uint8_t yH = (uint8_t)Wire.read();
      uint8_t xL = (uint8_t)Wire.read();
      uint8_t xH = (uint8_t)Wire.read();
      uint8_t btn = (uint8_t)Wire.read();
      int16_t yv = (int16_t)((uint16_t)yL | ((uint16_t)yH << 8));
      int16_t xv = (int16_t)((uint16_t)xL | ((uint16_t)xH << 8));
      g_faces_joy_x = (uint16_t)constrain((int)xv, 0, 1023);
      g_faces_joy_y = (uint16_t)(1023 - constrain((int)yv, 0, 1023));
      g_faces_joy_btn = (btn != 0);
    }
  }

  void ij_cardkb_init(void) {
    wire_lock();
    g_cardkb_present = false;
    g_grove_joy_type = GROVE_JOY_NONE;
    g_grove_joy_x = 512;
    g_grove_joy_y = 512;
    g_grove_joy_btn = false;
    g_faces_kbd_present = false;
    g_faces_joy_present = false;
    g_faces_gb_state = 0xFF;
    g_faces_gb_prev = 0xFF;
    g_faces_joy_x = 512;
    g_faces_joy_y = 512;
    g_faces_joy_btn = false;

    bool allow_wire = !g_i2c_disabled &&
                      !is_pin_used_by_ext_lcd(IJ_I2C_SDA) && !is_pin_used_by_ext_lcd(IJ_I2C_SCL) &&
                      !is_pin_used_by_ir(IJ_I2C_SDA) && !is_pin_used_by_ir(IJ_I2C_SCL) &&
                      !is_pin_used_by_rgb(IJ_I2C_SDA) && !is_pin_used_by_rgb(IJ_I2C_SCL);
    if (!allow_wire) {
      if (g_wire_begun) {
        Wire.end();
        g_wire_begun = false;
      }
    } else {
      bool wire_ok = g_wire_begun || Wire.begin(IJ_I2C_SDA, IJ_I2C_SCL);
      if (wire_ok) {
        Wire.setTimeOut(50);
        g_cardkb_present = wire_probe(0x5F);
        g_faces_kbd_present = (g_faces_mode != FACES_OFF) && wire_probe(0x08);
        g_faces_joy_present = wire_probe(0x5E);
        Wire.setClock(50000); // Probe MEGA8A (0x52) at <=50kHz for reliability
        if (wire_probe(0x52)) {
          g_grove_joy_type = GROVE_JOY_V1_0x52;
        } else {
          Wire.setClock(100000);
          if (wire_probe(0x63)) {
            g_grove_joy_type = GROVE_JOY_V2_0x63;
          } else if (wire_probe(0x54)) {
            g_grove_joy_type = GROVE_JOY_MINI_0x54;
          }
        }
        if (g_cardkb_present || g_grove_joy_type != GROVE_JOY_NONE ||
            g_faces_kbd_present || g_faces_joy_present) {
          g_wire_begun = true;
          if (g_faces_kbd_present && IJ_FACES_INT_PIN >= 0) {
            pinMode(IJ_FACES_INT_PIN, INPUT_PULLUP);
          }
          if (g_grove_joy_type != GROVE_JOY_NONE) {
            poll_grove_joy_locked();
          }
          if (g_faces_joy_present) {
            poll_faces_joy_locked();
          }
        } else if (!g_wire_begun) {
          Wire.end();
        }
      }
    }
#if IJ_HAS_HAT_I2C
    g_hat_probe_start_ms = millis();
    g_hat_last_probe_ms = g_hat_probe_start_ms;
    hat_i2c_scan_devices();
#endif
    wire_unlock();
  }

  void ij_cardkb_loop(void) {
    uint32_t now = millis();
    bool has_grove = !g_i2c_disabled &&
                     (g_cardkb_present || (g_grove_joy_type != GROVE_JOY_NONE) ||
                      (g_faces_kbd_present && g_faces_mode != FACES_OFF) || g_faces_joy_present);
#if IJ_HAS_HAT_I2C
    if (!g_hat_cardkb_present && !g_hat_joyc_present && !g_hat_minijoyc_present &&
        (now - g_hat_probe_start_ms) < 5000) {
      if (now - g_hat_last_probe_ms >= 500) {
        g_hat_last_probe_ms = now;
        wire_lock();
        hat_i2c_scan_devices();
        wire_unlock();
      }
    }
    if (!has_grove && !g_hat_cardkb_present && !g_hat_joyc_present && !g_hat_minijoyc_present) return;
#else
    if (!has_grove) return;
#endif
    uint32_t poll_ms = (g_grove_joy_type == GROVE_JOY_V1_0x52) ? 50 : 25;
    if (now - g_cardkb_last_ms < poll_ms) return;
    g_cardkb_last_ms = now;

    uint8_t c_grove = 0;
    uint8_t c_faces = 0;
    uint8_t gb_newly_pressed = 0;
#if IJ_HAS_HAT_I2C
    uint8_t c_hat = 0;
#endif
    wire_lock();
    if (g_cardkb_present && g_wire_begun && Wire.requestFrom(0x5F, 1) == 1 && Wire.available()) {
      c_grove = (uint8_t)Wire.read();
    }
    if (g_faces_kbd_present && g_wire_begun && g_faces_mode != FACES_OFF) {
      if (g_faces_mode == FACES_KBD) {
        if (IJ_FACES_INT_PIN < 0 || digitalRead(IJ_FACES_INT_PIN) == LOW) {
          if (Wire.requestFrom(0x08, 1) == 1 && Wire.available()) {
            uint8_t v = (uint8_t)Wire.read();
            if (v != 0xFF) c_faces = v;
          }
        }
      } else {
        if (Wire.requestFrom(0x08, 1) == 1 && Wire.available()) {
          uint8_t st = (uint8_t)Wire.read();
          g_faces_gb_state = st;
          if (g_faces_mode == FACES_GBK) {
            gb_newly_pressed = (uint8_t)((~st) & g_faces_gb_prev);
          }
          g_faces_gb_prev = st;
        }
      }
    }
    poll_grove_joy_locked();
    poll_faces_joy_locked();
#if IJ_HAS_HAT_I2C
    if (g_hat_cardkb_present) {
      hat_i2c_read_raw(0x5F, &c_hat, 1);
    }
    if (g_hat_joyc_present) {
      if (!hat_i2c_read_reg(0x38, 0x60, g_joyc_adc, 5)) {
        g_joyc_adc[4] = 0;
      }
    }
    if (g_hat_minijoyc_present) {
      uint8_t xy[4] = {0};
      uint8_t btn = 0;
      if (hat_i2c_read_reg(0x54, 0x10, xy, 4) && hat_i2c_read_reg(0x54, 0x30, &btn, 1)) {
        decode_minijoyc(xy, btn, &g_hat_minijoyc_x, &g_hat_minijoyc_y, &g_hat_minijoyc_btn);
      } else {
        g_hat_minijoyc_btn = false;
      }
    }
#endif
    wire_unlock();
    cardkb_push_code(c_grove);
    faces_push_code(c_faces);
    if (gb_newly_pressed) {
      if (gb_newly_pressed & 0x01) ij_push_key(30);   // Up
      if (gb_newly_pressed & 0x02) ij_push_key(31);   // Down
      if (gb_newly_pressed & 0x04) ij_push_key(28);   // Left
      if (gb_newly_pressed & 0x08) ij_push_key(29);   // Right
      if (gb_newly_pressed & 0x10) ij_push_key(' ');  // A
      if (gb_newly_pressed & 0x20) ij_push_key('B');  // B
      if (gb_newly_pressed & 0x40) ij_push_key('Z');  // Select
      if (gb_newly_pressed & 0x80) ij_push_key('\n'); // Start
    }
#if IJ_HAS_HAT_I2C
    cardkb_push_code(c_hat);
#endif
  }

  static bool parse_int_strict(const char* s, int* out) {
    if (!s || !*s) return false;
    char* endp = NULL;
    long v = strtol(s, &endp, 10);
    if (endp == s || *endp != '\0' || v < -10000 || v > 10000) return false;
    *out = (int)v;
    return true;
  }

  static int split_cmd_tokens(const char* args, char* work, int work_sz, char* tok[], int max_tok) {
    if (!args || !work || work_sz <= 1) return 0;
    size_t len = strlen(args);
    if ((int)len >= work_sz) return -1;
    memcpy(work, args, len + 1);
    int n = 0;
    char* p = work;
    while (*p) {
      while (*p == ' ' || *p == '\t' || *p == ',') p++;
      if (!*p) break;
      if (n >= max_tok) return -2;
      tok[n++] = p;
      while (*p && *p != ' ' && *p != '\t' && *p != ',') p++;
      if (*p) *p++ = '\0';
    }
    return n;
  }

  void ij_get_uart_pins(int* tx, int* rx) {
    ensure_pins_init();
    if (tx) *tx = g_uart_tx_pin;
    if (rx) *rx = g_uart_rx_pin;
  }

  void ij_get_pin_cfg_str(char* buf, int buf_len) {
    if (!buf || buf_len <= 0) return;
    ensure_pins_init();
    buf[0] = '\0';
    int pos = 0;
    for (int i = 0; i < 6; i++) {
      if (g_out_pins[i] != kOutPins[i]) {
        pos += snprintf(buf + pos, (size_t)((pos < buf_len) ? (buf_len - pos) : 0),
                        "%sOUT%d %d", (pos > 0) ? " " : "", i + 1, (int)g_out_pins[i]);
      }
    }
    for (int i = 0; i < 4; i++) {
      if (g_in_override[i]) {
        pos += snprintf(buf + pos, (size_t)((pos < buf_len) ? (buf_len - pos) : 0),
                        "%sIN%d %d", (pos > 0) ? " " : "", i + 1, (int)g_in_pins[i]);
      }
    }
    for (int i = 0; i < 6; i++) {
      if (g_ana_override[i]) {
        pos += snprintf(buf + pos, (size_t)((pos < buf_len) ? (buf_len - pos) : 0),
                        "%sANA%d %d", (pos > 0) ? " " : "", i, (int)g_ana_pins[i]);
      }
    }
    if (g_uart_tx_pin != IJ_UART_TX || g_uart_rx_pin != IJ_UART_RX) {
      snprintf(buf + pos, (size_t)((pos < buf_len) ? (buf_len - pos) : 0),
               "%sUART %d %d", (pos > 0) ? " " : "", g_uart_tx_pin, g_uart_rx_pin);
    }
  }

  void ij_get_rgb_cfg_str(char* buf, int buf_len) {
    if (!buf || buf_len <= 0) return;
    buf[0] = '\0';
    if (!g_rgb_override || g_rgb_seg_count <= 0) return;
    if (g_rgb_seg_count >= 2) {
      snprintf(buf, (size_t)buf_len, "%d %d %d %d",
               g_rgb_segs[0].pin, g_rgb_segs[0].count,
               g_rgb_segs[1].pin, g_rgb_segs[1].count);
    } else {
      snprintf(buf, (size_t)buf_len, "%d %d", g_rgb_segs[0].pin, g_rgb_segs[0].count);
    }
  }

  void ij_get_ir_cfg_str(char* buf, int buf_len) {
    if (!buf || buf_len <= 0) return;
    buf[0] = '\0';
    if (!g_ir_custom_pins) return;
    snprintf(buf, (size_t)buf_len, "PIN %d %d %d", g_ir_tx_pin, g_ir_rx_pin, g_ir_inv ? 1 : 0);
  }

  void ij_get_faces_cfg_str(char* buf, int buf_len) {
    if (!buf || buf_len <= 0) return;
    static const char* kNames[] = {"OFF", "KBD", "GB", "GBKEY"};
    snprintf(buf, (size_t)buf_len, "%s", kNames[(int)g_faces_mode & 3]);
  }

  int ij_cmd_faces(const char* args, char* reply, int reply_len) {
    if (!reply || reply_len <= 0) return -1;
    char work[64];
    char* tok[4];
    int n = split_cmd_tokens(args, work, sizeof(work), tok, 4);
    if (n < 0) {
      snprintf(reply, (size_t)reply_len, "ERR: USE MJ FACES [KBD|GB|GBKEY|OFF]");
      return -1;
    }
    static const char* kNames[] = {"OFF", "KBD", "GB", "GBKEY"};
    if (n == 0 || (n == 1 && strcasecmp(tok[0], "STAT") == 0)) {
      snprintf(reply, (size_t)reply_len, "FACES %s 0x08=%d 0x5E=%d",
               kNames[(int)g_faces_mode & 3], g_faces_kbd_present ? 1 : 0, g_faces_joy_present ? 1 : 0);
      return 0;
    }
    if (n == 1) {
      if (strcasecmp(tok[0], "OFF") == 0 || strcmp(tok[0], "0") == 0) {
        g_faces_mode = FACES_OFF;
        g_faces_kbd_present = false;
        g_faces_gb_state = 0xFF;
        g_faces_gb_prev = 0xFF;
        if (IJ_FACES_INT_PIN >= 0) pinMode(IJ_FACES_INT_PIN, INPUT);
        snprintf(reply, (size_t)reply_len, "FACES OFF");
        return 0;
      }
      FacesMode next_m = g_faces_mode;
      if (strcasecmp(tok[0], "KBD") == 0 || strcasecmp(tok[0], "1") == 0 ||
          strcasecmp(tok[0], "CALC") == 0 || strcasecmp(tok[0], "QWERTY") == 0) {
        next_m = FACES_KBD;
      } else if (strcasecmp(tok[0], "GB") == 0 || strcasecmp(tok[0], "2") == 0 ||
                 strcasecmp(tok[0], "GAMEBOY") == 0) {
        next_m = FACES_GB;
      } else if (strcasecmp(tok[0], "GBKEY") == 0 || strcasecmp(tok[0], "GBK") == 0 ||
                 strcasecmp(tok[0], "3") == 0) {
        next_m = FACES_GBK;
      } else {
        snprintf(reply, (size_t)reply_len, "ERR: USE MJ FACES [KBD|GB|GBKEY|OFF]");
        return -1;
      }
      g_faces_mode = next_m;
      if (!g_i2c_disabled) ij_cardkb_init();
      snprintf(reply, (size_t)reply_len, "FACES %s (0x08=%d 0x5E=%d)",
               kNames[(int)g_faces_mode & 3], g_faces_kbd_present ? 1 : 0, g_faces_joy_present ? 1 : 0);
      return 0;
    }
    snprintf(reply, (size_t)reply_len, "ERR: USE MJ FACES [KBD|GB|GBKEY|OFF]");
    return -1;
  }

  bool ij_get_i2c_disabled(void) {
    return g_i2c_disabled;
  }

  static bool wire_check_and_begin(char* reply, int reply_len, bool* out_was_begun) {
    if (out_was_begun) *out_was_begun = g_wire_begun;
    if (g_i2c_disabled) {
      snprintf(reply, (size_t)reply_len, "ERR: I2C OFF (USE MJ I2C ON)");
      return false;
    }
    if (is_pin_used_by_ext_lcd(IJ_I2C_SDA) || is_pin_used_by_ext_lcd(IJ_I2C_SCL)) {
      snprintf(reply, (size_t)reply_len, "ERR: I2C GPIO USED BY EXTLCD");
      return false;
    }
    if (is_pin_used_by_ir(IJ_I2C_SDA) || is_pin_used_by_ir(IJ_I2C_SCL)) {
      snprintf(reply, (size_t)reply_len, "ERR: I2C GPIO USED BY IR");
      return false;
    }
    if (is_pin_used_by_rgb(IJ_I2C_SDA) || is_pin_used_by_rgb(IJ_I2C_SCL)) {
      snprintf(reply, (size_t)reply_len, "ERR: I2C GPIO USED BY RGBPIN");
      return false;
    }
    if (!g_wire_begun) {
      if (!Wire.begin(IJ_I2C_SDA, IJ_I2C_SCL)) {
        snprintf(reply, (size_t)reply_len, "ERR: I2C BEGIN FAIL");
        return false;
      }
      Wire.setTimeOut(50);
    }
    return true;
  }

  static bool wire_read_reg_stop(uint8_t addr, uint8_t reg, uint8_t* buf, int len) {
    Wire.beginTransmission(addr);
    if (Wire.write(reg) != 1 || Wire.endTransmission(true) != 0) return false;
    if (Wire.requestFrom((int)addr, len) != len) {
      while (Wire.available()) (void)Wire.read();
      return false;
    }
    for (int i = 0; i < len && Wire.available(); i++) {
      buf[i] = (uint8_t)Wire.read();
    }
    return true;
  }

  static uint32_t g_dht12_last_ok_ms = 0;
  static int32_t g_dht12_last_t = 0;
  static int32_t g_dht12_last_h = 0;

  static bool read_dht12_locked(int32_t* out_t_x10, int32_t* out_h_x10) {
    // DHT12 max I2C clock is 100kHz and Grove cables without strong pullups are cleaner at 50kHz.
    Wire.setClock(50000);
    bool ok = false;
    for (int attempt = 0; attempt < 2 && !ok; attempt++) {
      if (attempt > 0) delay(15);
      Wire.beginTransmission(0x5C);
      Wire.write((uint8_t)0x00);
      if (Wire.endTransmission(true) != 0) continue;
      if (Wire.requestFrom(0x5C, 5) != 5) {
        while (Wire.available()) (void)Wire.read();
        continue;
      }
      uint8_t b[5];
      for (int i = 0; i < 5 && Wire.available(); i++) b[i] = (uint8_t)Wire.read();
      uint8_t csum = (uint8_t)(b[0] + b[1] + b[2] + b[3]);
      if (csum != b[4]) continue;
      int32_t h10 = (int32_t)b[0] * 10 + (int32_t)(b[1] % 10);
      int32_t t10 = (int32_t)b[2] * 10 + (int32_t)((b[3] & 0x7F) % 10);
      if (b[3] & 0x80) t10 = -t10;
      g_dht12_last_ok_ms = millis();
      g_dht12_last_t = t10;
      g_dht12_last_h = h10;
      *out_t_x10 = t10;
      *out_h_x10 = h10;
      ok = true;
    }
    if (g_grove_joy_type != GROVE_JOY_V1_0x52) Wire.setClock(100000);
    if (!ok && g_dht12_last_ok_ms != 0 && (uint32_t)(millis() - g_dht12_last_ok_ms) < 2500U) {
      // DHT12 datasheet specifies >=2s sampling period; reuse recent sample during cooldown.
      *out_t_x10 = g_dht12_last_t;
      *out_h_x10 = g_dht12_last_h;
      return true;
    }
    return ok;
  }

  static uint8_t sht30_crc8(const uint8_t* p, int len) {
    uint8_t crc = 0xFF;
    for (int i = 0; i < len; i++) {
      crc ^= p[i];
      for (int b = 0; b < 8; b++) {
        crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x31) : (uint8_t)(crc << 1);
      }
    }
    return crc;
  }

  static bool read_sht30_locked(uint8_t addr, int32_t* out_t_x10, int32_t* out_h_x10) {
    Wire.beginTransmission(addr);
    Wire.write((uint8_t)0x2C);
    Wire.write((uint8_t)0x06);
    if (Wire.endTransmission(true) != 0) return false;
    delay(20);
    if (Wire.requestFrom((int)addr, 6) != 6) {
      while (Wire.available()) (void)Wire.read();
      return false;
    }
    uint8_t d[6];
    for (int i = 0; i < 6 && Wire.available(); i++) d[i] = (uint8_t)Wire.read();
    if (sht30_crc8(d, 2) != d[2] || sht30_crc8(d + 3, 2) != d[5]) return false;
    uint32_t st = ((uint32_t)d[0] << 8) | d[1];
    uint32_t rh = ((uint32_t)d[3] << 8) | d[4];
    *out_t_x10 = -450 + (int32_t)((1750ULL * st + 32767ULL) / 65535ULL);
    *out_h_x10 = (int32_t)((1000ULL * rh + 32767ULL) / 65535ULL);
    return true;
  }

  static bool read_bmp280_locked(uint8_t addr, int32_t* out_t_x10, int32_t* out_p_x10) {
    Wire.setClock(50000);
    bool ok = false;
    for (int attempt = 0; attempt < 3 && !ok; attempt++) {
      if (attempt > 0) delay(5);
      uint8_t chip_id = 0;
      if (!wire_read_reg_stop(addr, 0xD0, &chip_id, 1)) continue;
      if (chip_id != 0x58 && chip_id != 0x60 && chip_id != 0x56 && chip_id != 0x57) {
        break; // Different chip on this address
      }
      uint8_t ctrl = 0;
      if (!wire_read_reg_stop(addr, 0xF4, &ctrl, 1)) continue;
      if ((ctrl & 0x03) == 0) {
        Wire.beginTransmission(addr);
        Wire.write((uint8_t)0xF4);
        Wire.write((uint8_t)0x27); // osrs_t=1, osrs_p=1, normal mode
        if (Wire.endTransmission(true) != 0) continue;
        delay(25);
      }
      uint8_t cal[24], cal2[24];
      if (!wire_read_reg_stop(addr, 0x88, cal, 24)) continue;
      if (!wire_read_reg_stop(addr, 0x88, cal2, 24)) continue;
      if (memcmp(cal, cal2, 24) != 0) continue;
      uint16_t dig_T1 = (uint16_t)(((uint16_t)cal[1] << 8) | cal[0]);
      int16_t  dig_T2 = (int16_t) (((int16_t)cal[3] << 8) | cal[2]);
      int16_t  dig_T3 = (int16_t) (((int16_t)cal[5] << 8) | cal[4]);
      uint16_t dig_P1 = (uint16_t)(((uint16_t)cal[7] << 8) | cal[6]);
      if (dig_T1 == 0 || dig_T1 == 0xFFFF || dig_P1 == 0 || dig_P1 == 0xFFFF) continue;
      int16_t  dig_P2 = (int16_t) (((int16_t)cal[9] << 8) | cal[8]);
      int16_t  dig_P3 = (int16_t) (((int16_t)cal[11] << 8) | cal[10]);
      int16_t  dig_P4 = (int16_t) (((int16_t)cal[13] << 8) | cal[12]);
      int16_t  dig_P5 = (int16_t) (((int16_t)cal[15] << 8) | cal[14]);
      int16_t  dig_P6 = (int16_t) (((int16_t)cal[17] << 8) | cal[16]);
      int16_t  dig_P7 = (int16_t) (((int16_t)cal[19] << 8) | cal[18]);
      int16_t  dig_P8 = (int16_t) (((int16_t)cal[21] << 8) | cal[20]);
      int16_t  dig_P9 = (int16_t) (((int16_t)cal[23] << 8) | cal[22]);

      uint8_t raw[6];
      if (!wire_read_reg_stop(addr, 0xF7, raw, 6)) continue;
      int32_t adc_P = ((int32_t)raw[0] << 12) | ((int32_t)raw[1] << 4) | ((int32_t)raw[2] >> 4);
      int32_t adc_T = ((int32_t)raw[3] << 12) | ((int32_t)raw[4] << 4) | ((int32_t)raw[5] >> 4);
      if (adc_P == 0x80000 || adc_T == 0x80000 || adc_P == 0 || adc_T == 0 ||
          adc_P == 0xFFFFF || adc_T == 0xFFFFF) {
        delay(25);
        if (!wire_read_reg_stop(addr, 0xF7, raw, 6)) continue;
        adc_P = ((int32_t)raw[0] << 12) | ((int32_t)raw[1] << 4) | ((int32_t)raw[2] >> 4);
        adc_T = ((int32_t)raw[3] << 12) | ((int32_t)raw[4] << 4) | ((int32_t)raw[5] >> 4);
        if (adc_P == 0x80000 || adc_T == 0x80000 || adc_P == 0 || adc_T == 0 ||
            adc_P == 0xFFFFF || adc_T == 0xFFFFF) continue;
      }
      int32_t var1_t = ((((adc_T >> 3) - ((int32_t)dig_T1 << 1))) * ((int32_t)dig_T2)) >> 11;
      int32_t var2_t = (((((adc_T >> 4) - ((int32_t)dig_T1)) * ((adc_T >> 4) - ((int32_t)dig_T1))) >> 12) * ((int32_t)dig_T3)) >> 14;
      int32_t t_fine = var1_t + var2_t;
      int32_t t_001 = (t_fine * 5 + 128) >> 8;
      *out_t_x10 = (t_001 >= 0) ? ((t_001 + 5) / 10) : ((t_001 - 5) / 10);

      int64_t v1 = (int64_t)t_fine - 128000;
      int64_t v2 = v1 * v1 * (int64_t)dig_P6;
      v2 = v2 + ((v1 * (int64_t)dig_P5) << 17);
      v2 = v2 + (((int64_t)dig_P4) << 35);
      v1 = ((v1 * v1 * (int64_t)dig_P3) >> 8) + ((v1 * (int64_t)dig_P2) << 12);
      v1 = (((((int64_t)1) << 47) + v1) * ((int64_t)dig_P1)) >> 33;
      if (v1 == 0) continue;
      int64_t p = 1048576 - adc_P;
      p = (((p << 31) - v2) * 3125) / v1;
      v1 = (((int64_t)dig_P9) * (p >> 13) * (p >> 13)) >> 25;
      v2 = (((int64_t)dig_P8) * p) >> 19;
      p = ((p + v1 + v2) >> 8) + (((int64_t)dig_P7) << 4);
      uint32_t pa = (((uint32_t)p) + 128U) >> 8;
      *out_p_x10 = (int32_t)((pa + 5U) / 10U);
      ok = true;
    }
    if (g_grove_joy_type != GROVE_JOY_V1_0x52) Wire.setClock(100000);
    return ok;
  }

  static void fmt_x10(char* out, int out_len, int32_t v) {
    if (v < 0) {
      int32_t av = -v;
      snprintf(out, (size_t)out_len, "-%d.%d", (int)(av / 10), (int)(av % 10));
    } else {
      snprintf(out, (size_t)out_len, "%d.%d", (int)(v / 10), (int)(v % 10));
    }
  }

  int ij_cmd_env(const char* args, char* reply, int reply_len) {
    ensure_pins_init();
    if (!reply || reply_len <= 0) return -1;
    char work[48];
    char* tok[4];
    int n = split_cmd_tokens(args, work, sizeof(work), tok, 4);
    if (n < 0 || n > 1) {
      snprintf(reply, (size_t)reply_len, "ERR: USE MJ ENV [T|H|P|T10|H10|P1]");
      return -1;
    }

    int mode = 0; // 0:ALL, 1:T, 2:H, 3:P, 4:T10, 5:H10, 6:P1
    if (n == 1) {
      if (strcasecmp(tok[0], "T") == 0 || strcmp(tok[0], "1") == 0) mode = 1;
      else if (strcasecmp(tok[0], "H") == 0 || strcmp(tok[0], "2") == 0) mode = 2;
      else if (strcasecmp(tok[0], "P") == 0 || strcmp(tok[0], "3") == 0) mode = 3;
      else if (strcasecmp(tok[0], "T10") == 0 || strcmp(tok[0], "4") == 0) mode = 4;
      else if (strcasecmp(tok[0], "H10") == 0 || strcmp(tok[0], "5") == 0) mode = 5;
      else if (strcasecmp(tok[0], "P1") == 0 || strcmp(tok[0], "6") == 0) mode = 6;
      else {
        snprintf(reply, (size_t)reply_len, "ERR: USE MJ ENV [T|H|P|T10|H10|P1]");
        return -1;
      }
    }

    wire_lock();
    bool was_begun = false;
    if (!wire_check_and_begin(reply, reply_len, &was_begun)) {
      wire_unlock();
      return -1;
    }

    bool has_t = false, has_h = false, has_p = false;
    int32_t t_x10 = 0, h_x10 = 0, p_x10 = 0;
    int32_t bmp_t = 0;

    // Read BMP280 first on a clean bus before DHT12 (slow soft-I2C MCU).
    if (read_bmp280_locked(0x76, &bmp_t, &p_x10)) {
      has_p = true;
    } else if (read_bmp280_locked(0x77, &bmp_t, &p_x10)) {
      has_p = true;
    }

    if (wire_probe(0x44) && read_sht30_locked(0x44, &t_x10, &h_x10)) {
      has_t = true;
      has_h = true;
    } else if (wire_probe(0x45) && read_sht30_locked(0x45, &t_x10, &h_x10)) {
      has_t = true;
      has_h = true;
    } else if (read_dht12_locked(&t_x10, &h_x10)) {
      has_t = true;
      has_h = true;
    }

    if (!has_t && has_p) {
      t_x10 = bmp_t;
      has_t = true;
    }

    if (!has_t && !has_h && !has_p) {
      if (!was_begun) Wire.end();
      wire_unlock();
      snprintf(reply, (size_t)reply_len, "ERR: NO ENV SENSOR");
      return -1;
    }
    g_wire_begun = true;
    wire_unlock();

    char ts[16], hs[16], ps[16];
    fmt_x10(ts, sizeof(ts), t_x10);
    fmt_x10(hs, sizeof(hs), h_x10);
    fmt_x10(ps, sizeof(ps), p_x10);

    if (mode == 1) {
      if (!has_t) { snprintf(reply, (size_t)reply_len, "ERR: NO TEMP"); return -1; }
      snprintf(reply, (size_t)reply_len, "%s", ts);
    } else if (mode == 2) {
      if (!has_h) { snprintf(reply, (size_t)reply_len, "ERR: NO HUM"); return -1; }
      snprintf(reply, (size_t)reply_len, "%s", hs);
    } else if (mode == 3) {
      if (!has_p) { snprintf(reply, (size_t)reply_len, "ERR: NO PRESS"); return -1; }
      snprintf(reply, (size_t)reply_len, "%s", ps);
    } else if (mode == 4) {
      if (!has_t) { snprintf(reply, (size_t)reply_len, "ERR: NO TEMP"); return -1; }
      snprintf(reply, (size_t)reply_len, "%d", (int)t_x10);
    } else if (mode == 5) {
      if (!has_h) { snprintf(reply, (size_t)reply_len, "ERR: NO HUM"); return -1; }
      snprintf(reply, (size_t)reply_len, "%d", (int)h_x10);
    } else if (mode == 6) {
      if (!has_p) { snprintf(reply, (size_t)reply_len, "ERR: NO PRESS"); return -1; }
      snprintf(reply, (size_t)reply_len, "%d", (int)((p_x10 + 5) / 10));
    } else {
      int pos = snprintf(reply, (size_t)reply_len, "ENV");
      if (has_t && pos < reply_len - 12) pos += snprintf(reply + pos, (size_t)(reply_len - pos), " T=%sC", ts);
      if (has_h && pos < reply_len - 12) pos += snprintf(reply + pos, (size_t)(reply_len - pos), " H=%s%%", hs);
      if (has_p && pos < reply_len - 16) pos += snprintf(reply + pos, (size_t)(reply_len - pos), " P=%shPa", ps);
    }
    return 0;
  }

  int ij_cmd_i2c(const char* args, char* reply, int reply_len) {
    if (!reply || reply_len <= 0) return -1;
    char work[64];
    char* tok[4];
    int n = split_cmd_tokens(args, work, sizeof(work), tok, 4);
    if (n < 0) {
      snprintf(reply, (size_t)reply_len, "ERR: USE MJ I2C [SCAN|ON|OFF]");
      return -1;
    }
    if (n == 1 && strcasecmp(tok[0], "OFF") == 0) {
      wire_lock();
      if (g_wire_begun) {
        Wire.end();
        g_wire_begun = false;
      }
      g_cardkb_present = false;
      g_grove_joy_type = GROVE_JOY_NONE;
      g_i2c_disabled = true;
      pinMode(IJ_I2C_SDA, INPUT);
      pinMode(IJ_I2C_SCL, INPUT);
      wire_unlock();
      snprintf(reply, (size_t)reply_len, "I2C OFF (G%d/G%d FREE)", IJ_I2C_SDA, IJ_I2C_SCL);
      return 0;
    }
    if (n == 1 && strcasecmp(tok[0], "ON") == 0) {
      if (is_pin_used_by_ext_lcd(IJ_I2C_SDA) || is_pin_used_by_ext_lcd(IJ_I2C_SCL)) {
        snprintf(reply, (size_t)reply_len, "ERR: I2C GPIO USED BY EXTLCD");
        return -1;
      }
      if (is_pin_used_by_ir(IJ_I2C_SDA) || is_pin_used_by_ir(IJ_I2C_SCL)) {
        snprintf(reply, (size_t)reply_len, "ERR: I2C GPIO USED BY IR");
        return -1;
      }
      if (is_pin_used_by_rgb(IJ_I2C_SDA) || is_pin_used_by_rgb(IJ_I2C_SCL)) {
        snprintf(reply, (size_t)reply_len, "ERR: I2C GPIO USED BY RGBPIN");
        return -1;
      }
      g_i2c_disabled = false;
      ij_cardkb_init();
      snprintf(reply, (size_t)reply_len, "I2C ON (SDA=%d SCL=%d%s)",
               IJ_I2C_SDA, IJ_I2C_SCL, g_cardkb_present ? " CARDKB" : "");
      return 0;
    }
    if (n == 0 || (n == 1 && strcasecmp(tok[0], "SCAN") == 0)) {
      if (n == 0 && g_i2c_disabled) {
        snprintf(reply, (size_t)reply_len, "I2C OFF (SDA=%d SCL=%d)", IJ_I2C_SDA, IJ_I2C_SCL);
        return 0;
      }
      wire_lock();
      bool was_begun = false;
      if (!wire_check_and_begin(reply, reply_len, &was_begun)) {
        wire_unlock();
        return -1;
      }
      int pos = snprintf(reply, (size_t)reply_len, "I2C (%d/%d):", IJ_I2C_SDA, IJ_I2C_SCL);
      int found = 0;
      for (uint8_t addr = 0x03; addr <= 0x77; addr++) {
        if (wire_probe(addr)) {
          found++;
          if (found <= 10 && pos < reply_len - 8) {
            pos += snprintf(reply + pos, (size_t)(reply_len - pos), " 0x%02X", addr);
          }
        }
      }
      if (found == 0) {
        snprintf(reply + pos, (size_t)((pos < reply_len) ? (reply_len - pos) : 0), " NONE");
        if (!was_begun) Wire.end();
      } else {
        if (found > 10 && pos < reply_len - 5) {
          snprintf(reply + pos, (size_t)(reply_len - pos), " ...");
        }
        g_wire_begun = true;
      }
      wire_unlock();
      return 0;
    }
    snprintf(reply, (size_t)reply_len, "ERR: USE MJ I2C [SCAN|ON|OFF]");
    return -1;
  }

  int ij_cmd_rgbpin(const char* args, char* reply, int reply_len) {
    ensure_pins_init();
    if (!reply || reply_len <= 0) return -1;
    char work[128];
    char* tok[8];
    int n = split_cmd_tokens(args, work, sizeof(work), tok, 8);
    if (n < 0) {
      snprintf(reply, (size_t)reply_len, "ERR: TOO MANY ARGS (MAX 2 PAIRS)");
      return -1;
    }
    if (n == 0) {
      if (g_rgb_override && g_rgb_seg_count == 2) {
        snprintf(reply, (size_t)reply_len, "RGBPIN %d %d %d %d",
                 g_rgb_segs[0].pin, g_rgb_segs[0].count,
                 g_rgb_segs[1].pin, g_rgb_segs[1].count);
      } else if (g_rgb_override && g_rgb_seg_count == 1) {
        snprintf(reply, (size_t)reply_len, "RGBPIN %d %d",
                 g_rgb_segs[0].pin, g_rgb_segs[0].count);
      } else {
#if IJ_LED_TYPE == IJ_LED_TYPE_RGB
        snprintf(reply, (size_t)reply_len, "RGBPIN DEFAULT %d %d", IJ_LED_PIN, IJ_LED_COUNT);
#else
        snprintf(reply, (size_t)reply_len, "RGBPIN OFF (VIRTUAL/GPIO)");
#endif
      }
      return 0;
    }
    if (n == 1 && (strcasecmp(tok[0], "RESET") == 0 || strcasecmp(tok[0], "DEFAULT") == 0 ||
                  strcasecmp(tok[0], "OFF") == 0 || strcmp(tok[0], "0") == 0)) {
      if (g_rgb_override) {
        blank_active_rgb_strips();
        for (int s = 0; s < g_rgb_seg_count; s++) {
          if (g_rgb_segs[s].pin >= 0) pinMode(g_rgb_segs[s].pin, INPUT);
        }
      }
      g_rgb_override = false;
      g_rgb_seg_count = 0;
      release_rmt_driver();
      snprintf(reply, (size_t)reply_len, "RGBPIN RESET OK");
      return 0;
    }
    if (n != 2 && n != 4) {
      snprintf(reply, (size_t)reply_len, "USE: MJ RGBPIN <gpio> <cnt> [<gpio2> <cnt2>] | RESET");
      return -1;
    }
    int pairs = n / 2;
    RgbSeg next_segs[kMaxRgbSegs];
    int total = 0;
    for (int i = 0; i < pairs; i++) {
      int pin = -1, cnt = 0;
      if (!parse_int_strict(tok[i * 2], &pin) || !parse_int_strict(tok[i * 2 + 1], &cnt)) {
        snprintf(reply, (size_t)reply_len, "ERR: BAD NUMBER IN RGBPIN");
        return -1;
      }
      if (!is_valid_output_gpio(pin)) {
        snprintf(reply, (size_t)reply_len, "ERR: INVALID RGB OUTPUT GPIO %d", pin);
        return -1;
      }
      if (is_pin_used_by_ext_lcd(pin)) {
        snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY EXTLCD", pin);
        return -1;
      }
      if (is_pin_used_by_ir(pin)) {
        snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY IR", pin);
        return -1;
      }
      if (is_pin_used_by_faces(pin)) {
        snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY FACES", pin);
        return -1;
      }
      if (g_uart1_begun && (pin == g_uart_tx_pin || pin == g_uart_rx_pin)) {
        snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY UART", pin);
        return -1;
      }
      for (int o = 0; o < 6; o++) {
        if (g_out_active[o] && g_out_pins[o] == pin) {
          snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY OUT%d", pin, o + 1);
          return -1;
        }
      }
      if (cnt < 1 || cnt > kMaxRgbTotal || total + cnt > kMaxRgbTotal) {
        snprintf(reply, (size_t)reply_len, "ERR: LED COUNT MUST BE 1..%d", kMaxRgbTotal);
        return -1;
      }
      next_segs[i].pin = pin;
      next_segs[i].count = cnt;
      total += cnt;
    }
    if (pairs == 2 && next_segs[0].pin == next_segs[1].pin) {
      snprintf(reply, (size_t)reply_len, "ERR: DUPLICATE RGB GPIO %d", next_segs[0].pin);
      return -1;
    }
    if (!ensure_rmt_installed(next_segs[0].pin)) {
      snprintf(reply, (size_t)reply_len, "ERR: RMT INIT FAILED ON GPIO %d", next_segs[0].pin);
      return -1;
    }
    if (g_rgb_override) {
      for (int s = 0; s < g_rgb_seg_count; s++) {
        blank_rgb_strip(g_rgb_segs[s].pin, g_rgb_segs[s].count);
        bool kept = false;
        for (int j = 0; j < pairs; j++) {
          if (next_segs[j].pin == g_rgb_segs[s].pin) kept = true;
        }
        if (!kept && g_rgb_segs[s].pin >= 0) {
          pinMode(g_rgb_segs[s].pin, INPUT);
        }
      }
    }
    for (int i = 0; i < pairs; i++) {
      g_rgb_segs[i] = next_segs[i];
    }
    g_rgb_seg_count = pairs;
    g_rgb_override = true;
    if (pairs == 2) {
      snprintf(reply, (size_t)reply_len, "RGBPIN OK (%dx%d + %dx%d)",
               g_rgb_segs[0].pin, g_rgb_segs[0].count, g_rgb_segs[1].pin, g_rgb_segs[1].count);
    } else {
      snprintf(reply, (size_t)reply_len, "RGBPIN OK (%dx%d)", g_rgb_segs[0].pin, g_rgb_segs[0].count);
    }
    return 0;
  }

  int ij_cmd_pin(const char* args, char* reply, int reply_len) {
    ensure_pins_init();
    if (!reply || reply_len <= 0) return -1;
    char work[320];
    char* tok[44];
    int n = split_cmd_tokens(args, work, sizeof(work), tok, 44);
    if (n < 0) {
      snprintf(reply, (size_t)reply_len, "ERR: TOO MANY ARGS IN MJ PIN");
      return -1;
    }
    if (n == 0) {
      snprintf(reply, (size_t)reply_len,
               "OUT:%d,%d,%d,%d,%d,%d IN:%d,%d,%d,%d\nANA:%d,%d,%d,%d,%d,%d UART:%d/%d",
               g_out_pins[0], g_out_pins[1], g_out_pins[2], g_out_pins[3], g_out_pins[4], g_out_pins[5],
               g_in_pins[0], g_in_pins[1], g_in_pins[2], g_in_pins[3],
               g_ana_pins[0], g_ana_pins[1], g_ana_pins[2], g_ana_pins[3], g_ana_pins[4], g_ana_pins[5],
               g_uart_tx_pin, g_uart_rx_pin);
      return 0;
    }
    if (n == 1 && (strcasecmp(tok[0], "RESET") == 0 || strcasecmp(tok[0], "DEFAULT") == 0)) {
      for (int i = 0; i < 6; i++) {
        release_out_pin(i);
      }
      init_default_pins();
      ij_io_init();
      if (g_uart1_begun) {
        Serial1.end();
        Serial1.begin(g_uart1_baud, SERIAL_8N1, g_uart_rx_pin, g_uart_tx_pin);
      }
      snprintf(reply, (size_t)reply_len, "PIN RESET OK");
      return 0;
    }

    uint8_t tmp_out[6];
    uint8_t tmp_in[4];
    bool tmp_in_ovr[4];
    uint8_t tmp_ana[6];
    bool tmp_ana_ovr[6];
    bool set_out[6] = {false};
    bool set_in[4] = {false};
    bool set_ana[6] = {false};
    bool set_uart = false;
    memcpy(tmp_out, g_out_pins, sizeof(tmp_out));
    memcpy(tmp_in, g_in_pins, sizeof(tmp_in));
    memcpy(tmp_in_ovr, g_in_override, sizeof(tmp_in_ovr));
    memcpy(tmp_ana, g_ana_pins, sizeof(tmp_ana));
    memcpy(tmp_ana_ovr, g_ana_override, sizeof(tmp_ana_ovr));
    int tmp_tx = g_uart_tx_pin;
    int tmp_rx = g_uart_rx_pin;

    int i = 0;
    while (i < n) {
      const char* k = tok[i];
      if (strncasecmp(k, "OUT", 3) == 0 && k[3] >= '1' && k[3] <= '6' && k[4] == '\0') {
        if (i + 1 >= n) { snprintf(reply, (size_t)reply_len, "ERR: MISSING GPIO FOR %s", k); return -1; }
        int p = -1;
        if (!parse_int_strict(tok[i + 1], &p) || !is_valid_output_gpio(p)) {
          snprintf(reply, (size_t)reply_len, "ERR: INVALID %s GPIO %s", k, tok[i + 1]);
          return -1;
        }
        int idx = k[3] - '1';
        tmp_out[idx] = (uint8_t)p;
        set_out[idx] = true;
        i += 2;
      } else if (strncasecmp(k, "IN", 2) == 0 && k[2] >= '1' && k[2] <= '4' && k[3] == '\0') {
        if (i + 1 >= n) { snprintf(reply, (size_t)reply_len, "ERR: MISSING GPIO FOR %s", k); return -1; }
        int p = -1;
        if (!parse_int_strict(tok[i + 1], &p) || !is_valid_input_gpio(p)) {
          snprintf(reply, (size_t)reply_len, "ERR: INVALID %s GPIO %s", k, tok[i + 1]);
          return -1;
        }
        int idx = k[2] - '1';
        tmp_in[idx] = (uint8_t)p;
        tmp_in_ovr[idx] = true;
        set_in[idx] = true;
        i += 2;
      } else if (strncasecmp(k, "ANA", 3) == 0 && k[3] >= '0' && k[3] <= '5' && k[4] == '\0') {
        if (i + 1 >= n) { snprintf(reply, (size_t)reply_len, "ERR: MISSING GPIO FOR %s", k); return -1; }
        int p = -1;
        if (!parse_int_strict(tok[i + 1], &p) || !is_valid_ana_gpio(p)) {
          snprintf(reply, (size_t)reply_len, "ERR: INVALID %s GPIO %s", k, tok[i + 1]);
          return -1;
        }
        int idx = k[3] - '0';
        tmp_ana[idx] = (uint8_t)p;
        tmp_ana_ovr[idx] = true;
        set_ana[idx] = true;
        i += 2;
      } else if (strcasecmp(k, "UART") == 0) {
        if (i + 2 >= n) { snprintf(reply, (size_t)reply_len, "ERR: USE UART <tx> <rx>"); return -1; }
        int tx = -1, rx = -1;
        if (!parse_int_strict(tok[i + 1], &tx) || !parse_int_strict(tok[i + 2], &rx) ||
            !is_valid_output_gpio(tx) || !is_valid_input_gpio(rx) || tx == rx) {
          snprintf(reply, (size_t)reply_len, "ERR: INVALID UART %s %s", tok[i + 1], tok[i + 2]);
          return -1;
        }
        tmp_tx = tx;
        tmp_rx = rx;
        set_uart = true;
        i += 3;
      } else {
        snprintf(reply, (size_t)reply_len, "ERR: UNKNOWN PIN KEY %s", k);
        return -1;
      }
    }

    for (int idx = 0; idx < 6; idx++) {
      if (set_out[idx]) {
        int p = tmp_out[idx];
        if (is_pin_used_by_rgb(p)) {
          snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY RGBPIN", p);
          return -1;
        }
        if (is_pin_used_by_ext_lcd(p)) {
          snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY EXTLCD", p);
          return -1;
        }
        if (is_pin_used_by_ir(p)) {
          snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY IR", p);
          return -1;
        }
        if (is_pin_used_by_faces(p)) {
          snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY FACES", p);
          return -1;
        }
        if ((set_uart || g_uart1_begun) && (p == tmp_tx || p == tmp_rx)) {
          snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY UART", p);
          return -1;
        }
        for (int j = 0; j < 6; j++) {
          if (j != idx && set_out[j] && tmp_out[j] == p) {
            snprintf(reply, (size_t)reply_len, "ERR: DUPLICATE OUT GPIO %d", p);
            return -1;
          }
        }
      }
      if (set_ana[idx]) {
        int p = tmp_ana[idx];
        if (is_pin_used_by_rgb(p)) {
          snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY RGBPIN", p);
          return -1;
        }
        if (is_pin_used_by_ext_lcd(p)) {
          snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY EXTLCD", p);
          return -1;
        }
        if (is_pin_used_by_ir(p)) {
          snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY IR", p);
          return -1;
        }
        if (is_pin_used_by_faces(p)) {
          snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY FACES", p);
          return -1;
        }
        if ((set_uart || g_uart1_begun) && (p == tmp_tx || p == tmp_rx)) {
          snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY UART", p);
          return -1;
        }
        for (int o = 0; o < 6; o++) {
          if ((set_out[o] || g_out_active[o]) && tmp_out[o] == p) {
            snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY OUT%d", p, o + 1);
            return -1;
          }
        }
      }
    }
    for (int idx = 0; idx < 4; idx++) {
      if (set_in[idx]) {
        int p = tmp_in[idx];
        if (is_pin_used_by_rgb(p)) {
          snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY RGBPIN", p);
          return -1;
        }
        if (is_pin_used_by_ext_lcd(p)) {
          snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY EXTLCD", p);
          return -1;
        }
        if (is_pin_used_by_ir(p)) {
          snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY IR", p);
          return -1;
        }
        if (is_pin_used_by_faces(p)) {
          snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY FACES", p);
          return -1;
        }
        if ((set_uart || g_uart1_begun) && (p == tmp_tx || p == tmp_rx)) {
          snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY UART", p);
          return -1;
        }
      }
    }
    if (set_uart) {
      if (is_pin_used_by_rgb(tmp_tx) || is_pin_used_by_rgb(tmp_rx)) {
        snprintf(reply, (size_t)reply_len, "ERR: UART GPIO USED BY RGBPIN");
        return -1;
      }
      if (is_pin_used_by_ext_lcd(tmp_tx) || is_pin_used_by_ext_lcd(tmp_rx)) {
        snprintf(reply, (size_t)reply_len, "ERR: UART GPIO USED BY EXTLCD");
        return -1;
      }
      if (is_pin_used_by_ir(tmp_tx) || is_pin_used_by_ir(tmp_rx)) {
        snprintf(reply, (size_t)reply_len, "ERR: UART GPIO USED BY IR");
        return -1;
      }
      if (is_pin_used_by_faces(tmp_tx) || is_pin_used_by_faces(tmp_rx)) {
        snprintf(reply, (size_t)reply_len, "ERR: UART GPIO USED BY FACES");
        return -1;
      }
      for (int o = 0; o < 6; o++) {
        if (g_out_active[o] && (g_out_pins[o] == tmp_tx || g_out_pins[o] == tmp_rx)) {
          snprintf(reply, (size_t)reply_len, "ERR: UART GPIO USED BY OUT%d", o + 1);
          return -1;
        }
      }
    }

    for (int idx = 0; idx < 6; idx++) {
      if (g_out_pins[idx] != tmp_out[idx]) {
        release_out_pin(idx);
        g_out_pins[idx] = tmp_out[idx];
      }
      g_ana_pins[idx] = tmp_ana[idx];
      g_ana_override[idx] = tmp_ana_ovr[idx];
    }
    for (int idx = 0; idx < 4; idx++) {
      if (g_in_pins[idx] != tmp_in[idx] || g_in_override[idx] != tmp_in_ovr[idx]) {
        g_in_pins[idx] = tmp_in[idx];
        g_in_override[idx] = tmp_in_ovr[idx];
        if (!is_pin_used_by_wire(g_in_pins[idx]) && !is_pin_used_by_ext_lcd(g_in_pins[idx]) &&
            !is_pin_used_by_ir(g_in_pins[idx]) && !is_pin_used_by_faces(g_in_pins[idx])) {
          pinMode(g_in_pins[idx], in_pin_mode(g_in_pins[idx]));
        }
      }
    }
    if (g_uart_tx_pin != tmp_tx || g_uart_rx_pin != tmp_rx) {
      g_uart_tx_pin = tmp_tx;
      g_uart_rx_pin = tmp_rx;
      if (g_uart1_begun) {
        Serial1.end();
        Serial1.begin(g_uart1_baud, SERIAL_8N1, g_uart_rx_pin, g_uart_tx_pin);
      }
    }
    snprintf(reply, (size_t)reply_len, "PIN OK");
    return 0;
  }

  static bool parse_hex_u32(const char* s, uint32_t* out) {
    if (!s || !*s) return false;
    if (s[0] == '#') s++;
    else if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    size_t len = strlen(s);
    if (len == 0 || len > 8) return false;
    for (size_t i = 0; i < len; i++) {
      if (!isxdigit((unsigned char)s[i])) return false;
    }
    char* end = NULL;
    unsigned long v = strtoul(s, &end, 16);
    if (!end || *end != '\0') return false;
    *out = (uint32_t)v;
    return true;
  }

  static bool check_ir_pin_free(int p, bool is_out, char* reply, int reply_len) {
    if (p < 0) return true;
    if (is_pin_used_by_ext_lcd(p)) {
      snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY EXTLCD", p);
      return false;
    }
    if (is_pin_used_by_wire(p)) {
      snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY I2C", p);
      return false;
    }
    if (is_pin_used_by_rgb(p)) {
      snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY RGBPIN", p);
      return false;
    }
    if (is_pin_used_by_faces(p)) {
      snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY FACES", p);
      return false;
    }
    if (g_uart1_begun && (p == g_uart_tx_pin || p == g_uart_rx_pin)) {
      snprintf(reply, (size_t)reply_len, "ERR: GPIO %d USED BY UART", p);
      return false;
    }
    (void)is_out;
    return true;
  }

  static bool ir_send_rmt_items(const rmt_item32_t* items, int count, uint32_t carrier_hz,
                                int repeats, int gap_ms, char* reply, int reply_len) {
    if (g_ir_tx_pin < 0) {
      snprintf(reply, (size_t)reply_len, "ERR: NO IR TX PIN (USE MJ IR PIN)");
      return false;
    }
    if (!check_ir_pin_free(g_ir_tx_pin, true, reply, reply_len)) return false;
    if (!items || count <= 0) {
      snprintf(reply, (size_t)reply_len, "ERR: EMPTY IR DATA");
      return false;
    }

    const rmt_channel_t tx_ch = RMT_CHANNEL_1;
    rmt_config_t cfg = RMT_DEFAULT_CONFIG_TX((gpio_num_t)g_ir_tx_pin, tx_ch);
    cfg.clk_div = 80;
    cfg.tx_config.carrier_en = true;
    cfg.tx_config.carrier_freq_hz = carrier_hz;
    cfg.tx_config.carrier_duty_percent = 33;
    cfg.tx_config.carrier_level = g_ir_inv ? RMT_CARRIER_LEVEL_LOW : RMT_CARRIER_LEVEL_HIGH;
    cfg.tx_config.idle_output_en = true;
    cfg.tx_config.idle_level = g_ir_inv ? RMT_IDLE_LEVEL_HIGH : RMT_IDLE_LEVEL_LOW;
    if (rmt_config(&cfg) != ESP_OK || rmt_driver_install(tx_ch, 0, 0) != ESP_OK) {
      snprintf(reply, (size_t)reply_len, "ERR: IR TX RMT INIT");
      return false;
    }
    esp_err_t werr = ESP_OK;
    for (int r = 0; r < repeats; r++) {
      werr = rmt_write_items(tx_ch, items, (uint32_t)count, true);
      if (werr != ESP_OK) break;
      if (r + 1 < repeats && gap_ms > 0) delay((uint32_t)gap_ms);
    }
    rmt_driver_uninstall(tx_ch);
    digitalWrite(g_ir_tx_pin, g_ir_inv ? HIGH : LOW);
    pinMode(g_ir_tx_pin, OUTPUT);
    if (werr != ESP_OK) {
      snprintf(reply, (size_t)reply_len, "ERR: IR TX FAIL");
      return false;
    }
    return true;
  }

  static void ir_store_pairs(const uint16_t* m, const uint16_t* s, int cnt, uint32_t carrier_hz, const char* label) {
    if (cnt > kMaxIrRawPairs) cnt = kMaxIrRawPairs;
    for (int i = 0; i < cnt; i++) {
      g_ir_raw_m[i] = m[i];
      g_ir_raw_s[i] = s[i];
    }
    g_ir_raw_cnt = cnt;
    g_ir_raw_carrier = carrier_hz;
    snprintf(g_ir_last_label, sizeof(g_ir_last_label), "%s", label ? label : "NONE");
  }

  static bool ir_send_pairs(const uint16_t* m, const uint16_t* s, int cnt, uint32_t carrier_hz,
                            int repeats, int gap_ms, char* reply, int reply_len) {
    if (cnt <= 0 || cnt > kMaxIrRawPairs) {
      snprintf(reply, (size_t)reply_len, "ERR: INVALID IR LENGTH");
      return false;
    }
    rmt_item32_t items[kMaxIrRawPairs];
    uint32_t on_lvl = g_ir_inv ? 0u : 1u;
    uint32_t off_lvl = g_ir_inv ? 1u : 0u;
    for (int i = 0; i < cnt; i++) {
      items[i].duration0 = m[i];
      items[i].level0 = on_lvl;
      items[i].duration1 = s[i];
      items[i].level1 = off_lvl;
    }
    return ir_send_rmt_items(items, cnt, carrier_hz, repeats, gap_ms, reply, reply_len);
  }

  static bool ir_send_nec(uint32_t code, char* reply, int reply_len) {
    uint16_t m[34], s[34];
    m[0] = 9000; s[0] = 4500;
    for (int i = 0; i < 32; i++) {
      bool one = ((code >> (31 - i)) & 1u) != 0;
      m[1 + i] = 560;
      s[1 + i] = one ? 1690 : 560;
    }
    m[33] = 560; s[33] = 0;
    if (!ir_send_pairs(m, s, 34, 38000, 1, 0, reply, reply_len)) return false;
    char lbl[40];
    snprintf(lbl, sizeof(lbl), "NEC %08lX", (unsigned long)code);
    ir_store_pairs(m, s, 34, 38000, lbl);
    return true;
  }

  static bool ir_send_aeha(const uint8_t* bytes, int nbytes, char* reply, int reply_len) {
    if (nbytes < 1 || nbytes > 24) {
      snprintf(reply, (size_t)reply_len, "ERR: AEHA LEN MUST BE 1..24 BYTES");
      return false;
    }
    int nbits = nbytes * 8;
    int cnt = 1 + nbits + 1; // <= 194 <= kMaxIrRawPairs (196)
    uint16_t m[kMaxIrRawPairs], s[kMaxIrRawPairs];
    m[0] = 3400; s[0] = 1700;
    for (int b = 0; b < nbits; b++) {
      bool one = ((bytes[b / 8] >> (7 - (b % 8))) & 1u) != 0;
      m[1 + b] = 425;
      s[1 + b] = one ? 1275 : 425;
    }
    m[1 + nbits] = 425; s[1 + nbits] = 0;
    if (!ir_send_pairs(m, s, cnt, 38000, 1, 0, reply, reply_len)) return false;
    char lbl[64];
    int pos = snprintf(lbl, sizeof(lbl), "AEHA ");
    for (int i = 0; i < nbytes && pos < (int)sizeof(lbl) - 3; i++) {
      pos += snprintf(lbl + pos, sizeof(lbl) - (size_t)pos, "%02X", bytes[i]);
    }
    ir_store_pairs(m, s, cnt, 38000, lbl);
    return true;
  }

  static bool ir_send_sony(uint32_t code, int nbits, char* reply, int reply_len) {
    if (nbits != 12 && nbits != 15 && nbits != 20) {
      snprintf(reply, (size_t)reply_len, "ERR: SONY BITS MUST BE 12, 15, OR 20");
      return false;
    }
    int cnt = 1 + nbits;
    uint16_t m[24], s[24];
    m[0] = 2400; s[0] = 600;
    for (int i = 0; i < nbits; i++) {
      bool one = ((code >> (nbits - 1 - i)) & 1u) != 0;
      m[1 + i] = one ? 1200 : 600;
      s[1 + i] = (i + 1 < nbits) ? 600 : 0;
    }
    if (!ir_send_pairs(m, s, cnt, 40000, 3, 25, reply, reply_len)) return false;
    char lbl[40];
    snprintf(lbl, sizeof(lbl), "SONY %lX (%d)", (unsigned long)code, nbits);
    ir_store_pairs(m, s, cnt, 40000, lbl);
    return true;
  }

  static bool parse_hex_bytes(const char* hex, uint8_t* out, int max_bytes, int* out_len) {
    size_t len = hex ? strlen(hex) : 0;
    if (len < 2 || (len % 2) != 0 || (int)(len / 2) > max_bytes) return false;
    for (size_t i = 0; i < len; i += 2) {
      if (!isxdigit((unsigned char)hex[i]) || !isxdigit((unsigned char)hex[i + 1])) return false;
      char bstr[3] = { hex[i], hex[i + 1], '\0' };
      out[i / 2] = (uint8_t)strtoul(bstr, NULL, 16);
    }
    *out_len = (int)(len / 2);
    return true;
  }

  // Status: -1=err, 0=timeout, 1=NEC, 2=AEHA, 3=SONY, 4=RAW
  static int ir_recv_frame(int timeout_ms, char* decoded, int decoded_len, char* reply, int reply_len) {
    if (g_ir_rx_pin < 0) {
      snprintf(reply, (size_t)reply_len, "ERR: NO IR RX PIN (USE MJ IR PIN)");
      return -1;
    }
    if (!check_ir_pin_free(g_ir_rx_pin, false, reply, reply_len)) return -1;

#if defined(CONFIG_IDF_TARGET_ESP32S3)
    const rmt_channel_t rx_ch = RMT_CHANNEL_4;
    const uint8_t rx_blocks = 3;
#elif defined(CONFIG_IDF_TARGET_ESP32C3)
    const rmt_channel_t rx_ch = RMT_CHANNEL_2;
    const uint8_t rx_blocks = 2;
#else
    const rmt_channel_t rx_ch = RMT_CHANNEL_2;
    const uint8_t rx_blocks = 4;
#endif
    pinMode(g_ir_rx_pin, INPUT_PULLUP);
    rmt_config_t cfg = RMT_DEFAULT_CONFIG_RX((gpio_num_t)g_ir_rx_pin, rx_ch);
    cfg.clk_div = 80;
    cfg.mem_block_num = rx_blocks;
    cfg.rx_config.filter_en = true;
    cfg.rx_config.filter_ticks_thresh = 200;
    cfg.rx_config.idle_threshold = 12000;
    if (rmt_config(&cfg) != ESP_OK || rmt_driver_install(rx_ch, 4096, 0) != ESP_OK) {
      snprintf(reply, (size_t)reply_len, "ERR: IR RX RMT INIT");
      return -1;
    }
    RingbufHandle_t rb = NULL;
    if (rmt_get_ringbuf_handle(rx_ch, &rb) != ESP_OK || !rb) {
      rmt_driver_uninstall(rx_ch);
      snprintf(reply, (size_t)reply_len, "ERR: IR RX RINGBUF");
      return -1;
    }
    rmt_rx_start(rx_ch, true);

    int status = 0;
    uint32_t t0 = millis();
    while ((int)(millis() - t0) < timeout_ms) {
      int rem = timeout_ms - (int)(millis() - t0);
      if (rem < 10) rem = 10;
      size_t rx_size = 0;
      rmt_item32_t* items = (rmt_item32_t*)xRingbufferReceive(rb, &rx_size, pdMS_TO_TICKS(rem));
      if (!items) break;
      int cnt = (int)(rx_size / sizeof(rmt_item32_t));
      if (cnt >= 6) {
        int d0 = (int)items[0].duration0;
        int d1 = (int)items[0].duration1;
        uint16_t raw_m[kMaxIrRawPairs], raw_s[kMaxIrRawPairs];
        int raw_cnt = (cnt > kMaxIrRawPairs) ? kMaxIrRawPairs : cnt;
        for (int i = 0; i < raw_cnt; i++) {
          raw_m[i] = (uint16_t)items[i].duration0;
          raw_s[i] = (uint16_t)items[i].duration1;
        }

        // 1. Check NEC (9000/4500us + 32 bits)
        if (cnt >= 34 && d0 >= 7000 && d0 <= 11000 && d1 >= 3500 && d1 <= 5500) {
          uint32_t code = 0;
          bool ok = true;
          for (int i = 0; i < 32; i++) {
            int m = (int)items[1 + i].duration0;
            int s = (int)items[1 + i].duration1;
            if (m < 250 || m > 950 || s < 250 || s > 2500) { ok = false; break; }
            code = (code << 1) | ((s >= 1050) ? 1u : 0u);
          }
          if (ok) {
            snprintf(decoded, (size_t)decoded_len, "NEC %08lX", (unsigned long)code);
            ir_store_pairs(raw_m, raw_s, raw_cnt, 38000, decoded);
            status = 1;
            vRingbufferReturnItem(rb, items);
            break;
          }
        }

        // 2. Check AEHA (3400/1700us + 16..192 bits byte-aligned)
        if (cnt >= 18 && d0 >= 2500 && d0 <= 4500 && d1 >= 1100 && d1 <= 2500) {
          uint8_t bytes[24] = {0};
          int nbits = 0;
          bool ok = true;
          for (int i = 1; i < cnt; i++) {
            int m = (int)items[i].duration0;
            int s = (int)items[i].duration1;
            if (m < 200 || m > 800) { ok = false; break; }
            if (s == 0 || s > 3000) break; // stop pulse or inter-frame gap
            if (s < 200 || s > 2200) { ok = false; break; }
            if (nbits < 192) {
              if (s >= 800) bytes[nbits / 8] |= (uint8_t)(1u << (7 - (nbits % 8)));
              nbits++;
            } else {
              ok = false;
              break;
            }
          }
          if (ok && nbits >= 16 && (nbits % 8) == 0) {
            int nbytes = nbits / 8;
            int pos = snprintf(decoded, (size_t)decoded_len, "AEHA ");
            for (int i = 0; i < nbytes && pos < decoded_len - 3; i++) {
              pos += snprintf(decoded + pos, (size_t)(decoded_len - pos), "%02X", bytes[i]);
            }
            ir_store_pairs(raw_m, raw_s, raw_cnt, 38000, decoded);
            status = 2;
            vRingbufferReturnItem(rb, items);
            break;
          }
        }

        // 3. Check SONY SIRC (2400/600us + 12/15/20 bits)
        if (cnt >= 13 && d0 >= 1900 && d0 <= 3000 && d1 >= 350 && d1 <= 950) {
          uint32_t code = 0;
          int nbits = 0;
          bool ok = true;
          for (int i = 1; i < cnt; i++) {
            int m = (int)items[i].duration0;
            int s = (int)items[i].duration1;
            if (m < 350 || m > 1600) { ok = false; break; }
            if (nbits >= 20) { ok = false; break; }
            code = (code << 1) | ((m >= 900) ? 1u : 0u);
            nbits++;
            if (s == 0 || s > 3000) break;
            if (s < 300 || s > 950) { ok = false; break; }
          }
          if (ok && (nbits == 12 || nbits == 15 || nbits == 20)) {
            snprintf(decoded, (size_t)decoded_len, "SONY %lX %d", (unsigned long)code, nbits);
            ir_store_pairs(raw_m, raw_s, raw_cnt, 40000, decoded);
            status = 3;
            vRingbufferReturnItem(rb, items);
            break;
          }
        }

        // 4. Fallback RAW frame
        snprintf(decoded, (size_t)decoded_len, "RAW %d (%d,%d)", cnt, d0, d1);
        ir_store_pairs(raw_m, raw_s, raw_cnt, 38000, decoded);
        status = 4;
        vRingbufferReturnItem(rb, items);
        break;
      }
      vRingbufferReturnItem(rb, items);
    }
    rmt_rx_stop(rx_ch);
    rmt_driver_uninstall(rx_ch);
    return status;
  }

  int ij_cmd_ir(const char* args, char* reply, int reply_len) {
    if (!reply || reply_len <= 0) return -1;
    char work[384];
    char* tok[68];
    int n = split_cmd_tokens(args, work, sizeof(work), tok, 68);
    if (n < 0) {
      snprintf(reply, (size_t)reply_len, "ERR: TOO MANY ARGS IN MJ IR");
      return -1;
    }
    if (n == 0) {
      snprintf(reply, (size_t)reply_len, "IR TX=%d RX=%d INV=%d LAST=%s",
               g_ir_tx_pin, g_ir_rx_pin, g_ir_inv ? 1 : 0, g_ir_last_label);
      return 0;
    }
    if (n == 1 && (strcasecmp(tok[0], "DEFAULT") == 0 || strcasecmp(tok[0], "RESET") == 0)) {
      g_ir_tx_pin = IJ_IR_TX_PIN;
      g_ir_rx_pin = IJ_IR_RX_PIN;
      g_ir_inv = (IJ_IR_TX_ACTIVE_LOW != 0);
      g_ir_custom_pins = false;
      snprintf(reply, (size_t)reply_len, "IR DEFAULT TX=%d RX=%d INV=%d",
               g_ir_tx_pin, g_ir_rx_pin, g_ir_inv ? 1 : 0);
      return 0;
    }
    if (n == 1 && strcasecmp(tok[0], "GROVE") == 0) {
      // M5Stack Port.A (HY2.0-4P): Yellow = SDA (Unit IR TX), White = SCL (Unit IR RX)
      if (!check_ir_pin_free(IJ_I2C_SDA, true, reply, reply_len) ||
          !check_ir_pin_free(IJ_I2C_SCL, false, reply, reply_len)) {
        return -1;
      }
      if (!is_valid_output_gpio(IJ_I2C_SDA) || !is_valid_input_gpio(IJ_I2C_SCL)) {
        snprintf(reply, (size_t)reply_len, "ERR: GROVE PINS %d/%d INVALID", IJ_I2C_SDA, IJ_I2C_SCL);
        return -1;
      }
      g_ir_tx_pin = IJ_I2C_SDA;
      g_ir_rx_pin = IJ_I2C_SCL;
      g_ir_inv = false;
      g_ir_custom_pins = true;
      snprintf(reply, (size_t)reply_len, "IR GROVE TX=%d RX=%d", g_ir_tx_pin, g_ir_rx_pin);
      return 0;
    }
    if (strcasecmp(tok[0], "PIN") == 0) {
      if (n < 2 || n > 4) {
        snprintf(reply, (size_t)reply_len, "ERR: USE MJ IR PIN <tx> [<rx> [<inv>]]");
        return -1;
      }
      int tx = -1, rx = -1, inv = 0;
      if (!parse_int_strict(tok[1], &tx) || (tx >= 0 && !is_valid_output_gpio(tx))) {
        snprintf(reply, (size_t)reply_len, "ERR: INVALID IR TX %s", tok[1]);
        return -1;
      }
      if (n >= 3) {
        if (!parse_int_strict(tok[2], &rx) || (rx >= 0 && !is_valid_input_gpio(rx))) {
          snprintf(reply, (size_t)reply_len, "ERR: INVALID IR RX %s", tok[2]);
          return -1;
        }
      }
      if (n >= 4 && !parse_int_strict(tok[3], &inv)) {
        snprintf(reply, (size_t)reply_len, "ERR: INVALID IR INV %s", tok[3]);
        return -1;
      }
      if (tx >= 0 && rx >= 0 && tx == rx) {
        snprintf(reply, (size_t)reply_len, "ERR: IR TX == RX");
        return -1;
      }
      if (!check_ir_pin_free(tx, true, reply, reply_len) ||
          !check_ir_pin_free(rx, false, reply, reply_len)) {
        return -1;
      }
      g_ir_tx_pin = tx;
      g_ir_rx_pin = rx;
      g_ir_inv = (inv != 0);
      g_ir_custom_pins = true;
      snprintf(reply, (size_t)reply_len, "IR PIN TX=%d RX=%d INV=%d",
               g_ir_tx_pin, g_ir_rx_pin, g_ir_inv ? 1 : 0);
      return 0;
    }
    if (strcasecmp(tok[0], "RX") == 0) {
      int timeout_ms = 3000;
      if (n >= 2) {
        if (!parse_int_strict(tok[1], &timeout_ms)) {
          snprintf(reply, (size_t)reply_len, "ERR: INVALID RX TIMEOUT");
          return -1;
        }
        if (timeout_ms < 100) timeout_ms = 100;
        if (timeout_ms > 10000) timeout_ms = 10000;
      }
      char decoded[72] = {0};
      int st = ir_recv_frame(timeout_ms, decoded, sizeof(decoded), reply, reply_len);
      if (st < 0) return -1;
      if (st == 0) {
        snprintf(reply, (size_t)reply_len, "IR NONE");
      } else {
        snprintf(reply, (size_t)reply_len, "IR %s", decoded);
      }
      return 0;
    }
    if (n == 1 && strcasecmp(tok[0], "REPLAY") == 0) {
      if (g_ir_raw_cnt <= 0) {
        snprintf(reply, (size_t)reply_len, "ERR: NO IR FRAME STORED");
        return -1;
      }
      if (!ir_send_pairs(g_ir_raw_m, g_ir_raw_s, g_ir_raw_cnt, g_ir_raw_carrier, 1, 0, reply, reply_len)) {
        return -1;
      }
      snprintf(reply, (size_t)reply_len, "IR REPLAY %s", g_ir_last_label);
      return 0;
    }
    if (strcasecmp(tok[0], "AEHA") == 0 && n >= 2) {
      char cat[64] = {0};
      size_t pos = 0;
      for (int i = 1; i < n; i++) {
        const char* p = tok[i];
        if (p[0] == '#') p++;
        else if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
        size_t l = strlen(p);
        if (pos + l >= sizeof(cat)) {
          snprintf(reply, (size_t)reply_len, "ERR: AEHA TOO LONG (MAX 24B)");
          return -1;
        }
        memcpy(cat + pos, p, l);
        pos += l;
      }
      cat[pos] = '\0';
      uint8_t bytes[24];
      int nbytes = 0;
      if (!parse_hex_bytes(cat, bytes, 24, &nbytes) || !ir_send_aeha(bytes, nbytes, reply, reply_len)) {
        if (strncmp(reply, "ERR:", 4) != 0) snprintf(reply, (size_t)reply_len, "ERR: USE MJ IR AEHA <hexBytes>");
        return -1;
      }
      snprintf(reply, (size_t)reply_len, "IR TX %s", g_ir_last_label);
      return 0;
    }
    if (strcasecmp(tok[0], "SONY") == 0 && (n == 2 || n == 3)) {
      uint32_t code = 0;
      if (!parse_hex_u32(tok[1], &code)) {
        snprintf(reply, (size_t)reply_len, "ERR: USE MJ IR SONY <hex> [12|15|20]");
        return -1;
      }
      int bits = (code <= 0xFFFu) ? 12 : ((code <= 0x7FFFu) ? 15 : 20);
      if (n == 3 && !parse_int_strict(tok[2], &bits)) {
        snprintf(reply, (size_t)reply_len, "ERR: INVALID SONY BITS");
        return -1;
      }
      if (!ir_send_sony(code, bits, reply, reply_len)) return -1;
      snprintf(reply, (size_t)reply_len, "IR TX %s", g_ir_last_label);
      return 0;
    }
    if (strcasecmp(tok[0], "RAW") == 0 && n >= 3) {
      int pairs = (n - 1) / 2;
      if (((n - 1) % 2) == 1) {
        // Allow odd trailing final mark with 0 space
        pairs++;
      }
      if (pairs <= 0 || pairs > 34) {
        snprintf(reply, (size_t)reply_len, "ERR: USE MJ IR RAW <m0> <s0> ...");
        return -1;
      }
      uint16_t m[34], s[34];
      for (int i = 0; i < pairs; i++) {
        int mv = 0, sv = 0;
        if (!parse_int_strict(tok[1 + i * 2], &mv) || mv < 50 || mv > 20000) {
          snprintf(reply, (size_t)reply_len, "ERR: BAD RAW MARK %s", tok[1 + i * 2]);
          return -1;
        }
        if (1 + i * 2 + 1 < n) {
          if (!parse_int_strict(tok[1 + i * 2 + 1], &sv) || sv < 0 || sv > 20000) {
            snprintf(reply, (size_t)reply_len, "ERR: BAD RAW SPACE %s", tok[1 + i * 2 + 1]);
            return -1;
          }
        }
        m[i] = (uint16_t)mv;
        s[i] = (uint16_t)sv;
      }
      if (!ir_send_pairs(m, s, pairs, 38000, 1, 0, reply, reply_len)) return -1;
      char lbl[40];
      snprintf(lbl, sizeof(lbl), "RAW %d (%d,%d)", pairs, (int)m[0], (int)s[0]);
      ir_store_pairs(m, s, pairs, 38000, lbl);
      snprintf(reply, (size_t)reply_len, "IR TX %s", lbl);
      return 0;
    }
    if (strcasecmp(tok[0], "NEC2") == 0 && n == 3) {
      uint32_t a = 0, c = 0;
      if (!parse_hex_u32(tok[1], &a) || !parse_hex_u32(tok[2], &c) || a > 0xFF || c > 0xFF) {
        snprintf(reply, (size_t)reply_len, "ERR: USE MJ IR NEC2 <addrHex> <cmdHex>");
        return -1;
      }
      uint32_t code = ((a & 0xFFu) << 24) | (((~a) & 0xFFu) << 16) |
                      ((c & 0xFFu) << 8)  | ((~c) & 0xFFu);
      if (!ir_send_nec(code, reply, reply_len)) return -1;
      snprintf(reply, (size_t)reply_len, "IR TX NEC %08lX", (unsigned long)code);
      return 0;
    }
    const char* hex_tok = NULL;
    if (strcasecmp(tok[0], "NEC") == 0 && n == 2) {
      hex_tok = tok[1];
    } else if (n == 1) {
      hex_tok = tok[0];
    }
    uint32_t code = 0;
    if (hex_tok && parse_hex_u32(hex_tok, &code)) {
      if (!ir_send_nec(code, reply, reply_len)) return -1;
      snprintf(reply, (size_t)reply_len, "IR TX NEC %08lX", (unsigned long)code);
      return 0;
    }
    snprintf(reply, (size_t)reply_len, "ERR: USE MJ IR [NEC|AEHA|SONY|RAW|RX|REPLAY|GROVE|PIN|DEFAULT]");
    return -1;
  }
}
