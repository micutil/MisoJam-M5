#include "ij_micjack.h"
#include "ij_ble_kbd.h"
#include "ij_gj.h"

extern "C" int ij_nvs_load(int n, uint8_t* list, int max_size);
extern "C" void ij_spi_lock(void);
extern "C" void ij_spi_unlock(void);
#include "ij_web_assets.h"
#include "ij_version.h"
#include "board_config.h"
#include <Arduino.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <WiFiUdp.h>
#include <WebServer.h>
#include <SPIFFS.h>
#include <Preferences.h>
#include <time.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <esp_wifi.h>

static bool mj_decode_hex(const String& hex, String& out) {
  if ((hex.length() % 2) != 0) return false;
  out = "";
  out.reserve(hex.length() / 2);
  for (size_t i = 0; i < hex.length(); i += 2) {
    auto hexval = [](char c) -> int {
      if (c >= '0' && c <= '9') return c - '0';
      if (c >= 'a' && c <= 'f') return c - 'a' + 10;
      if (c >= 'A' && c <= 'F') return c - 'A' + 10;
      return -1;
    };
    int hi = hexval(hex[i]);
    int lo = hexval(hex[i + 1]);
    if (hi < 0 || lo < 0) return false;
    out += (char)((hi << 4) | lo);
  }
  return true;
}

static const char* mj_reset_reason_str(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON:   return "POR (Power On)";
    case ESP_RST_EXT:       return "EXT (External Pin)";
    case ESP_RST_SW:        return "SW (Software)";
    case ESP_RST_PANIC:     return "PANIC (Exception)";
    case ESP_RST_INT_WDT:   return "INT_WDT (Interrupt WDT)";
    case ESP_RST_TASK_WDT:  return "TASK_WDT (Task WDT)";
    case ESP_RST_WDT:       return "WDT (Watchdog)";
    case ESP_RST_DEEPSLEEP: return "DEEPSLEEP (Wakeup)";
    case ESP_RST_BROWNOUT:  return "BROWNOUT (Low Voltage)";
    case ESP_RST_SDIO:      return "SDIO";
    default:                return "UNKNOWN";
  }
}
#if defined(IJ_SD_CS_PIN)
#include <SPI.h>
#include <SD.h>
#if IJ_HAS_LCD
#include <M5Unified.h>
#endif
#endif

extern "C" {
  void ij_push_key_raw(unsigned char ch);
  void ij_push_key_web(unsigned char ch);
  const char* ij_ime_mode_label(void);
  #define ij_push_key ij_push_key_raw
  void ij_set_disp_rot(int rot);
  int ij_get_disp_rot(void);
  const uint8_t* ij_get_vram(void);
  const uint16_t* ij_get_vram_w(void);
  int ij_get_screen_w(void);
  int ij_get_screen_h(void);
  int ij_get_cursor_x(void);
  int ij_get_cursor_y(void);
  int ij_get_cursor_flg(void);
  int ij_get_screen_invert(void);
  const uint8_t* ij_get_font_rom(void);
  const uint8_t* ij_get_pcg_ram(void);
  int ij_get_pcg_start(void);
  void ij_sound_set_vol(int vol);
  int ij_sound_get_vol(void);
  void ij_get_uart_pins(int* tx, int* rx);
  void ij_get_pin_cfg_str(char* buf, int buf_len);
  void ij_get_rgb_cfg_str(char* buf, int buf_len);
  void ij_get_ir_cfg_str(char* buf, int buf_len);
  bool ij_get_i2c_disabled(void);
  int ij_cmd_rgbpin(const char* args, char* reply, int reply_len);
  int ij_cmd_pin(const char* args, char* reply, int reply_len);
  int ij_cmd_ir(const char* args, char* reply, int reply_len);
  int ij_cmd_i2c(const char* args, char* reply, int reply_len);
  int ij_cmd_env(const char* args, char* reply, int reply_len);
  int ij_cmd_faces(const char* args, char* reply, int reply_len);
  void ij_get_faces_cfg_str(char* buf, int buf_len);
}

static Preferences g_mj_prefs;

// Check isKey() before getString() to avoid noisy ESP32 Preferences NOT_FOUND serial logs.
static String mj_pref_get_str(Preferences& p, const char* key, const char* def = "") {
  return p.isKey(key) ? p.getString(key, def) : String(def);
}
static char g_mj_line[512];
static int g_mj_pos = 0;

// AP scan list (0..9)
static String g_aplist[10];

// HTTP / POST / Proxy / Delay state
static bool g_mj_posting = false;
static bool g_mj_post_ssl = false;
static String g_mj_post_url;
static String g_mj_post_body;
static String g_mj_home = "mj.micutil.com/index.txt";
static String g_mj_last_url = "mj.micutil.com/index.txt";
static String g_mj_pct = "application/x-www-form-urlencoded";
static String g_mj_proxy_host = "";
static uint16_t g_mj_proxy_port = 0;
static uint16_t g_mj_port_override = 0;
static int g_mj_spw_char = 0;
static int g_mj_spw_line = 0;

// SPIFFS / SD save capture state
static bool g_spiffs_ready = false;
static bool g_sd_ready = false;
static bool g_mj_saving = false;
static bool g_mj_save_started = false;
static bool g_mj_save_to_sd = false;
static String g_mj_save_path;
static String g_mj_save_buf;

// UDP state
static WiFiUDP g_udp;
static bool g_udp_started = false;
static uint16_t g_udp_local_port = 20001;
static String g_udp_remote_ip = "";
static uint16_t g_udp_remote_port = 20001;

// TCP client state (MJ TCP <host> <port> .. MJ TCP CLOSE)
static WiFiClient g_tcp_client;
static bool g_tcp_mode = false;

// WebServer (MJ SVR)
static WebServer* g_web_svr = nullptr;
static bool g_web_svr_running = false;
static bool g_mdns_started = false;
static void mj_start_mdns(void);

// Tello drone state
static WiFiUDP g_tello_udp;
static bool g_tello_init = false;
static bool g_tello_reson = false;
static const char* kTelloIP = "192.168.10.1";
static const uint16_t kTelloPort = 8889;
static String g_tello_queue[16];
static int g_tello_q_len = 0;

static void mj_reply_raw(const char* s) {
  if (!s) return;
  const unsigned char* p = (const unsigned char*)s;
  while (*p) {
    unsigned char c = *p++;
    // Convert UTF-8 half-width katakana (EF BD A1..BF / EF BE 80..9F) to IchigoJam kana (A1..DF)
    if (c == 0xEF && p[0] && p[1]) {
      if (p[0] == 0xBD && p[1] >= 0xA1 && p[1] <= 0xBF) {
        c = p[1];
        p += 2;
      } else if (p[0] == 0xBE && p[1] >= 0x80 && p[1] <= 0x9F) {
        c = (unsigned char)(p[1] + 0x40);
        p += 2;
      }
    }
    ij_push_key(c);
    if (c == '\n' && g_mj_spw_line > 0) delay(g_mj_spw_line);
    else if (g_mj_spw_char > 0) delay(g_mj_spw_char);
  }
}

static void mj_reply_line(const char* s) {
  mj_reply_raw(s);
  ij_push_key('\n');
}

static void mj_push_ime_key(unsigned char c) {
  ij_push_key_web(c);
}

static void mj_push_web_str(const char* s) {
  if (!s) return;
  for (const char* p = s; *p; p++) {
    unsigned char c = (unsigned char)*p;
    if (c == '^' && p[1] != '\0') {
      if (p[1] == '^') {
        c = '^';
        p++;
      } else if (p[1] >= '@' && p[1] <= '_') {
        c = (unsigned char)(p[1] - '@');
        p++;
      } else if (p[1] >= 'a' && p[1] <= 'z') {
        c = (unsigned char)(p[1] - 'a' + 1);
        p++;
      }
    } else if (c == '\\' && p[1] != '\0') {
      if (p[1] == 'n') {
        c = '\n';
        p++;
      } else if (p[1] == 'r') {
        c = '\r';
        p++;
      } else if (p[1] == 't') {
        c = '\t';
        p++;
      } else if (p[1] == '\\') {
        c = '\\';
        p++;
      } else if (p[1] >= '@' && p[1] <= '_') {
        c = (unsigned char)(p[1] - '@');
        p++;
      } else if (p[1] >= '`' && p[1] <= 'z') {
        c = (unsigned char)(p[1] + 0x40);
        p++;
      }
    }
    ij_push_key_web(c);
    if (c == '\n' && g_mj_spw_line > 0) delay(g_mj_spw_line);
    else if (g_mj_spw_char > 0) delay(g_mj_spw_char);
  }
}

static void mj_reply_comment(const String& s) {
  ij_push_key('\'');
  mj_reply_raw(s.c_str());
  ij_push_key('\n');
}

static bool ensure_spiffs(void) {
  if (!g_spiffs_ready) {
    g_spiffs_ready = SPIFFS.begin(true);
  }
  return g_spiffs_ready;
}

#if defined(IJ_SD_CS_PIN)
#if defined(IJ_SD_DEDICATED_SPI)
static SPIClass g_sd_spi(HSPI);
#endif

static void sd_wait_display(void) {
#if IJ_HAS_LCD
  M5.Display.waitDisplay();
#endif
}

static bool ensure_sd(bool force_reinit = false, bool quiet = false) {
  static uint32_t s_last_fail_ms = 0;
  if (force_reinit && g_sd_ready) {
    ij_spi_lock();
    SD.end();
    ij_spi_unlock();
    g_sd_ready = false;
    s_last_fail_ms = 0;
  }
  if (!g_sd_ready) {
    if (!force_reinit && s_last_fail_ms != 0 && (millis() - s_last_fail_ms) < 5000) {
      return false;
    }
    ij_spi_lock();
    sd_wait_display();
#if defined(IJ_SD_DEDICATED_SPI)
    g_sd_spi.begin(IJ_SD_SCK_PIN, IJ_SD_MISO_PIN, IJ_SD_MOSI_PIN, IJ_SD_CS_PIN);
    g_sd_ready = SD.begin(IJ_SD_CS_PIN, g_sd_spi, 20000000);
#else
#if defined(IJ_SD_SCK_PIN)
    SPI.begin(IJ_SD_SCK_PIN, IJ_SD_MISO_PIN, IJ_SD_MOSI_PIN);
#endif
    g_sd_ready = SD.begin(IJ_SD_CS_PIN, SPI, 20000000);
#endif
    ij_spi_unlock();
    if (!g_sd_ready) {
      s_last_fail_ms = millis();
      if (!quiet) mj_reply_comment("ERR: SD NOT FOUND");
    }
  }
  return g_sd_ready;
}

static String resolve_sd_path(const String& rawName) {
  String n = rawName;
  n.trim();
  if (n.length() == 0) n = "0";
  if (!n.startsWith("/")) n = "/" + n;
  int slash = n.lastIndexOf('/');
  String base = (slash >= 0) ? n.substring(slash + 1) : n;
  if (base.indexOf('.') < 0) {
    n += ".txt";
  }
  return n;
}
#endif

static bool g_apl_request = false;
static bool g_apl_scanning = false;
static uint32_t g_apl_scan_start_ms = 0;
static bool g_auto_sta_pending = false;
static bool g_auto_reg_scanning = false;
static bool g_svr_started_ap = false;
static bool g_softap_active = false;
static void mj_start_mdns(void);
static uint32_t g_auto_sta_start_ms = 0;

static void ensure_wifi_sta(void) {
  wifi_mode_t m = WiFi.getMode();
  if (m == WIFI_AP || m == WIFI_AP_STA) {
    if (m != WIFI_AP_STA) {
      WiFi.mode(WIFI_AP_STA);
      delay(100);
    }
  } else if (m != WIFI_STA) {
    WiFi.mode(WIFI_STA);
    delay(250);
  }
}

static String normalize_url(const String& raw, bool ssl) {
  String u = raw;
  u.trim();
  if (!u.startsWith("http://") && !u.startsWith("https://")) {
    u = (ssl ? "https://" : "http://") + u;
  }
  if (g_mj_port_override > 0) {
    int scheme_end = u.indexOf("://");
    int host_start = (scheme_end >= 0) ? scheme_end + 3 : 0;
    int path_start = u.indexOf('/', host_start);
    String host_part = (path_start >= 0) ? u.substring(host_start, path_start) : u.substring(host_start);
    if (host_part.indexOf(':') < 0) {
      String rest = (path_start >= 0) ? u.substring(path_start) : "";
      u = u.substring(0, host_start) + host_part + ":" + String(g_mj_port_override) + rest;
    }
  }
  return u;
}

static void mj_register_ap_auto(const String& ssid, const String& pwd) {
  if (ssid.length() == 0) return;
  if (!g_mj_prefs.begin("mj_reg", false)) return;
  int empty_slot = -1;
  for (int i = 0; i < 8; i++) {
    String s = mj_pref_get_str(g_mj_prefs, ("s" + String(i)).c_str(), "");
    if (s == ssid) {
      g_mj_prefs.putString(("p" + String(i)).c_str(), pwd);
      g_mj_prefs.end();
      return;
    }
    if (empty_slot < 0 && s.length() == 0) empty_slot = i;
  }
  int target = (empty_slot >= 0) ? empty_slot : 7;
  g_mj_prefs.putString(("s" + String(target)).c_str(), ssid);
  g_mj_prefs.putString(("p" + String(target)).c_str(), pwd);
  g_mj_prefs.end();
}

static void mj_connect_sta(const String& ssid, const String& pwd) {
  g_auto_sta_pending = false;
  g_auto_reg_scanning = false;
  if (g_mj_prefs.begin("micjack", false)) {
    g_mj_prefs.putString("ssid", ssid);
    g_mj_prefs.putString("pwd", pwd);
    g_mj_prefs.end();
  }
  if (g_svr_started_ap || WiFi.getMode() == WIFI_AP_STA || WiFi.getMode() == WIFI_AP) {
    WiFi.softAPdisconnect(true);
    g_softap_active = false;
    g_svr_started_ap = false;
    WiFi.mode(WIFI_STA);
    delay(200);
  } else {
    ensure_wifi_sta();
  }
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid.c_str(), pwd.c_str());
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 10000) {
    delay(100);
  }
  if (WiFi.status() == WL_CONNECTED) {
    mj_register_ap_auto(ssid, pwd);
    if (g_web_svr) mj_start_mdns();
    mj_reply_comment("CONNECTED " + WiFi.localIP().toString());
  } else {
    mj_reply_comment("ERR: CONNECT TIMEOUT (S:" + String((int)WiFi.status()) + " " + ssid + ")");
  }
}

static void mj_reply_http_body(String body) {
  body.replace("\r\n", "\n");
  if (body.startsWith("OK\n")) {
    body = body.substring(3);
  }
  if (body.endsWith("\nOK\n")) {
    body = body.substring(0, body.length() - 3);
  } else if (body.endsWith("\nOK")) {
    body = body.substring(0, body.length() - 2);
  }
  mj_reply_raw(body.c_str());
  if (!body.endsWith("\n")) ij_push_key('\n');
}

static void mj_http_get(const String& raw_url, bool ssl) {
  if (WiFi.status() != WL_CONNECTED) {
    mj_reply_comment("ERR: WiFi not connected");
    return;
  }
  g_mj_last_url = raw_url;
  g_mj_last_url.trim();
  String url = normalize_url(raw_url, ssl);
  HTTPClient http;
  http.setTimeout(10000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setUserAgent("MixJuice/1.0");
  bool paused_mdns = false;
  bool paused_web = false;
  if (ssl) {
    if (g_mdns_started) {
      MDNS.end();
      g_mdns_started = false;
      paused_mdns = true;
    }
    if (g_web_svr && g_web_svr_running && ESP.getFreeHeap() < 55000) {
      g_web_svr->stop();
      paused_web = true;
    }
  }
  bool ok = false;
  if (ssl) {
    {
      WiFiClientSecure client;
      client.setInsecure();
      ok = http.begin(client, url);
      if (ok) {
        int code = http.GET();
        if (code > 0) {
          mj_reply_http_body(http.getString());
        } else {
          mj_reply_comment("ERR: HTTP " + String(code) + " (H:" + String(ESP.getFreeHeap()) + " M:" + String(ESP.getMaxAllocHeap()) + ")");
        }
        http.end();
      }
    }
  } else {
    WiFiClient client;
    ok = http.begin(client, url);
    if (ok) {
      int code = http.GET();
      if (code > 0) {
        mj_reply_http_body(http.getString());
      } else {
        mj_reply_comment("ERR: HTTP " + String(code) + " (H:" + String(ESP.getFreeHeap()) + ")");
      }
      http.end();
    }
  }
  if (paused_web && g_web_svr && g_web_svr_running) {
    g_web_svr->begin();
  }
  if (paused_mdns) {
    mj_start_mdns();
  }
  if (!ok) {
    mj_reply_comment("ERR: begin failed");
  }
}

static void mj_http_post(const String& raw_url, const String& body, bool ssl) {
  if (WiFi.status() != WL_CONNECTED) {
    mj_reply_comment("ERR: WiFi not connected");
    return;
  }
  String url = normalize_url(raw_url, ssl);
  HTTPClient http;
  http.setTimeout(10000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setUserAgent("MixJuice/1.0");
  bool ok = false;
  if (ssl) {
    WiFiClientSecure client;
    client.setInsecure();
    ok = http.begin(client, url);
    if (ok) {
      http.addHeader("Content-Type", g_mj_pct);
      int code = http.POST(body);
      if (code > 0) {
        String res = http.getString();
        mj_reply_raw(res.c_str());
        if (!res.endsWith("\n")) ij_push_key('\n');
      } else {
        mj_reply_comment("ERR: HTTP " + String(code));
      }
      http.end();
    }
  } else {
    WiFiClient client;
    ok = http.begin(client, url);
    if (ok) {
      http.addHeader("Content-Type", g_mj_pct);
      int code = http.POST(body);
      if (code > 0) {
        String res = http.getString();
        mj_reply_raw(res.c_str());
        if (!res.endsWith("\n")) ij_push_key('\n');
      } else {
        mj_reply_comment("ERR: HTTP " + String(code));
      }
      http.end();
    }
  }
  if (!ok) {
    mj_reply_comment("ERR: begin failed");
  }
}

static void tello_send(const String& cmd, bool show_res) {
  if (!g_tello_init) {
    g_tello_udp.begin(kTelloPort);
    g_tello_init = true;
  }
  g_tello_udp.beginPacket(kTelloIP, kTelloPort);
  g_tello_udp.print(cmd);
  g_tello_udp.endPacket();

  if (show_res || g_tello_reson) {
    uint32_t t0 = millis();
    while (millis() - t0 < 1500) {
      int pkt = g_tello_udp.parsePacket();
      if (pkt > 0) {
        String res = g_tello_udp.readString();
        res.trim();
        mj_reply_comment("TJ: " + res);
        return;
      }
      delay(10);
    }
    mj_reply_comment("TJ: TIMEOUT");
  }
}

static String translate_fp_cmd(const String& raw) {
  String s = raw;
  s.trim();
  String u = s;
  u.toUpperCase();
  if (u == "TO") return "takeoff";
  if (u == "LD") return "land";
  if (u == "EM") return "emergency";
  if (u.startsWith("U ")) return "up " + s.substring(2);
  if (u.startsWith("D ")) return "down " + s.substring(2);
  if (u.startsWith("F ")) return "forward " + s.substring(2);
  if (u.startsWith("B ")) return "back " + s.substring(2);
  if (u.startsWith("L ")) return "left " + s.substring(2);
  if (u.startsWith("R ")) return "right " + s.substring(2);
  if (u.startsWith("TR ")) return "cw " + s.substring(3);
  if (u.startsWith("TL ")) return "ccw " + s.substring(3);
  if (u.startsWith("FL ")) return "flip " + s.substring(3);
  return s;
}

static void mj_handle_tello(const String& arg, const String& argU) {
  if (argU == "INIT" || argU == "START") {
    g_tello_udp.begin(kTelloPort);
    g_tello_init = true;
    tello_send("command", true);
  } else if (argU == "CLOSE") {
    g_tello_udp.stop();
    g_tello_init = false;
    mj_reply_comment("TJ CLOSED");
  } else if (argU == "RESON") {
    g_tello_reson = true;
    mj_reply_comment("TJ RESON");
  } else if (argU == "RESOFF") {
    g_tello_reson = false;
    mj_reply_comment("TJ RESOFF");
  } else if (argU == "STATE") {
    WiFiUDP st_udp;
    st_udp.begin(8890);
    uint32_t t0 = millis();
    bool got = false;
    while (millis() - t0 < 1500) {
      int pkt = st_udp.parsePacket();
      if (pkt > 0) {
        String s = st_udp.readString();
        s.trim();
        mj_reply_comment(s);
        got = true;
        break;
      }
      delay(10);
    }
    st_udp.stop();
    if (!got) mj_reply_comment("TJ STATE TIMEOUT");
  } else if (argU == "QCLR") {
    g_tello_q_len = 0;
    mj_reply_comment("TJ QCLR");
  } else if (argU == "QRUN") {
    for (int i = 0; i < g_tello_q_len; i++) {
      tello_send(g_tello_queue[i], true);
      delay(50);
    }
    g_tello_q_len = 0;
  } else if (argU.startsWith("Q")) {
    if (g_tello_q_len < 16) {
      g_tello_queue[g_tello_q_len++] = translate_fp_cmd(arg.substring(1));
    }
  } else if (argU.startsWith("S ")) {
    tello_send(translate_fp_cmd(arg.substring(2)), true);
  } else {
    tello_send(translate_fp_cmd(arg), false);
  }
}

static const char kWebKbdHtml[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="ja"><head><meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<title>MisoJam M5 Web Keyboard</title>
<style>
*{box-sizing:border-box;}
html,body{margin:0;padding:0;height:100%;overflow:hidden;background:#111827;color:#f9fafb;font-family:-apple-system,BlinkMacSystemFont,sans-serif;}
#app{display:flex;flex-direction:column;height:100dvh;padding:8px;gap:6px;}
.hdr{display:flex;justify-content:space-between;align-items:center;flex:none;}
h2{margin:0;font-size:14px;color:#60a5fa;}
.scrw{flex:1;min-height:60px;display:flex;align-items:center;justify-content:center;background:#000;border:1px solid #374151;border-radius:8px;overflow:hidden;}
canvas#scrCvs{width:100%;height:100%;object-fit:contain;image-rendering:pixelated;image-rendering:crisp-edges;}
pre#scr{width:100%;height:100%;background:#000;color:#4ade80;padding:6px;font-family:ui-monospace,Menlo,monospace;font-size:11px;line-height:1.08;overflow:auto;margin:0;display:none;}
.ctl{flex:none;display:flex;flex-direction:column;gap:6px;}
.row{display:flex;gap:5px;flex-wrap:nowrap;}
input#cmd{flex:1;min-width:120px;font-size:16px;padding:8px 10px;border-radius:8px;border:1px solid #4b5563;background:#1f2937;color:#fff;font-family:ui-monospace,Menlo,monospace;}
button{font-size:14px;padding:8px 10px;border:none;border-radius:8px;background:#374151;color:#fff;font-weight:600;touch-action:manipulation;}
button:active{background:#4b5563;}
button.pri{background:#2563eb;}
button.esc{background:#dc2626;}
button.run{background:#059669;}
.sym button{flex:1;padding:8px 4px;}
</style></head><body>
<div id="app">
  <div class="hdr">
    <h2>MisoJam M5 Web</h2>
    <div style="display:flex;gap:5px;">
      <button id="viewBtn" type="button" onclick="toggleView()">DOT</button>
      <button id="modeBtn" type="button" class="run" onclick="toggleLive()">Live:ON</button>
      <button type="button" class="pri" onclick="location.href='/ijkbl.html'">Virtual KB</button>
      <button type="button" onclick="document.getElementById('cmd').blur()">KB Close</button>
    </div>
  </div>
  <div class="scrw" onclick="cmdEl.blur()">
    <canvas id="scrCvs" width="256" height="192"></canvas>
    <pre id="scr">Loading...</pre>
  </div>
  <div class="ctl">
    <form class="row" onsubmit="sendLine();return false;">
      <input id="cmd" type="text" placeholder='Type here (Live)...' autocapitalize="off" autocorrect="off" autocomplete="off" spellcheck="false">
      <button class="pri" type="submit">↵</button>
    </form>
    <div class="row sym">
      <button class="run" onclick="sendStr('RUN\n')">RUN</button>
      <button onclick="sendStr('LIST\n')">LIST</button>
      <button onclick="sendStr('CLS\n')">CLS</button>
      <button id="tabBtn" onclick="sendTab()">TAB:OFF</button>
      <button class="esc" onclick="sendKey(27)">ESC</button>
      <button onclick="sendKey(8)">BS</button>
    </div>
    <div class="row sym">
      <button onclick="sendKey(28)">←</button>
      <button onclick="sendKey(30)">↑</button>
      <button onclick="sendKey(31)">↓</button>
      <button onclick="sendKey(29)">→</button>
      <button onclick="ins('&quot;')">"</button>
      <button onclick="ins(':')">:</button>
      <button onclick="ins('?')">?</button>
      <button onclick="sendKey(10)">↵</button>
    </div>
  </div>
</div>
<script>
const app=document.getElementById('app');
const cmdEl=document.getElementById('cmd');
let liveMode=true;
function fitVP(){
  if(window.visualViewport){
    app.style.height=window.visualViewport.height+'px';
    window.scrollTo(0,0);
  }
}
if(window.visualViewport){
  window.visualViewport.addEventListener('resize',fitVP);
  window.visualViewport.addEventListener('scroll',fitVP);
  fitVP();
}
function norm(s){return s.replace(/[\u201c\u201d]/g,'"').replace(/[\u2018\u2019]/g,"'").replace(/[\uffe5\\]/g,'\\');}
function toggleLive(){
  liveMode=!liveMode;
  const b=document.getElementById('modeBtn');
  b.textContent=liveMode?'Live:ON':'Line';
  b.className=liveMode?'run':'';
  cmdEl.placeholder=liveMode?'Type here (Live)...':'10 ?"HELLO":RUN';
  cmdEl.focus();
}
function ins(c){
  if(liveMode){sendStr(c);return;}
  cmdEl.value+=c;cmdEl.focus();
}
function handleNavKey(e){
  if(e.key==='Backspace'){e.preventDefault();sendKey(8);return true;}
  if(e.key==='Enter'){e.preventDefault();sendKey(10);return true;}
  if(e.key==='Escape'){e.preventDefault();sendKey(27);return true;}
  if(e.key==='Tab'){e.preventDefault();sendKey(9);return true;}
  if(e.key==='ArrowLeft'){e.preventDefault();sendKey(28);return true;}
  if(e.key==='ArrowRight'){e.preventDefault();sendKey(29);return true;}
  if(e.key==='ArrowUp'){e.preventDefault();sendKey(30);return true;}
  if(e.key==='ArrowDown'){e.preventDefault();sendKey(31);return true;}
  return false;
}
document.addEventListener('keydown',function(e){
  if(!liveMode||document.activeElement===cmdEl)return;
  if(e.metaKey||e.altKey)return;
  if(e.ctrlKey){
    if(e.key==='c'||e.key==='C'){e.preventDefault();sendKey(27);}
    return;
  }
  if(handleNavKey(e))return;
  if(e.key&&e.key.length===1){
    e.preventDefault();
    sendStr(norm(e.key));
  }
});
cmdEl.addEventListener('keydown',function(e){
  if(!liveMode)return;
  if(e.key==='Backspace'&&cmdEl.value===''){e.preventDefault();sendKey(8);return;}
  if(e.isComposing)return;
  if(e.ctrlKey&&(e.key==='c'||e.key==='C')){e.preventDefault();sendKey(27);return;}
  handleNavKey(e);
});
cmdEl.addEventListener('input',function(e){
  if(!liveMode||e.isComposing)return;
  const t=norm(cmdEl.value);
  if(t.length>0){cmdEl.value='';sendStr(t);}
});
cmdEl.addEventListener('compositionend',function(){
  if(!liveMode)return;
  const t=norm(cmdEl.value);
  if(t.length>0){cmdEl.value='';sendStr(t);}
});
async function sendLine(){
  if(liveMode){await sendKey(10);return;}
  const t=norm(cmdEl.value);
  cmdEl.value='';
  await fetch('/cmd?t='+encodeURIComponent(t));
  setTimeout(loadScr,120);
}
async function sendStr(s){
  await fetch('/cmd?t='+encodeURIComponent(s)+'&raw=1');
  setTimeout(loadScr,120);
}
async function sendKey(k){
  await fetch('/key?c='+k);
  setTimeout(loadScr,120);
}
async function refreshTab(){
  try{
    const r=await fetch('/ime',{cache:'no-store'});
    if(r.ok)document.getElementById('tabBtn').textContent=await r.text();
  }catch(e){}
}
async function sendTab(){
  await fetch('/key?c=9',{cache:'no-store'});
  await refreshTab();
  setTimeout(loadScr,120);
}
let dotMode=true;
let fontRom=null;
const cvs=document.getElementById('scrCvs');
const ctx=cvs.getContext('2d');
const preEl=document.getElementById('scr');
function toggleView(){
  dotMode=!dotMode;
  document.getElementById('viewBtn').textContent=dotMode?'DOT':'TXT';
  cvs.style.display=dotMode?'block':'none';
  preEl.style.display=dotMode?'none':'block';
  loadScr();
refreshTab();
}
async function ensureFont(){
  if(fontRom)return true;
  try{
    const r=await fetch('/font.bin');
    if(!r.ok)return false;
    fontRom=new Uint8Array(await r.arrayBuffer());
    return fontRom.length>=2048;
  }catch(e){return false;}
}
async function loadScr(){
  try{
    if(dotMode && await ensureFont()){
      const r=await fetch('/frame.bin',{cache:'no-store'});
      if(!r.ok)return;
      const b=new Uint8Array(await r.arrayBuffer());
      if(b.length<8)return;
      const sw=b[0],sh=b[1],cx=b[2],cy=b[3],flg=b[4],pcgS=b[5],pcgC=b[6];
      const hasW=(flg&4)!==0;
      const scale=2;
      const W=sw*8*scale,H=sh*8*scale;
      if(cvs.width!==W||cvs.height!==H){cvs.width=W;cvs.height=H;}
      const img=ctx.createImageData(W,H);
      const d=img.data;
      const inv=(flg&2)!==0;
      const blk=(flg&1)!==0 && (((Date.now()/400)|0)%2===0);
      const pcgOff=8+sw*sh;
      for(let y=0;y<sh;y++){
        for(let x=0;x<sw;x++){
          const ch=b[8+y*sw+x];
          const cur=blk && x===cx && y===cy;
          if(hasW && ch===0xFE){
            const bg=inv!==cur?255:0;
            for(let sy=0;sy<16;sy++){
              const py=y*16+sy;
              for(let sx=0;sx<16;sx++){
                const p=(py*W+x*16+sx)*4;
                d[p]=bg;d[p+1]=bg;d[p+2]=bg;d[p+3]=255;
              }
            }
            continue;
          }
          const isPcg=(ch>=pcgS && (ch-pcgS)<pcgC);
          const gOff=isPcg?(pcgOff+(ch-pcgS)*8):(ch*8);
          const gSrc=isPcg?b:fontRom;
          for(let row=0;row<8;row++){
            const bits=gSrc[gOff+row];
            for(let col=0;col<8;col++){
              const on=(((bits&(0x80>>col))!==0) !== inv) !== cur;
              const v=on?255:0;
              for(let dy=0;dy<2;dy++){
                const py=(y*8+row)*2+dy;
                for(let dx=0;dx<2;dx++){
                  const p=(py*W+(x*8+col)*2+dx)*4;
                  d[p]=v;d[p+1]=v;d[p+2]=v;d[p+3]=255;
                }
              }
            }
          }
        }
      }
      ctx.putImageData(img,0,0);
      if(hasW){
        const wOff=pcgOff+pcgC*8;
        if(wOff+2<=b.length){
          const cnt=b[wOff]|(b[wOff+1]<<8);
          ctx.font='bold 14px sans-serif';
          ctx.textBaseline='top';
          ctx.textAlign='center';
          for(let i=0;i<cnt;i++){
            const p=wOff+2+i*4;
            if(p+4>b.length)break;
            const idx=b[p]|(b[p+1]<<8);
            const u16=b[p+2]|(b[p+3]<<8);
            const x=idx%sw, y=(idx/sw)|0;
            const cur=blk && x===cx && y===cy;
            ctx.fillStyle=(inv!==cur)?'#000':'#fff';
            ctx.fillText(String.fromCharCode(u16), x*16+8, y*16+1);
          }
        }
      }
      return;
    }
    const r=await fetch('/screen',{cache:'no-store'});
    if(r.ok){
      preEl.textContent=await r.text();
      preEl.scrollTop=preEl.scrollHeight;
    }
  }catch(e){}finally{setTimeout(loadScr,150);}
}
loadScr();
refreshTab();
</script></body></html>)rawliteral";

static void mj_start_mdns(void) {
  if (g_mdns_started) {
    MDNS.end();
    g_mdns_started = false;
  }
  if (MDNS.begin("micjack")) {
    MDNS.addService("http", "tcp", 80);
    g_mdns_started = true;
  }
}

static void mj_start_web_server(bool silent = false) {
  if (WiFi.status() != WL_CONNECTED) {
    g_auto_sta_pending = false;
    g_auto_reg_scanning = false;
    if (WiFi.getMode() != WIFI_AP_STA) {
      WiFi.mode(WIFI_AP_STA);
      delay(200);
    }
    WiFi.setAutoReconnect(false);
    WiFi.disconnect(false);
    delay(100);
    if (!g_softap_active || WiFi.softAPSSID().length() == 0) {
      g_softap_active = WiFi.softAP("IJM5Stack");
    }
    g_svr_started_ap = true;
    delay(150);
  } else {
    g_svr_started_ap = false;
  }
  if (!g_web_svr) {
    g_web_svr = new WebServer(80);
    g_web_svr->on("/", []() {
      if (g_web_svr->args() > 0) {
        String q = g_web_svr->argName(0);
        if (g_web_svr->arg(0).length() > 0) {
          q += "=" + g_web_svr->arg(0);
        }
        mj_reply_line(q.c_str());
        g_web_svr->send(200, "text/plain", "OK: " + q);
      } else {
        g_web_svr->send_P(200, "text/html", kWebKbdHtml);
      }
    });
    g_web_svr->on("/index.html", []() {
      g_web_svr->send_P(200, "text/html", kWebKbdHtml);
    });
    g_web_svr->on("/ijkbl.html", []() {
      g_web_svr->send_P(200, "text/html", (const char*)kIjkblHtml, kIjkblHtmlLen);
    });
    g_web_svr->on("/Ichigojam-for-Display-1.4.ttf", []() {
      g_web_svr->sendHeader("Cache-Control", "public, max-age=86400");
      g_web_svr->send_P(200, "font/ttf", (const char*)kIJFontTtf, kIJFontTtfLen);
    });
    g_web_svr->on("/cmd", []() {
      String t = g_web_svr->hasArg("t") ? g_web_svr->arg("t") : "";
      if (g_web_svr->hasArg("raw")) {
        mj_push_web_str(t.c_str());
      } else {
        mj_reply_line(t.c_str());
      }
      g_web_svr->send(200, "text/plain", "OK");
    });
    g_web_svr->on("/key", []() {
      if (g_web_svr->hasArg("c")) {
        int code = g_web_svr->arg("c").toInt();
        if (code >= 0 && code <= 255) mj_push_ime_key((unsigned char)code);
      }
      g_web_svr->send(200, "text/plain", "OK");
    });
    g_web_svr->on("/ime", []() {
      g_web_svr->sendHeader("Cache-Control", "no-store");
      g_web_svr->send(200, "text/plain; charset=utf-8", ij_ime_mode_label());
    });
    g_web_svr->on("/font.bin", []() {
      const uint8_t* f = ij_get_font_rom();
      if (!f) {
        g_web_svr->send(404, "text/plain", "NO FONT");
        return;
      }
      g_web_svr->sendHeader("Cache-Control", "public, max-age=86400");
      g_web_svr->send_P(200, "application/octet-stream", (const char*)f, 2048);
    });
    g_web_svr->on("/frame.bin", []() {
      const uint8_t* v = ij_get_vram();
      const uint16_t* vw = ij_get_vram_w();
      int sw = ij_get_screen_w();
      int sh = ij_get_screen_h();
      if (!v || sw <= 0 || sw > 32 || sh <= 0 || sh > 24) {
        g_web_svr->send(200, "application/octet-stream", "");
        return;
      }
      int cx = ij_get_cursor_x();
      int cy = ij_get_cursor_y();
      uint8_t flags = (ij_get_cursor_flg() ? 1 : 0) | (ij_get_screen_invert() ? 2 : 0);
      int pcg_start = ij_get_pcg_start();
      if (pcg_start < 0) pcg_start = 0;
      if (pcg_start > 256) pcg_start = 256;
      int pcg_cnt = 256 - pcg_start;
      if (pcg_cnt > 64) pcg_cnt = 64;
      int vram_bytes = sw * sh;
      uint16_t w_cnt = 0;
      if (vw) {
        for (int i = 0; i < vram_bytes && w_cnt < 256; i++) {
          if (v[i] == 0xFE && vw[i] >= 0x80) w_cnt++;
        }
      }
      if (w_cnt > 0) flags |= 4;
      static uint8_t buf[8 + 32 * 24 + 64 * 8 + 2 + 256 * 4];
      buf[0] = (uint8_t)sw;
      buf[1] = (uint8_t)sh;
      buf[2] = (cx >= 0 && cx < 255) ? (uint8_t)cx : 255;
      buf[3] = (cy >= 0 && cy < 255) ? (uint8_t)cy : 255;
      buf[4] = flags;
      buf[5] = (uint8_t)pcg_start;
      buf[6] = (uint8_t)pcg_cnt;
      buf[7] = 0;
      memcpy(&buf[8], v, (size_t)vram_bytes);
      const uint8_t* pcg = ij_get_pcg_ram();
      if (pcg && pcg_cnt > 0) {
        memcpy(&buf[8 + vram_bytes], pcg, (size_t)(pcg_cnt * 8));
      } else if (pcg_cnt > 0) {
        memset(&buf[8 + vram_bytes], 0, (size_t)(pcg_cnt * 8));
      }
      size_t total_len = (size_t)(8 + vram_bytes + pcg_cnt * 8);
      if (w_cnt > 0) {
        buf[total_len++] = (uint8_t)(w_cnt & 0xFF);
        buf[total_len++] = (uint8_t)(w_cnt >> 8);
        uint16_t added = 0;
        for (int i = 0; i < vram_bytes && added < w_cnt; i++) {
          if (v[i] == 0xFE && vw[i] >= 0x80) {
            uint16_t u = vw[i];
            buf[total_len++] = (uint8_t)(i & 0xFF);
            buf[total_len++] = (uint8_t)(i >> 8);
            buf[total_len++] = (uint8_t)(u & 0xFF);
            buf[total_len++] = (uint8_t)(u >> 8);
            added++;
          }
        }
      }
      g_web_svr->sendHeader("Cache-Control", "no-store");
      g_web_svr->sendHeader("Connection", "close");
      g_web_svr->send_P(200, "application/octet-stream", (const char*)buf, total_len);
    });
    g_web_svr->on("/screen", []() {
      const uint8_t* v = ij_get_vram();
      const uint16_t* vw = ij_get_vram_w();
      int sw = ij_get_screen_w();
      int sh = ij_get_screen_h();
      if (!v || sw <= 0 || sw > 32 || sh <= 0 || sh > 24) {
        g_web_svr->send(200, "text/plain", "");
        return;
      }
      String out;
      out.reserve((sw + 1) * sh * 2);
      for (int y = 0; y < sh; y++) {
        for (int x = 0; x < sw; x++) {
          int idx = y * sw + x;
          uint8_t ch = v[idx];
          if (ch == 0xFE && vw && vw[idx] >= 0x80) {
            uint16_t u = vw[idx];
            if (u < 0x800) {
              out += (char)(0xC0 | (u >> 6));
              out += (char)(0x80 | (u & 0x3F));
            } else {
              out += (char)(0xE0 | (u >> 12));
              out += (char)(0x80 | ((u >> 6) & 0x3F));
              out += (char)(0x80 | (u & 0x3F));
            }
          } else {
            out += (ch >= 0x20 && ch <= 0x7E) ? (char)ch : ((ch == 0 || ch == ' ') ? ' ' : '.');
          }
        }
        out += '\n';
      }
      g_web_svr->sendHeader("Cache-Control", "no-store");
      g_web_svr->send(200, "text/plain; charset=utf-8", out);
    });
    g_web_svr->onNotFound([]() {
      String u = g_web_svr->uri();
      if (u.startsWith("/ijcmd/")) {
        String cmd = u.substring(7);
        cmd.replace("%20", " ");
        cmd.replace("%3Cbr%20/%3E", "\n");
        cmd.replace("%3Cbr%3E", "\n");
        mj_reply_line(cmd.c_str());
        g_web_svr->send(200, "text/plain", "OK");
        return;
      }
      if (u.startsWith("/ijkey/") || u.startsWith("/ijctr/")) {
        int keyval = u.substring(7).toInt();
        if (keyval < 0) keyval = 63;
        else if (keyval > 255) keyval -= 256;
        ij_push_key((unsigned char)(keyval & 0xFF));
        g_web_svr->send(200, "text/plain", "OK");
        return;
      }
      if (u.startsWith("/?")) u = u.substring(2);
      g_web_svr->send(200, "text/plain", "MicJack-M5");
    });
  }
  g_web_svr->begin();
  g_web_svr_running = true;
  mj_start_mdns();
  if (!silent) {
    IPAddress ip = (WiFi.status() == WL_CONNECTED) ? WiFi.localIP() : WiFi.softAPIP();
    mj_reply_comment("SVR STARTED " + ip.toString() + " (http://micjack.local/)");
  }
}

static void mj_handle_command(const String& cmd_raw) {
  String cmd = cmd_raw;
  cmd.trim();

  // Finish SPIFFS LIST capture for MJ SAVE
  if (g_mj_saving) {
    if (!g_mj_save_started) {
      if (cmd.equalsIgnoreCase("LIST")) {
        g_mj_save_started = true;
      }
      return;
    }
    if (cmd == "OK") {
      bool to_sd = g_mj_save_to_sd;
      g_mj_saving = false;
      g_mj_save_started = false;
      g_mj_save_to_sd = false;
      if (to_sd) {
#if defined(IJ_SD_CS_PIN)
        if (ensure_sd()) {
          sd_wait_display();
          File f = SD.open(g_mj_save_path.c_str(), FILE_WRITE);
          if (f) {
            f.print(g_mj_save_buf);
            int sz = g_mj_save_buf.length();
            f.close();
            mj_reply_comment("SD SAVED " + g_mj_save_path + " (" + String(sz) + "B)");
          } else {
            mj_reply_comment("ERR: SD SAVE FAIL");
          }
        }
#else
        mj_reply_comment("ERR: NO SD ON THIS BOARD");
#endif
      } else if (ensure_spiffs()) {
        SPIFFS.mkdir("/files");
        File f = SPIFFS.open(g_mj_save_path.c_str(), "w");
        if (f) {
          f.print(g_mj_save_buf);
          int sz = g_mj_save_buf.length();
          f.close();
          mj_reply_comment("SAVED " + String(sz) + "B");
        } else {
          mj_reply_comment("ERR: SAVE FAIL");
        }
      }
      g_mj_save_buf = "";
      return;
    }
    if (cmd.length() > 0) {
      g_mj_save_buf += cmd_raw + "\n";
    }
    return;
  }

  if (g_mj_posting) {
    if (cmd.equalsIgnoreCase("MJ POST END") || cmd.equalsIgnoreCase("MJ POSTS END")) {
      g_mj_posting = false;
      mj_http_post(g_mj_post_url, g_mj_post_body, g_mj_post_ssl);
      g_mj_post_body = "";
      return;
    }
    if (cmd.equalsIgnoreCase("MJ POST CANCEL") || cmd.equalsIgnoreCase("MJ POSTS CANCEL") ||
        cmd.equalsIgnoreCase("MJ POST STOP") || cmd.equalsIgnoreCase("MJ POSTS STOP") ||
        cmd.equalsIgnoreCase("MJ POST ESC") || cmd.equalsIgnoreCase("MJ POSTS ESC")) {
      g_mj_posting = false;
      g_mj_post_body = "";
      mj_reply_comment("POST CANCELED");
      return;
    }
    if (g_mj_post_body.length() > 0) g_mj_post_body += "\n";
    g_mj_post_body += cmd_raw;
    return;
  }

  String upper = cmd;
  upper.toUpperCase();

  bool is_mj = upper.startsWith("MJ ");
  bool is_tj = upper.startsWith("TJ ");
  bool is_fp = upper.startsWith("FP ");
  bool is_bj = (upper == "BJ" || upper.startsWith("BJ "));
  if (is_bj) {
    String sub = (cmd.length() > 3) ? cmd.substring(3) : "";
    ij_ble_kbd_handle_cmd(sub);
    return;
  }
  if (upper.startsWith("GJ ") || upper.startsWith("PC ")) {
    String sub = cmd.substring(3);
    ij_gj_cmd(sub.c_str());
    return;
  }
  if (!is_mj && !is_tj && !is_fp) return;

  String arg = cmd.substring(3);
  arg.trim();
  String argU = arg;
  argU.toUpperCase();

  // TJ / FP commands (except Wi-Fi aliases APC/APD/APL/APS/RGA/RGC/RGL/RGD)
  if (is_tj || is_fp) {
    if (!(argU == "APS" || argU == "APD" || argU == "APL" || argU == "APC" ||
          argU.startsWith("APC ") || argU == "RGL" ||
          argU.startsWith("RGA ") || argU.startsWith("RGC ") || argU.startsWith("RGD "))) {
      mj_handle_tello(arg, argU);
      return;
    }
  }

  if (argU == "MJVER") {
    mj_reply_comment("MicJack-M5 1.4");
  } else if (argU == "VER") {
    mj_reply_comment("1.4.0");
  } else if (argU == "APS S") {
    if (WiFi.status() == WL_CONNECTED) {
      mj_reply_comment(WiFi.SSID());
    } else {
      mj_reply_comment("");
    }
  } else if (argU == "APS" || argU == "APC") {
    if (WiFi.status() == WL_CONNECTED) {
      mj_reply_comment("1 (" + WiFi.localIP().toString() + ")");
    } else if (argU == "APC") {
      if (g_mj_prefs.begin("micjack", true)) {
        String s = mj_pref_get_str(g_mj_prefs, "ssid", "");
        String p = mj_pref_get_str(g_mj_prefs, "pwd", "");
        g_mj_prefs.end();
        if (s.length() > 0) {
          mj_connect_sta(s, p);
          return;
        }
      }
      mj_reply_comment("0");
    } else {
      mj_reply_comment("0");
    }
  } else if (argU == "LIP") {
    mj_reply_comment(WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : "0.0.0.0");
  } else if (argU == "MAC" || argU == "MACADDR") {
    mj_reply_comment("MAC Address: " + WiFi.macAddress());
  } else if (argU == "SSID") {
    if (g_mj_prefs.begin("micjack", true)) {
      String s = mj_pref_get_str(g_mj_prefs, "ssid", "");
      g_mj_prefs.end();
      mj_reply_comment(s);
    }
  } else if (argU.startsWith("SSID ")) {
    String s = arg.substring(5);
    s.trim();
    if (g_mj_prefs.begin("micjack", false)) {
      g_mj_prefs.putString("ssid", s);
      g_mj_prefs.end();
    }
    mj_reply_comment("SSID: " + s);
  } else if (argU == "PWD") {
    if (g_mj_prefs.begin("micjack", true)) {
      String p = mj_pref_get_str(g_mj_prefs, "pwd", "");
      g_mj_prefs.end();
      mj_reply_comment(p);
    }
  } else if (argU.startsWith("PWD ")) {
    String p = arg.substring(4);
    p.trim();
    if (g_mj_prefs.begin("micjack", false)) {
      g_mj_prefs.putString("pwd", p);
      g_mj_prefs.end();
    }
    mj_reply_comment("PWD SET");
  } else if (argU == "SOFTAP") {
    mj_reply_comment("AP:" + WiFi.softAPSSID() + " IP:" + WiFi.softAPIP().toString());
  } else if (argU.startsWith("SOFTAP ")) {
    String rest = arg.substring(7);
    rest.trim();
    int sp = rest.indexOf(' ');
    String ap_ssid = (sp >= 0) ? rest.substring(0, sp) : rest;
    String ap_pass = (sp >= 0) ? rest.substring(sp + 1) : "";
    ap_ssid.trim();
    ap_pass.trim();
    WiFi.mode(WIFI_AP_STA);
    bool ok = (ap_pass.length() >= 8)
      ? WiFi.softAP(ap_ssid.c_str(), ap_pass.c_str())
      : WiFi.softAP(ap_ssid.c_str());
    if (ok) {
      g_softap_active = true;
      mj_reply_comment("AP:" + ap_ssid + " IP:" + WiFi.softAPIP().toString());
    } else {
      mj_reply_comment("ERR: SOFTAP FAIL");
    }
  } else if (argU.startsWith("RGA ")) {
    String rest = arg.substring(4);
    rest.trim();
    int sp1 = rest.indexOf(' ');
    int sp2 = (sp1 >= 0) ? rest.indexOf(' ', sp1 + 1) : -1;
    if (sp1 > 0) {
      int slot = rest.substring(0, sp1).toInt();
      if (slot >= 0 && slot < 8) {
        String s = (sp2 > sp1) ? rest.substring(sp1 + 1, sp2) : rest.substring(sp1 + 1);
        String p = (sp2 > sp1) ? rest.substring(sp2 + 1) : "";
        s.trim();
        p.trim();
        if (g_mj_prefs.begin("mj_reg", false)) {
          g_mj_prefs.putString(("s" + String(slot)).c_str(), s);
          g_mj_prefs.putString(("p" + String(slot)).c_str(), p);
          g_mj_prefs.end();
        }
        mj_reply_comment("RGA " + String(slot) + ":" + s);
      }
    }
  } else if (argU.startsWith("RGC ")) {
    int slot = arg.substring(4).toInt();
    if (slot >= 0 && slot < 8 && g_mj_prefs.begin("mj_reg", true)) {
      String s = mj_pref_get_str(g_mj_prefs, ("s" + String(slot)).c_str(), "");
      String p = mj_pref_get_str(g_mj_prefs, ("p" + String(slot)).c_str(), "");
      g_mj_prefs.end();
      if (s.length() > 0) mj_connect_sta(s, p);
      else mj_reply_comment("ERR: EMPTY SLOT");
    }
  } else if (argU == "RGL") {
    if (g_mj_prefs.begin("mj_reg", true)) {
      for (int i = 0; i < 8; i++) {
        String s = mj_pref_get_str(g_mj_prefs, ("s" + String(i)).c_str(), "");
        if (s.length() > 0) mj_reply_comment(String(i) + ":" + s);
      }
      g_mj_prefs.end();
    }
  } else if (argU.startsWith("RGD ")) {
    int slot = arg.substring(4).toInt();
    if (slot >= 0 && slot < 8 && g_mj_prefs.begin("mj_reg", false)) {
      g_mj_prefs.remove(("s" + String(slot)).c_str());
      g_mj_prefs.remove(("p" + String(slot)).c_str());
      g_mj_prefs.end();
      mj_reply_comment("RGD " + String(slot));
    }
  } else if (argU == "APD") {
    WiFi.disconnect(false);
    mj_reply_comment("DISCONNECTED");
  } else if (argU == "APL") {
    g_apl_request = true;
  } else if (argU.startsWith("APC ")) {
    String rest = arg.substring(4);
    rest.trim();
    String ssid = "";
    String pwd = "";
    bool in_pwd = false;
    for (size_t i = 0; i < rest.length(); i++) {
      char c = rest[i];
      if (!in_pwd && c == '\\' && i + 1 < rest.length() && (rest[i + 1] == ' ' || rest[i + 1] == '\\')) {
        ssid += rest[++i];
      } else if (!in_pwd && c == ' ') {
        in_pwd = true;
      } else if (!in_pwd) {
        ssid += c;
      } else {
        if (c == '\\' && i + 1 < rest.length() && (rest[i + 1] == ' ' || rest[i + 1] == '\\')) {
          pwd += rest[++i];
        } else {
          pwd += c;
        }
      }
    }
    ssid.trim();
    pwd.trim();
    if (ssid.length() == 1 && ssid[0] >= '0' && ssid[0] <= '9') {
      int apn = ssid[0] - '0';
      if (g_aplist[apn].length() > 0) ssid = g_aplist[apn];
    }
    mj_connect_sta(ssid, pwd);
  } else if (argU.startsWith("APCHEX ")) {
    String rest = arg.substring(7);
    rest.trim();
    int sp = rest.indexOf(' ');
    String hex_ssid = (sp > 0) ? rest.substring(0, sp) : rest;
    String hex_pwd = (sp > 0) ? rest.substring(sp + 1) : "";
    hex_ssid.trim();
    hex_pwd.trim();
    String ssid = "";
    String pwd = "";
    if (hex_ssid.length() == 0 || !mj_decode_hex(hex_ssid, ssid) ||
        (hex_pwd.length() > 0 && !mj_decode_hex(hex_pwd, pwd))) {
      mj_reply_comment("ERR: INVALID HEX");
    } else {
      mj_connect_sta(ssid, pwd);
    }
  } else if (argU == "GETHOME") {
    mj_http_get(g_mj_home, false);
  } else if (argU.startsWith("GETHOME ")) {
    g_mj_home = arg.substring(8);
    g_mj_home.trim();
    if (g_mj_prefs.begin("micjack", false)) {
      g_mj_prefs.putString("home", g_mj_home);
      g_mj_prefs.end();
    }
    mj_reply_comment("HOME: " + g_mj_home);
  } else if (argU == "GETSHOME") {
    mj_http_get(g_mj_home, true);
  } else if (argU.startsWith("GETSHOME ")) {
    g_mj_home = arg.substring(9);
    g_mj_home.trim();
    if (g_mj_prefs.begin("micjack", false)) {
      g_mj_prefs.putString("home", g_mj_home);
      g_mj_prefs.end();
    }
    mj_reply_comment("HOME: " + g_mj_home);
  } else if (argU == "GETLAST") {
    mj_http_get(g_mj_last_url, false);
  } else if (argU == "GETSLAST") {
    mj_http_get(g_mj_last_url, true);
  } else if (argU == "PROXY") {
    g_mj_proxy_host = "";
    g_mj_proxy_port = 0;
    mj_reply_comment("PROXY CLEARED");
  } else if (argU.startsWith("PROXY ")) {
    String p = arg.substring(6);
    p.trim();
    int col = p.indexOf(':');
    if (col >= 0) {
      g_mj_proxy_host = p.substring(0, col);
      g_mj_proxy_port = (uint16_t)p.substring(col + 1).toInt();
    } else {
      g_mj_proxy_host = p;
      g_mj_proxy_port = 80;
    }
    mj_reply_comment("PROXY: " + g_mj_proxy_host + ":" + String(g_mj_proxy_port));
  } else if (argU == "PORT") {
    mj_reply_comment(String(g_mj_port_override));
  } else if (argU.startsWith("PORT ")) {
    g_mj_port_override = (uint16_t)arg.substring(5).toInt();
    mj_reply_comment("PORT: " + String(g_mj_port_override));
  } else if (argU == "PCT") {
    g_mj_pct = "application/x-www-form-urlencoded";
    mj_reply_comment("PCT RESET");
  } else if (argU.startsWith("PCT ")) {
    String ct = arg.substring(4);
    ct.trim();
    g_mj_pct = ct.length() > 0 ? ct : "application/x-www-form-urlencoded";
    mj_reply_comment("PCT: " + g_mj_pct);
  } else if (argU == "SPW") {
    g_mj_spw_char = 0;
    g_mj_spw_line = 0;
    mj_reply_comment("SPW 0 0");
  } else if (argU.startsWith("SPW ")) {
    String rest = arg.substring(4);
    rest.trim();
    int sp = rest.indexOf(' ');
    if (sp >= 0) {
      g_mj_spw_char = rest.substring(0, sp).toInt();
      g_mj_spw_line = rest.substring(sp + 1).toInt();
    } else {
      g_mj_spw_char = rest.toInt();
      g_mj_spw_line = g_mj_spw_char;
    }
    mj_reply_comment("SPW " + String(g_mj_spw_char) + " " + String(g_mj_spw_line));
  } else if (argU.startsWith("GETS ")) {
    mj_http_get(arg.substring(5), true);
  } else if (argU.startsWith("GET ")) {
    mj_http_get(arg.substring(4), false);
  } else if (argU.startsWith("GKP ")) {
    String id = arg.substring(4);
    id.trim();
    mj_http_get("kidspod.club/mj/" + id, true);
  } else if (argU == "GSP") {
    mj_http_get("https://micutil.github.io/IJM5Stack/samples/index.txt", true);
  } else if (argU.startsWith("GSP ")) {
    String name = arg.substring(4);
    name.trim();
    name.toLowerCase();
    if (!name.endsWith(".bas") && !name.endsWith(".txt")) name += ".bas";
    mj_http_get("https://micutil.github.io/IJM5Stack/samples/" + name, true);
  } else if (argU.startsWith("PKP ")) {
    String id = arg.substring(4);
    id.trim();
    g_mj_post_url = "kidspod.club/mj/" + id;
    g_mj_post_body = "";
    g_mj_post_ssl = true;
    g_mj_posting = true;
    mj_reply_line("LIST");
  } else if (argU.startsWith("POSTS START ")) {
    g_mj_post_url = arg.substring(12);
    g_mj_post_body = "";
    g_mj_post_ssl = true;
    g_mj_posting = true;
  } else if (argU.startsWith("POST START ")) {
    g_mj_post_url = arg.substring(11);
    g_mj_post_body = "";
    g_mj_post_ssl = false;
    g_mj_posting = true;
  } else if (argU == "SVR" || argU == "SERVER") {
    mj_start_web_server();
  } else if (argU == "SVR STOP" || argU == "SERVER STOP") {
    if (g_web_svr) {
      g_web_svr->stop();
      g_web_svr_running = false;
    }
    if (g_mdns_started) {
      MDNS.end();
      g_mdns_started = false;
    }
    if (g_svr_started_ap) {
      WiFi.softAPdisconnect(true);
      g_svr_started_ap = false;
      g_softap_active = false;
    }
    mj_reply_comment("SVR STOP");
  } else if (argU == "VOL" || argU.startsWith("VOL ")) {
    if (argU == "VOL") {
      mj_reply_comment("VOL " + String(ij_sound_get_vol()));
    } else {
      int v = arg.substring(4).toInt();
      ij_sound_set_vol(v);
      mj_reply_comment("VOL " + String(ij_sound_get_vol()));
    }
  } else if (argU == "UDP START" || argU.startsWith("UDP START ")) {
    uint16_t lp = 20001;
    if (argU.length() > 10) lp = (uint16_t)arg.substring(10).toInt();
    if (lp == 0) lp = 20001;
    g_udp_local_port = lp;
    g_udp.begin(g_udp_local_port);
    g_udp_started = true;
    mj_reply_comment("UDP START " + String(g_udp_local_port));
  } else if (argU == "TCP CLOSE") {
    g_tcp_client.stop();
    g_tcp_mode = false;
    mj_reply_comment("TCP CLOSED");
  } else if (argU.startsWith("TCP ")) {
    if (WiFi.status() != WL_CONNECTED) {
      mj_reply_comment("ERR: WIFI NOT CONNECTED");
    } else {
      String rest = arg.substring(4);
      rest.trim();
      int sp = rest.indexOf(' ');
      if (sp <= 0) {
        mj_reply_comment("ERR: TCP <HOST> <PORT>");
      } else {
        String host = rest.substring(0, sp);
        uint16_t port = (uint16_t)rest.substring(sp + 1).toInt();
        host.trim();
        g_tcp_client.stop();
        if (port > 0 && g_tcp_client.connect(host.c_str(), port)) {
          g_tcp_mode = true;
          mj_reply_comment("TCP CONNECTED");
        } else {
          g_tcp_mode = false;
          mj_reply_comment("ERR: TCP CONNECT FAIL");
        }
      }
    }
  } else if (argU == "SLEEP" || argU.startsWith("SLEEP ")) {
    int sec = (argU.length() > 6) ? arg.substring(6).toInt() : 0;
    if (sec < 0) sec = 0;
    if (sec > 4000) sec = 4000;
    mj_reply_comment("SLEEP " + String(sec) + "s");
    delay(50);
    if (sec > 0) {
      esp_sleep_enable_timer_wakeup((uint64_t)sec * 1000000ULL);
    }
    esp_deep_sleep_start();
  } else if (argU == "UDP STOP") {
    g_udp.stop();
    g_udp_started = false;
    mj_reply_comment("UDP STOP");
  } else if (argU.startsWith("UDP MSG ")) {
    String msg = arg.substring(8);
    if (WiFi.status() == WL_CONNECTED && g_udp_remote_ip.length() > 0) {
      if (!g_udp_started) { g_udp.begin(g_udp_local_port); g_udp_started = true; }
      g_udp.beginPacket(g_udp_remote_ip.c_str(), g_udp_remote_port);
      g_udp.print(msg);
      g_udp.endPacket();
      mj_reply_comment("UDP OK");
    } else {
      mj_reply_comment("ERR: UDP NO TARGET");
    }
  } else if (argU.startsWith("UDP ")) {
    if (WiFi.status() != WL_CONNECTED) {
      mj_reply_comment("ERR: WiFi not connected");
      return;
    }
    String rest = arg.substring(4);
    rest.trim();
    int sp1 = rest.indexOf(' ');
    int sp2 = (sp1 >= 0) ? rest.indexOf(' ', sp1 + 1) : -1;
    if (sp1 > 0 && sp2 > sp1 && rest.indexOf('.') >= 0) {
      g_udp_remote_ip = rest.substring(0, sp1);
      g_udp_remote_port = (uint16_t)rest.substring(sp1 + 1, sp2).toInt();
      String msg = rest.substring(sp2 + 1);
      if (!g_udp_started) { g_udp.begin(g_udp_local_port); g_udp_started = true; }
      if (g_udp.beginPacket(g_udp_remote_ip.c_str(), g_udp_remote_port)) {
        g_udp.print(msg);
        g_udp.endPacket();
        mj_reply_comment("UDP OK");
      } else {
        mj_reply_comment("ERR: UDP FAIL");
      }
    } else if (g_udp_remote_ip.length() > 0) {
      if (!g_udp_started) { g_udp.begin(g_udp_local_port); g_udp_started = true; }
      g_udp.beginPacket(g_udp_remote_ip.c_str(), g_udp_remote_port);
      g_udp.print(rest);
      g_udp.endPacket();
      mj_reply_comment("UDP OK");
    }
  } else if (argU == "SAVE" || argU.startsWith("SAVE ") || (argU.startsWith("SAVE") && isDigit(argU[4]))) {
    String name = (argU.length() > 4) ? arg.substring(4) : "0";
    name.trim();
    if (name.length() == 0) name = "0";
    g_mj_save_path = "/files/" + name + ".txt";
    g_mj_save_buf = "";
    g_mj_save_started = false;
    g_mj_saving = true;
    mj_reply_line("LIST");
  } else if (argU == "LOAD" || argU.startsWith("LOAD ") || (argU.startsWith("LOAD") && isDigit(argU[4]))) {
    String name = (argU.length() > 4) ? arg.substring(4) : "0";
    name.trim();
    if (name.length() == 0) name = "0";
    if (ensure_spiffs()) {
      File f = SPIFFS.open(("/files/" + name + ".txt").c_str(), "r");
      if (f) {
        mj_reply_line("NEW");
        String content = f.readString();
        f.close();
        mj_reply_raw(content.c_str());
        if (!content.endsWith("\n")) ij_push_key('\n');
      } else {
        mj_reply_comment("ERR: NOT FOUND");
      }
    }
  } else if (argU == "DELETE" || argU.startsWith("DELETE ") || (argU.startsWith("DELETE") && isDigit(argU[6]))) {
    String name = (argU.length() > 6) ? arg.substring(6) : "0";
    name.trim();
    if (name.length() == 0) name = "0";
    if (ensure_spiffs()) {
      bool ok = SPIFFS.remove(("/files/" + name + ".txt").c_str());
      mj_reply_comment(ok ? ("DELETED " + name) : "ERR: NOT FOUND");
    }
  } else if (argU == "FILES" || argU.startsWith("FILES")) {
    int a = 0, b = 32;
    String rest = (argU.length() > 5) ? arg.substring(5) : "";
    rest.trim();
    if (rest.length() > 0) {
      int comma = rest.indexOf(',');
      if (comma >= 0) {
        a = rest.substring(0, comma).toInt();
        b = rest.substring(comma + 1).toInt();
      } else {
        a = 0;
        b = rest.toInt();
      }
    }
    if (ensure_spiffs()) {
      for (int i = a; i <= b; i++) {
        String p = "/files/" + String(i) + ".txt";
        if (SPIFFS.exists(p.c_str())) {
          File f = SPIFFS.open(p.c_str(), "r");
          String first = "";
          if (f) {
            first = f.readStringUntil('\n');
            first.trim();
            f.close();
          }
          mj_reply_comment(String(i) + " " + first);
        }
      }
    }
  } else if (argU == "DIR" || argU.startsWith("DIR")) {
    String dir = (argU.length() > 3) ? arg.substring(3) : "/";
    dir.trim();
    if (dir.length() == 0) dir = "/";
    if (ensure_spiffs()) {
      File root = SPIFFS.open(dir.c_str(), "r");
      if (root && root.isDirectory()) {
        File f = root.openNextFile();
        while (f) {
          mj_reply_comment(String(f.name()) + " (" + String(f.size()) + "B)");
          f.close();
          f = root.openNextFile();
        }
        root.close();
      }
    }
  } else if (argU == "SDINIT") {
#if defined(IJ_SD_CS_PIN)
    if (ensure_sd(true)) {
      uint64_t mb = SD.cardSize() / (1024ULL * 1024ULL);
      mj_reply_comment("SD OK (" + String((uint32_t)mb) + "MB)");
    }
#else
    mj_reply_comment("ERR: NO SD ON THIS BOARD");
#endif
  } else if (argU == "SDSAVE" || argU.startsWith("SDSAVE ") || (argU.startsWith("SDSAVE") && isDigit(argU[6]))) {
#if defined(IJ_SD_CS_PIN)
    if (ensure_sd()) {
      String name = (argU.length() > 6) ? arg.substring(6) : "0";
      g_mj_save_path = resolve_sd_path(name);
      g_mj_save_buf = "";
      g_mj_save_started = false;
      g_mj_save_to_sd = true;
      g_mj_saving = true;
      mj_reply_line("LIST");
    }
#else
    mj_reply_comment("ERR: NO SD ON THIS BOARD");
#endif
  } else if (argU == "SDLOAD" || argU.startsWith("SDLOAD ") || (argU.startsWith("SDLOAD") && isDigit(argU[6]))) {
#if defined(IJ_SD_CS_PIN)
    if (ensure_sd()) {
      String name = (argU.length() > 6) ? arg.substring(6) : "0";
      String path = resolve_sd_path(name);
      sd_wait_display();
      File f = SD.open(path.c_str(), FILE_READ);
      if (!f && !name.startsWith("/")) {
        String alt = "/files" + path;
        f = SD.open(alt.c_str(), FILE_READ);
      }
      if (f && !f.isDirectory()) {
        mj_reply_line("NEW");
        String content = f.readString();
        f.close();
        mj_reply_raw(content.c_str());
        if (!content.endsWith("\n")) ij_push_key('\n');
      } else {
        if (f) f.close();
        mj_reply_comment("ERR: SD NOT FOUND");
      }
    }
#else
    mj_reply_comment("ERR: NO SD ON THIS BOARD");
#endif
  } else if (argU == "SDDEL" || argU.startsWith("SDDEL ") || (argU.startsWith("SDDEL") && isDigit(argU[5])) ||
             argU == "SDDELETE" || argU.startsWith("SDDELETE ") || (argU.startsWith("SDDELETE") && isDigit(argU[8]))) {
#if defined(IJ_SD_CS_PIN)
    if (ensure_sd()) {
      int off = argU.startsWith("SDDELETE") ? 8 : 5;
      String name = (argU.length() > off) ? arg.substring(off) : "0";
      String path = resolve_sd_path(name);
      sd_wait_display();
      bool ok = SD.remove(path.c_str());
      mj_reply_comment(ok ? ("SD DELETED " + path) : "ERR: SD NOT FOUND");
    }
#else
    mj_reply_comment("ERR: NO SD ON THIS BOARD");
#endif
  } else if (argU == "SDDIR" || argU.startsWith("SDDIR") || argU == "SDFILES" || argU.startsWith("SDFILES")) {
#if defined(IJ_SD_CS_PIN)
    if (ensure_sd()) {
      int off = argU.startsWith("SDFILES") ? 7 : 5;
      String dir = (argU.length() > off) ? arg.substring(off) : "/";
      dir.trim();
      if (dir.length() == 0) dir = "/";
      if (!dir.startsWith("/")) dir = "/" + dir;
      sd_wait_display();
      File root = SD.open(dir.c_str());
      if (root && root.isDirectory()) {
        File f = root.openNextFile();
        while (f) {
          if (f.isDirectory()) {
            mj_reply_comment(String(f.name()) + "/");
          } else {
            mj_reply_comment(String(f.name()) + " (" + String(f.size()) + "B)");
          }
          f.close();
          f = root.openNextFile();
        }
        root.close();
      } else {
        if (root) root.close();
        mj_reply_comment("ERR: SD DIR NOT FOUND");
      }
    }
#else
    mj_reply_comment("ERR: NO SD ON THIS BOARD");
#endif
  } else if (argU == "ICNT") {
    int cnt = 0;
    uint8_t hdr[4];
    for (int s = 1; s <= 19; s++) {
      if (ij_nvs_load(s, hdr, 4) > 0) cnt++;
    }
    ij_push_key((uint8_t)(64 + (cnt > 59 ? 59 : cnt)));
  } else if (argU.startsWith("INAME ")) {
    int target = arg.substring(6).toInt();
    int idx = 0;
    uint8_t buf[32];
    bool found = false;
    for (int s = 1; s <= 19; s++) {
      int r = ij_nvs_load(s, buf, 32);
      if (r > 0) {
        if (idx == target) {
          ij_push_key((uint8_t)(64 + s));
          String title = "";
          if (r >= 4) {
            int ln = (int)buf[0] | ((int)buf[1] << 8);
            int len = (int)buf[2];
            if (ln > 0 && len > 0 && len <= 29) {
              for (int k = 0; k < len; k++) {
                char ch = (char)buf[3 + k];
                if (ch == 0) break;
                if (k == 0 && ch == '\'') continue; // strip leading quote
                if ((uint8_t)ch >= 0x20 && (uint8_t)ch != 0x7F) title += ch;
              }
            }
          }
          title.trim();
          if (title.length() == 0) title = "SLOT " + String(s);
          if (title.length() > 18) title = title.substring(0, 18);
          for (size_t k = 0; k < title.length(); k++) ij_push_key((uint8_t)title[k]);
          ij_push_key('\n');
          found = true;
          break;
        }
        idx++;
      }
    }
    if (!found) {
      ij_push_key((uint8_t)64);
      ij_push_key('\n');
    }
  } else if (argU == "SCNT" || argU.startsWith("SNAME ") || argU.startsWith("SRUN ") || argU.startsWith("SDRUN ")) {
#if defined(IJ_SD_CS_PIN)
    auto get_sd_dir = [&]() -> String {
      if (SD.exists("/ij")) return "/ij";
      if (SD.exists("/files")) return "/files";
      return "/ij";
    };
    auto is_bas_file = [&](const String& fname) -> bool {
      String base = fname;
      int sl = base.lastIndexOf('/');
      if (sl >= 0) base = base.substring(sl + 1);
      if (base.length() == 0 || base.startsWith(".")) return false;
      String low = base;
      low.toLowerCase();
      return low.endsWith(".bas") || low.endsWith(".txt");
    };
    bool quiet = (argU == "SCNT" || argU.startsWith("SNAME "));
    if (!ensure_sd(false, quiet)) {
      if (argU == "SCNT") ij_push_key((uint8_t)64);
      else if (argU.startsWith("SNAME ")) ij_push_key('\n');
    } else {
      ij_spi_lock();
      String dir = get_sd_dir();
      sd_wait_display();
      if (argU == "SCNT") {
        int cnt = 0;
        File root = SD.open(dir.c_str());
        if (root && root.isDirectory()) {
          File f = root.openNextFile();
          while (f) {
            if (!f.isDirectory() && is_bas_file(String(f.name()))) cnt++;
            f.close();
            if (cnt >= 59) break;
            f = root.openNextFile();
          }
          root.close();
        } else if (root) {
          root.close();
        }
        ij_push_key((uint8_t)(64 + cnt));
      } else if (argU.startsWith("SNAME ")) {
        int target = arg.substring(6).toInt();
        int idx = 0;
        String title = "";
        File root = SD.open(dir.c_str());
        if (root && root.isDirectory()) {
          File f = root.openNextFile();
          while (f) {
            if (!f.isDirectory() && is_bas_file(String(f.name()))) {
              if (idx == target) {
                String fname = String(f.name());
                int sl = fname.lastIndexOf('/');
                if (sl >= 0) fname = fname.substring(sl + 1);
                // Read first line to see if it has 'TITLE
                String line1 = f.readStringUntil('\n');
                line1.trim();
                int qpos = line1.indexOf('\'');
                if (qpos >= 0) {
                  title = line1.substring(qpos + 1);
                  title.trim();
                }
                if (title.length() == 0) {
                  int dot = fname.lastIndexOf('.');
                  title = (dot > 0) ? fname.substring(0, dot) : fname;
                }
                f.close();
                break;
              }
              idx++;
            }
            f.close();
            f = root.openNextFile();
          }
          root.close();
        } else if (root) {
          root.close();
        }
        if (title.length() > 54) title = title.substring(0, 54);
        mj_reply_raw(title.c_str());
        ij_push_key('\n');
      } else {
        // SRUN / SDRUN <idx_or_name>
        String sub = argU.startsWith("SDRUN ") ? arg.substring(6) : arg.substring(5);
        sub.trim();
        bool is_num = (sub.length() > 0);
        for (size_t k = 0; k < sub.length(); k++) {
          if (!isDigit((unsigned char)sub[k])) { is_num = false; break; }
        }
        String target_path = "";
        if (is_num) {
          int target = sub.toInt();
          int idx = 0;
          File root = SD.open(dir.c_str());
          if (root && root.isDirectory()) {
            File f = root.openNextFile();
            while (f) {
              if (!f.isDirectory() && is_bas_file(String(f.name()))) {
                if (idx == target) {
                  String fn = String(f.name());
                  target_path = fn.startsWith("/") ? fn : (dir + "/" + fn);
                  f.close();
                  break;
                }
                idx++;
              }
              f.close();
              f = root.openNextFile();
            }
            root.close();
          } else if (root) {
            root.close();
          }
        } else {
          target_path = sub.startsWith("/") ? sub : (dir + "/" + sub);
        }
        if (target_path.length() > 0) {
          File f = SD.open(target_path.c_str(), FILE_READ);
          if (f && !f.isDirectory()) {
            mj_reply_line("NEW");
            String content = f.readString();
            f.close();
            mj_reply_raw(content.c_str());
            if (!content.endsWith("\n")) ij_push_key('\n');
            mj_reply_line("RUN");
          } else {
            if (f) f.close();
            mj_reply_comment("ERR: SD NOT FOUND");
          }
        } else {
          mj_reply_comment("ERR: SD NOT FOUND");
        }
      }
      ij_spi_unlock();
    }
#else
    if (argU == "SCNT") ij_push_key((uint8_t)64);
    else if (argU.startsWith("SNAME ")) ij_push_key('\n');
    else mj_reply_comment("ERR: NO SD ON THIS BOARD");
#endif
  } else if (argU.startsWith("SDWRITE ")) {
#if defined(IJ_SD_CS_PIN)
    if (ensure_sd()) {
      String rest = arg.substring(8);
      rest.trim();
      int sp = rest.indexOf(' ');
      String name = (sp >= 0) ? rest.substring(0, sp) : rest;
      String txt = (sp >= 0) ? rest.substring(sp + 1) : "";
      String path = resolve_sd_path(name);
      sd_wait_display();
      File f = SD.open(path.c_str(), FILE_APPEND);
      if (f) {
        f.println(txt);
        f.close();
        mj_reply_comment("SD WROTE " + path);
      } else {
        mj_reply_comment("ERR: SD WRITE FAIL");
      }
    }
#else
    mj_reply_comment("ERR: NO SD ON THIS BOARD");
#endif
  } else if (argU == "SDREAD" || argU.startsWith("SDREAD ")) {
#if defined(IJ_SD_CS_PIN)
    if (ensure_sd()) {
      String name = (argU.length() > 7) ? arg.substring(7) : "0";
      String path = resolve_sd_path(name);
      sd_wait_display();
      File f = SD.open(path.c_str(), FILE_READ);
      if (f && !f.isDirectory()) {
        while (f.available()) {
          String line = f.readStringUntil('\n');
          line.replace("\r", "");
          mj_reply_comment(line);
        }
        f.close();
      } else {
        if (f) f.close();
        mj_reply_comment("ERR: SD NOT FOUND");
      }
    }
#else
    mj_reply_comment("ERR: NO SD ON THIS BOARD");
#endif
  } else if (argU == "SETRTC" || argU.startsWith("SETRTC ")) {
    if (WiFi.status() != WL_CONNECTED) {
      mj_reply_comment("ERR: WiFi not connected");
      return;
    }
    String srv = (argU.length() > 7) ? arg.substring(7) : "ntp.jst.mfeed.ad.jp";
    srv.trim();
    configTime(9 * 3600, 0, srv.c_str(), "pool.ntp.org");
    struct tm ti;
    if (getLocalTime(&ti, 5000)) {
      mj_reply_comment("RTC SYNC OK");
    } else {
      mj_reply_comment("ERR: NTP TIMEOUT");
    }
  } else if (argU == "GETRTC" || argU.startsWith("GETRTC ") || argU == "NTP") {
    struct tm ti;
    if (!getLocalTime(&ti, 200)) {
      if (WiFi.status() == WL_CONNECTED) {
        configTime(9 * 3600, 0, "ntp.jst.mfeed.ad.jp", "pool.ntp.org");
        if (!getLocalTime(&ti, 5000)) {
          mj_reply_comment("ERR: NTP TIMEOUT");
          return;
        }
      } else {
        mj_reply_comment("ERR: TIME NOT SET");
        return;
      }
    }
    int mode = 0;
    if (argU.startsWith("GETRTC ")) mode = arg.substring(7).toInt();
    char buf[32];
    switch (mode) {
      case 1: snprintf(buf, sizeof(buf), "%04d", ti.tm_year + 1900); break;
      case 2: snprintf(buf, sizeof(buf), "%02d", ti.tm_mon + 1); break;
      case 3: snprintf(buf, sizeof(buf), "%02d", ti.tm_mday); break;
      case 4: snprintf(buf, sizeof(buf), "%02d", ti.tm_hour); break;
      case 5: snprintf(buf, sizeof(buf), "%02d", ti.tm_min); break;
      case 6: snprintf(buf, sizeof(buf), "%02d", ti.tm_sec); break;
      case 7: snprintf(buf, sizeof(buf), "%d", ti.tm_wday); break;
      case 8: snprintf(buf, sizeof(buf), "%04d/%02d/%02d", ti.tm_year + 1900, ti.tm_mon + 1, ti.tm_mday); break;
      case 9: snprintf(buf, sizeof(buf), "%02d:%02d:%02d", ti.tm_hour, ti.tm_min, ti.tm_sec); break;
      default: snprintf(buf, sizeof(buf), "%04d/%02d/%02d %02d:%02d:%02d", ti.tm_year + 1900, ti.tm_mon + 1, ti.tm_mday, ti.tm_hour, ti.tm_min, ti.tm_sec); break;
    }
    mj_reply_comment(String(buf));
  } else if (argU == "ROT" || argU.startsWith("ROT ")) {
    if (argU == "ROT") {
      int r = ij_get_disp_rot();
      mj_reply_comment("ROT " + String(r < 0 ? 0 : r * 90));
    } else {
      String rarg = arg.substring(4);
      rarg.trim();
      String rargU = rarg;
      rargU.toUpperCase();
      if (rargU == "RESET" || rargU == "DEFAULT") {
        ij_set_disp_rot(-1);
        if (g_mj_prefs.begin("micjack", false)) {
          g_mj_prefs.remove("disp_rot");
          g_mj_prefs.end();
        }
        mj_reply_comment("ROT DEFAULT");
      } else {
        int r = rarg.toInt();
        ij_set_disp_rot(r);
        if (g_mj_prefs.begin("micjack", false)) {
          g_mj_prefs.putChar("disp_rot", (int8_t)ij_get_disp_rot());
          g_mj_prefs.end();
        }
        mj_reply_comment("ROT OK");
      }
    }
  } else if (argU == "SCREEN" || argU.startsWith("SCREEN ")) {
    if (argU == "SCREEN") {
      mj_reply_comment("SCREEN " + String(ij_get_screen_w()) + " " + String(ij_get_screen_h()));
    } else {
      String sarg = arg.substring(7);
      sarg.trim();
      sarg.replace(",", " ");
      String sargU = sarg;
      sargU.toUpperCase();
      if (sargU == "RESET" || sargU == "DEFAULT" || sargU == "0") {
        ij_set_screen_size(0, 0);
        mj_reply_comment("SCREEN 32 24 (DEFAULT)");
      } else {
        int sp = sarg.indexOf(' ');
        if (sp > 0) {
          int sw = sarg.substring(0, sp).toInt();
          String rest = sarg.substring(sp + 1);
          rest.trim();
          int sh = rest.toInt();
          if (ij_set_screen_size(sw, sh) == 0) {
            mj_reply_comment("SCREEN " + String(sw) + " " + String(sh) + " OK");
          } else {
            mj_reply_comment("SCREEN ERR (W:4..64, H:4..48, W*H<=768)");
          }
        } else {
          mj_reply_comment("USE: MJ SCREEN [<W> <H>|RESET]");
        }
      }
    }
  } else if (argU == "FONT" || argU.startsWith("FONT ")) {
    int sp = arg.indexOf(' ');
    if (sp < 0) {
      int f = ij_get_font_mode();
      mj_reply_comment(String("FONT ") + (f ? "1 (8x8 Misaki)" : "0 (16x16 Shinonome)"));
    } else {
      String v = arg.substring(sp + 1);
      v.trim();
      v.toUpperCase();
      int f = (v == "8" || v == "8X8" || v == "MISAKI" || v.toInt() == 1) ? 1 : 0;
      ij_set_font_mode(f);
      mj_reply_comment(String("FONT ") + (f ? "1 (8x8 Misaki)" : "0 (16x16 Shinonome)"));
    }
  } else if (argU == "IME" || argU.startsWith("IME ") || argU == "JP" || argU.startsWith("JP ") ||
             argU == "IM0" || argU == "IM1" || argU == "IM2" || argU == "IM3") {
    const char* names[4] = {
      "0 (ASCII)",
      "1 (\xE3\x81\xB2\xE3\x82\x89\xE3\x81\x8C\xE3\x81\xAA)",
      "2 (\xE3\x82\xAB\xE3\x82\xBF\xE3\x82\xAB\xE3\x83\x8A)",
      "3 (\xE3\x81\x8B\xE3\x81\xAA\xE6\xBC\xA2\xE5\xAD\x97)"
    };
    if (argU == "IM0" || argU == "IM1" || argU == "IM2" || argU == "IM3") {
      int m = argU[2] - '0';
      ij_set_ime_mode(m);
      mj_reply_comment("IME " + String(names[m]));
    } else {
      int sp = arg.indexOf(' ');
      if (sp < 0) {
        int m = ij_get_ime_mode();
        mj_reply_comment("IME " + String(names[(m >= 0 && m <= 3) ? m : 0]));
      } else {
        String v = arg.substring(sp + 1);
        v.trim();
        v.toUpperCase();
        int m = 0;
        if (v == "HIRA" || v == "HIRAGANA") m = 1;
        else if (v == "KANA" || v == "KATAKANA") m = 2;
        else if (v == "KANJI" || v == "JP") m = 3;
        else m = v.toInt();
        if (m < 0 || m > 3) m = 0;
        ij_set_ime_mode(m);
        mj_reply_comment("IME " + String(names[m]));
      }
    }
  } else if (argU == "BTS") {
    ij_ble_kbd_handle_cmd("SCAN");
  } else if (argU == "BTC" || argU.startsWith("BTC ")) {
    String rest = (arg.length() > 4) ? arg.substring(4) : "";
    ij_ble_kbd_handle_cmd("CONN " + rest);
  } else if (argU == "BTD") {
    ij_ble_kbd_handle_cmd("DISC");
  } else if (argU == "BTF") {
    ij_ble_kbd_handle_cmd("FORGET");
  } else if (argU == "BTL") {
    ij_ble_kbd_handle_cmd("STAT");
  } else if (argU == "CONF") {
    bool conn = (WiFi.status() == WL_CONNECTED);
    String ip = conn ? WiFi.localIP().toString() : WiFi.softAPIP().toString();
    String ssid = conn ? WiFi.SSID() : WiFi.softAPSSID();
    mj_reply_comment(String("BOARD: ") + IJ_BOARD_NAME + " (MisoJam M5 " IJM5_VER_STR ")");
    mj_reply_comment(String("WIFI: ") + (conn ? "CONNECTED" : "OFF/AP") + " SSID=" + ssid + " IP=" + ip);
    mj_reply_comment(String("BLE: ") + (ij_ble_kbd_is_connected() ? "CONNECTED" : "OFF"));
    char pbuf[128];
    int utx = IJ_UART_TX, urx = IJ_UART_RX;
    ij_get_uart_pins(&utx, &urx);
    snprintf(pbuf, sizeof(pbuf), "PINS: TX=%d RX=%d I2C=%d/%d%s HEAP=%u/%u",
             utx, urx, IJ_I2C_SDA, IJ_I2C_SCL, ij_get_i2c_disabled() ? "(OFF)" : "",
             (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
    mj_reply_comment(String(pbuf));
    char cbuf[160];
    ij_get_pin_cfg_str(cbuf, sizeof(cbuf));
    if (cbuf[0]) mj_reply_comment(String("PINCFG: ") + cbuf);
    ij_get_rgb_cfg_str(cbuf, sizeof(cbuf));
    if (cbuf[0]) mj_reply_comment(String("RGBCFG: ") + cbuf);
    ij_get_ir_cfg_str(cbuf, sizeof(cbuf));
    if (cbuf[0]) mj_reply_comment(String("IRCFG: ") + cbuf);
    ij_get_faces_cfg_str(cbuf, sizeof(cbuf));
    if (strcmp(cbuf, "KBD") != 0) mj_reply_comment(String("FACES: ") + cbuf);
#if IJ_EXT_ILI9341
    {
      int m = ij_get_ext_lcd_pin_mode();
      const char* mname = (m == 2) ? "CUSTOM" : ((m == 1) ? "OUT" : "STD");
      int sck = -1, mosi = -1, dc = -1, cs = -1, rst = -1;
      ij_get_ext_lcd_pins(&sck, &mosi, &dc, &cs, &rst);
      int bl = ij_get_ext_lcd_bl_pin();
      snprintf(cbuf, sizeof(cbuf), "EXTLCDPIN %d (%s): %d,%d,%d,%d,%d BL=%d",
               m, mname, sck, mosi, dc, cs, rst, bl);
      mj_reply_comment(String(cbuf));
      int t_cs = -1, t_irq = -1, t_miso = -1, t_sd = -1;
      ij_get_touch_pins(&t_cs, &t_irq, &t_miso, &t_sd);
      if (t_cs >= 0) {
        snprintf(cbuf, sizeof(cbuf), "TOUCHPIN: CS=%d IRQ=%d MISO=%d SD=%d",
                 t_cs, t_irq, t_miso, t_sd);
        mj_reply_comment(String(cbuf));
      }
    }
#endif
  } else if (argU == "RESET") {
    mj_reply_comment(String("RESET: ") + mj_reset_reason_str(esp_reset_reason()));
  } else if (argU == "EXTLCDPIN" || argU.startsWith("EXTLCDPIN ")) {
    if (argU == "EXTLCDPIN") {
      int m = ij_get_ext_lcd_pin_mode();
      const char* mname = (m == 2) ? "CUSTOM" : ((m == 1) ? "OUT" : "STD");
      int sck = -1, mosi = -1, dc = -1, cs = -1, rst = -1;
      ij_get_ext_lcd_pins(&sck, &mosi, &dc, &cs, &rst);
      int bl = ij_get_ext_lcd_bl_pin();
      char pbuf[112];
      snprintf(pbuf, sizeof(pbuf), "EXTLCDPIN %d (%s): SCK=%d MOSI=%d DC=%d CS=%d RST=%d BL=%d",
               m, mname, sck, mosi, dc, cs, rst, bl);
      mj_reply_comment(String(pbuf));
    } else {
      String parg = arg.substring(10);
      parg.trim();
      String pargU = parg;
      pargU.toUpperCase();
      int next_m = -1;
      int csck = -1, cmosi = -1, cdc = -1, ccs = -1, crst = -1, cbl = -1;
      if (pargU == "0" || pargU == "STD" || pargU == "DEFAULT" || pargU == "RESET") next_m = 0;
      else if (pargU == "1" || pargU == "OUT") next_m = 1;
      else {
        String norm = parg;
        norm.replace(",", " ");
        int n = sscanf(norm.c_str(), "%d %d %d %d %d %d", &csck, &cmosi, &cdc, &ccs, &crst, &cbl);
        if (n >= 5 && csck >= 0 && cmosi >= 0 && cdc >= 0 && ccs >= 0) {
          next_m = 2;
        }
      }
      if (next_m < 0) {
        mj_reply_comment("USE: MJ EXTLCDPIN [STD|OUT|<sck> <mosi> <dc> <cs> <rst> [bl]]");
      } else {
        if (g_mj_prefs.begin("micjack", false)) {
          if (next_m == 0) {
            g_mj_prefs.remove("ext_lcd_pin");
            g_mj_prefs.remove("ext_lcd_pins");
          } else if (next_m == 1) {
            g_mj_prefs.putUChar("ext_lcd_pin", 1);
            g_mj_prefs.remove("ext_lcd_pins");
          } else {
            char pstr[48];
            snprintf(pstr, sizeof(pstr), "%d,%d,%d,%d,%d,%d", csck, cmosi, cdc, ccs, crst, cbl);
            g_mj_prefs.putUChar("ext_lcd_pin", 2);
            g_mj_prefs.putString("ext_lcd_pins", pstr);
          }
          g_mj_prefs.end();
        }
        const char* mname = (next_m == 2) ? "CUSTOM" : ((next_m == 1) ? "OUT" : "STD");
        mj_reply_comment(String("EXTLCDPIN ") + String(next_m) + " (" + mname + ") (REBOOTING)");
        delay(250);
        ESP.restart();
      }
    }
  } else if (argU == "EXTLCD" || argU.startsWith("EXTLCD ")) {
    static const char* kLcdNames[] = {
      "ILI9341 (320x240)", "ST7796 (480x320)", "ILI9488 (480x320)",
      "ST7789 (240x320)", "ST7789 Inv (240x320)", "ST7796 Inv (480x320)"
    };
    if (argU == "EXTLCD") {
      uint8_t cur = 0;
      if (g_mj_prefs.begin("micjack", true)) {
        cur = g_mj_prefs.getUChar("ext_lcd", 0);
        g_mj_prefs.end();
      }
      if (cur > 5) cur = 0;
      mj_reply_comment(String("EXTLCD ") + String(cur) + ": " + kLcdNames[cur]);
    } else {
      int v = arg.substring(7).toInt();
      if (v < 0 || v > 5) {
        mj_reply_comment("USE: MJ EXTLCD 0(ILI9341)/1(ST7796)/2(ILI9488)/3(ST7789)/4(ST7789 Inv)/5(ST7796 Inv)");
      } else {
        if (g_mj_prefs.begin("micjack", false)) {
          g_mj_prefs.putUChar("ext_lcd", (uint8_t)v);
          g_mj_prefs.end();
        }
        mj_reply_comment(String("EXTLCD ") + String(v) + ": " + kLcdNames[v] + " (REBOOTING)");
        delay(250);
        ESP.restart();
      }
    }
  } else if (argU == "TOUCH") {
    int tp = 0, tx = 0, ty = 0, tcx = 0, tcy = 0;
    ij_touch_read(&tp, &tx, &ty, &tcx, &tcy);
    mj_reply_comment(String(tp ? 1 : 0) + "," + String(tx) + "," + String(ty));
  } else if (argU == "TOUCHCAL" || argU.startsWith("TOUCHCAL ")) {
    String parg = (arg.length() > 9) ? arg.substring(9) : "";
    parg.trim();
    parg.toUpperCase();
    if (parg == "RESET" || parg == "CLEAR") {
      if (g_mj_prefs.begin("micjack", false)) {
        g_mj_prefs.remove("touch_cal");
        g_mj_prefs.end();
      }
      mj_reply_comment("TOUCHCAL RESET (REBOOTING)");
      delay(250);
      ESP.restart();
    } else {
      ij_touch_start_cal();
      mj_reply_comment("TOUCHCAL: TOUCH 4 CORNERS");
    }
  } else if (argU == "TOUCHPIN" || argU.startsWith("TOUCHPIN ")) {
    if (argU == "TOUCHPIN") {
      int t_cs = -1, t_irq = -1, t_miso = -1, t_sd = -1;
      ij_get_touch_pins(&t_cs, &t_irq, &t_miso, &t_sd);
      if (t_cs < 0) {
        mj_reply_comment("TOUCHPIN OFF");
      } else {
        char pbuf[80];
        snprintf(pbuf, sizeof(pbuf), "TOUCHPIN CS=%d IRQ=%d MISO=%d SD_CS=%d",
                 t_cs, t_irq, t_miso, t_sd);
        mj_reply_comment(String(pbuf));
      }
    } else {
      String parg = arg.substring(9);
      parg.trim();
      String pargU = parg;
      pargU.toUpperCase();
      if (pargU == "OFF" || pargU == "NONE" || pargU == "RESET" || pargU == "-1") {
        if (g_mj_prefs.begin("micjack", false)) {
          g_mj_prefs.remove("touch_pins");
          g_mj_prefs.end();
        }
        mj_reply_comment("TOUCHPIN OFF (REBOOTING)");
        delay(250);
        ESP.restart();
      } else {
        String norm = parg;
        norm.replace(",", " ");
        int t_cs = -1, t_irq = -1, t_miso = -1, t_sd = -1;
        int n = sscanf(norm.c_str(), "%d %d %d %d", &t_cs, &t_irq, &t_miso, &t_sd);
        if (n >= 1 && t_cs >= 0) {
          if (g_mj_prefs.begin("micjack", false)) {
            char pstr[40];
            snprintf(pstr, sizeof(pstr), "%d,%d,%d,%d", t_cs, t_irq, t_miso, t_sd);
            g_mj_prefs.putString("touch_pins", pstr);
            g_mj_prefs.end();
          }
          char pbuf[96];
          snprintf(pbuf, sizeof(pbuf), "TOUCHPIN CS=%d IRQ=%d MISO=%d SD_CS=%d (REBOOTING)",
                   t_cs, t_irq, t_miso, t_sd);
          mj_reply_comment(String(pbuf));
          delay(250);
          ESP.restart();
        } else {
          mj_reply_comment("USE: MJ TOUCHPIN [<cs> <irq> <miso> [sd_cs] | OFF]");
        }
      }
    }
  } else if (argU == "RGBPIN" || argU.startsWith("RGBPIN ")) {
    String rest = (arg.length() > 7) ? arg.substring(7) : "";
    rest.trim();
    char rbuf[160];
    int rc = ij_cmd_rgbpin(rest.c_str(), rbuf, sizeof(rbuf));
    if (rc == 0 && rest.length() > 0) {
      char cfg[96];
      ij_get_rgb_cfg_str(cfg, sizeof(cfg));
      if (g_mj_prefs.begin("micjack", false)) {
        if (cfg[0]) g_mj_prefs.putString("rgb_cfg", cfg);
        else g_mj_prefs.remove("rgb_cfg");
        g_mj_prefs.end();
      }
    }
    mj_reply_comment(String(rbuf));
  } else if (argU == "PIN" || argU.startsWith("PIN ")) {
    String rest = (arg.length() > 4) ? arg.substring(4) : "";
    rest.trim();
    char rbuf[220];
    int rc = ij_cmd_pin(rest.c_str(), rbuf, sizeof(rbuf));
    if (rc == 0 && rest.length() > 0) {
      char cfg[220];
      ij_get_pin_cfg_str(cfg, sizeof(cfg));
      if (g_mj_prefs.begin("micjack", false)) {
        if (cfg[0]) g_mj_prefs.putString("pin_cfg", cfg);
        else g_mj_prefs.remove("pin_cfg");
        g_mj_prefs.end();
      }
    }
    String s = String(rbuf);
    int nl = s.indexOf('\n');
    if (nl >= 0) {
      mj_reply_comment(s.substring(0, nl));
      mj_reply_comment(s.substring(nl + 1));
    } else {
      mj_reply_comment(s);
    }
  } else if (argU == "FACES" || argU.startsWith("FACES ")) {
    String rest = (arg.length() > 6) ? arg.substring(6) : "";
    rest.trim();
    char rbuf[128];
    int rc = ij_cmd_faces(rest.c_str(), rbuf, sizeof(rbuf));
    if (rc == 0 && rest.length() > 0) {
      String ru = rest;
      ru.toUpperCase();
      if (ru != "STAT") {
        char cfg[24];
        ij_get_faces_cfg_str(cfg, sizeof(cfg));
        if (g_mj_prefs.begin("micjack", false)) {
          if (strcmp(cfg, "KBD") == 0) g_mj_prefs.remove("faces_cfg");
          else g_mj_prefs.putString("faces_cfg", cfg);
          g_mj_prefs.end();
        }
      }
    }
    mj_reply_comment(String(rbuf));
  } else if (argU == "I2C" || argU.startsWith("I2C ")) {
    String rest = (arg.length() > 4) ? arg.substring(4) : "";
    char rbuf[192];
    ij_cmd_i2c(rest.c_str(), rbuf, sizeof(rbuf));
    mj_reply_comment(String(rbuf));
  } else if (argU == "ENV" || argU.startsWith("ENV ")) {
    String rest = (arg.length() > 4) ? arg.substring(4) : "";
    rest.trim();
    char rbuf[96];
    ij_cmd_env(rest.c_str(), rbuf, sizeof(rbuf));
    mj_reply_comment(String(rbuf));
  } else if (argU == "IR" || argU.startsWith("IR ")) {
    String rest = (arg.length() > 3) ? arg.substring(3) : "";
    rest.trim();
    char rbuf[256];
    int rc = ij_cmd_ir(rest.c_str(), rbuf, sizeof(rbuf));
    if (rc == 0 && rest.length() > 0) {
      String ru = rest;
      ru.toUpperCase();
      if (ru == "DEFAULT" || ru == "RESET" || ru == "GROVE" || ru.startsWith("PIN ")) {
        char cfg[64];
        ij_get_ir_cfg_str(cfg, sizeof(cfg));
        if (g_mj_prefs.begin("micjack", false)) {
          if (cfg[0]) g_mj_prefs.putString("ir_cfg", cfg);
          else g_mj_prefs.remove("ir_cfg");
          g_mj_prefs.end();
        }
      }
    }
    mj_reply_comment(String(rbuf));
  } else {
    mj_reply_comment("ERR: UNKNOWN MJ CMD");
  }
}

void ij_micjack_init(void) {
  if (g_mj_prefs.begin("micjack", true)) {
    String home = mj_pref_get_str(g_mj_prefs, "home", "");
    if (home.length() > 0) g_mj_home = home;
    String ssid = mj_pref_get_str(g_mj_prefs, "ssid", "");
    String pwd = mj_pref_get_str(g_mj_prefs, "pwd", "");
    int8_t disp_rot = g_mj_prefs.getChar("disp_rot", -1);
    String pin_cfg = mj_pref_get_str(g_mj_prefs, "pin_cfg", "");
    String rgb_cfg = mj_pref_get_str(g_mj_prefs, "rgb_cfg", "");
    String ir_cfg = mj_pref_get_str(g_mj_prefs, "ir_cfg", "");
    String faces_cfg = mj_pref_get_str(g_mj_prefs, "faces_cfg", "");
    g_mj_prefs.end();
    if (disp_rot >= 0 && disp_rot <= 3) {
      ij_set_disp_rot(disp_rot);
    }
    char rbuf[256];
    if (faces_cfg.length() > 0) ij_cmd_faces(faces_cfg.c_str(), rbuf, sizeof(rbuf));
    if (pin_cfg.length() > 0) ij_cmd_pin(pin_cfg.c_str(), rbuf, sizeof(rbuf));
    if (rgb_cfg.length() > 0) ij_cmd_rgbpin(rgb_cfg.c_str(), rbuf, sizeof(rbuf));
    if (ir_cfg.length() > 0) ij_cmd_ir(ir_cfg.c_str(), rbuf, sizeof(rbuf));
    if (ssid.length() > 0) {
      WiFi.mode(WIFI_STA);
      WiFi.setAutoReconnect(true);
      WiFi.begin(ssid.c_str(), pwd.c_str());
      g_auto_sta_pending = true;
      g_auto_sta_start_ms = millis();
    } else {
      WiFi.mode(WIFI_STA);
      WiFi.setAutoReconnect(false);
    }
  }
  ij_ble_kbd_init();
}

void ij_micjack_loop(void) {
  ij_ble_kbd_loop();
  if (g_auto_sta_pending) {
    if (WiFi.status() == WL_CONNECTED) {
      g_auto_sta_pending = false;
    } else if (millis() - g_auto_sta_start_ms >= 8000) {
      g_auto_sta_pending = false;
      WiFi.setAutoReconnect(false);
      WiFi.disconnect(false);
      delay(80);
      bool has_reg = false;
      if (g_mj_prefs.begin("mj_reg", true)) {
        for (int i = 0; i < 8; i++) {
          if (mj_pref_get_str(g_mj_prefs, ("s" + String(i)).c_str(), "").length() > 0) {
            has_reg = true;
            break;
          }
        }
        g_mj_prefs.end();
      }
      if (has_reg && !g_apl_scanning) {
        WiFi.scanDelete();
        if (WiFi.scanNetworks(true) != WIFI_SCAN_FAILED) {
          g_auto_reg_scanning = true;
          g_auto_sta_start_ms = millis();
        }
      }
    }
  }
  if (g_auto_reg_scanning) {
    int n = WiFi.scanComplete();
    if (n >= 0) {
      g_auto_reg_scanning = false;
      String best_s = "", best_p = "";
      int best_rssi = -999;
      if (g_mj_prefs.begin("mj_reg", true)) {
        for (int slot = 0; slot < 8; slot++) {
          String rs = mj_pref_get_str(g_mj_prefs, ("s" + String(slot)).c_str(), "");
          if (rs.length() == 0) continue;
          for (int i = 0; i < n; i++) {
            if (WiFi.SSID(i) == rs && WiFi.RSSI(i) > best_rssi) {
              best_rssi = WiFi.RSSI(i);
              best_s = rs;
              best_p = mj_pref_get_str(g_mj_prefs, ("p" + String(slot)).c_str(), "");
            }
          }
        }
        g_mj_prefs.end();
      }
      WiFi.scanDelete();
      if (best_s.length() > 0) {
        if (g_mj_prefs.begin("micjack", false)) {
          g_mj_prefs.putString("ssid", best_s);
          g_mj_prefs.putString("pwd", best_p);
          g_mj_prefs.end();
        }
        WiFi.setAutoReconnect(true);
        WiFi.begin(best_s.c_str(), best_p.c_str());
      }
    } else if (n == WIFI_SCAN_FAILED || (millis() - g_auto_sta_start_ms > 10000)) {
      g_auto_reg_scanning = false;
      WiFi.scanDelete();
    }
  }
  if (g_apl_request && !g_apl_scanning) {
    g_apl_request = false;
    ensure_wifi_sta();
    if (WiFi.status() != WL_CONNECTED) {
      WiFi.disconnect(false);
      uint32_t wt = millis();
      while (millis() - wt < 500) {
        wl_status_t st = WiFi.status();
        if (st == WL_DISCONNECTED || st == WL_IDLE_STATUS || st == WL_NO_SSID_AVAIL) break;
        delay(20);
      }
    }
    WiFi.scanDelete();
    g_apl_scanning = true;
    g_apl_scan_start_ms = millis();
    int r = WiFi.scanNetworks(true);
    if (r == WIFI_SCAN_FAILED) {
      delay(300);
      r = WiFi.scanNetworks(true);
    }
    if (r == WIFI_SCAN_FAILED) {
      wifi_scan_config_t cfg = {};
      cfg.scan_type = WIFI_SCAN_TYPE_ACTIVE;
      cfg.scan_time.active.min = 100;
      cfg.scan_time.active.max = 300;
      esp_err_t err = esp_wifi_scan_start(&cfg, false);
      g_apl_scanning = false;
      mj_reply_comment(String("NO AP (-2 ") + esp_err_to_name(err) + " m=" + String((int)WiFi.getMode()) + " s=" + String((int)WiFi.status()) + ")");
    }
  }
  if (g_apl_scanning) {
    int n = WiFi.scanComplete();
    if (n >= 0) {
      g_apl_scanning = false;
      if (n == 0) {
        mj_reply_comment("NO AP (0)");
      } else {
        for (int i = 0; i < 10; i++) g_aplist[i] = "";
        for (int i = 0; i < n && i < 16; i++) {
          String s = WiFi.SSID(i);
          if (i < 10) {
            g_aplist[i] = s;
            mj_reply_comment(String(i) + ":" + s + " (" + String(WiFi.RSSI(i)) + "dBm)");
          } else {
            mj_reply_comment(s + " (" + String(WiFi.RSSI(i)) + "dBm)");
          }
        }
      }
      WiFi.scanDelete();
    } else if (n == WIFI_SCAN_FAILED || (millis() - g_apl_scan_start_ms > 12000)) {
      g_apl_scanning = false;
      WiFi.scanDelete();
      mj_reply_comment("NO AP (" + String(n) + ")");
    }
  }
  if (g_web_svr) {
    g_web_svr->handleClient();
  }
  if (g_udp_started) {
    int pkt = g_udp.parsePacket();
    if (pkt > 0) {
      String msg = g_udp.readString();
      mj_reply_raw(msg.c_str());
      if (!msg.endsWith("\n")) ij_push_key('\n');
    }
  }
  if (g_tcp_mode) {
    if (g_tcp_client.available()) {
      String msg = "";
      while (g_tcp_client.available() && msg.length() < 256) {
        char c = (char)g_tcp_client.read();
        if (c != '\r') msg += c;
      }
      if (msg.length() > 0) mj_reply_raw(msg.c_str());
    }
    if (!g_tcp_client.connected()) {
      g_tcp_client.stop();
      g_tcp_mode = false;
      mj_reply_comment("TCP CLOSED");
    }
  }
}

void ij_micjack_start_web_ap(void) {
  mj_start_web_server(true);
}

void ij_micjack_get_qr_info(bool* is_ap, char* ap_ssid, int ssid_len, char* url, int url_len) {
  bool ap = (WiFi.status() != WL_CONNECTED);
  if (is_ap) *is_ap = ap;
  if (ap_ssid && ssid_len > 0) {
    String s = WiFi.softAPSSID();
    if (s.length() == 0) s = "IJM5Stack";
    snprintf(ap_ssid, ssid_len, "%s", s.c_str());
  }
  if (url && url_len > 0) {
    IPAddress ip = ap ? WiFi.softAPIP() : WiFi.localIP();
    snprintf(url, url_len, "http://%s/", ip.toString().c_str());
  }
}

void ij_micjack_feed_byte(uint8_t b) {
  static int s_lc_skip = 0;
  if (s_lc_skip > 0) {
    s_lc_skip--;
    return;
  }
  if (b == 0x15) { // IchigoJam LC control code: 0x15, X+32, Y+32
    s_lc_skip = 2;
    g_mj_pos = 0;
    return;
  }
  if (b == '\r' || b == '\n') {
    if (g_mj_pos > 0) {
      g_mj_line[g_mj_pos] = '\0';
      g_mj_pos = 0;
      const char* line = g_mj_line;
      while (*line == ' ') line++;
      if (*line == '\0' && !g_mj_saving && !g_mj_posting) return;
      if (g_mj_saving || g_mj_posting ||
          strncasecmp(line, "MJ ", 3) == 0 ||
          strncasecmp(line, "TJ ", 3) == 0 ||
          strncasecmp(line, "FP ", 3) == 0 ||
          strcasecmp(line, "BJ") == 0 ||
          strncasecmp(line, "BJ ", 3) == 0 ||
          strncasecmp(line, "GJ ", 3) == 0 ||
          strncasecmp(line, "PC ", 3) == 0) {
        mj_handle_command(String(g_mj_saving || g_mj_posting ? g_mj_line : line));
      } else if (g_tcp_mode && g_tcp_client.connected()) {
        g_tcp_client.println(g_mj_line);
      }
    }
    return;
  }
  if (b >= 0x20 && g_mj_pos < (int)sizeof(g_mj_line) - 1) {
    g_mj_line[g_mj_pos++] = (char)b;
  } else if (b < 0x20) {
    g_mj_pos = 0;
  }
}
