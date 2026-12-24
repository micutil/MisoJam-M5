#ifndef __IJ_VPAD_UI_H__
#define __IJ_VPAD_UI_H__

extern "C" {
  void ij_push_key(unsigned char ch);
  void ij_set_virtual_btn(int pressed);
  const uint8_t* ij_get_font_rom(void);
}

struct VPadRect {
  int x, y, w, h;
};

// 0: ABC, 1: SYM, 2: KANA1, 3: KANA2, 4: IJ_SYM
static uint8_t g_vpad_kbd_page = 0;

static void calc_vpad_rects(int w, int h, int dst_x, int dst_w, const ij_gj_ui_t& ui, VPadRect rects[6]) {
  int r_margin = w - (dst_x + dst_w);
  int gl = (ui.gap_left >= 0) ? ui.gap_left : 6;
  int gr = (ui.gap_right >= 0) ? ui.gap_right : 6;
  int lw = (dst_x >= 30 + gl) ? dst_x - gl - 2 : 24;
  if (lw > 56) lw = 56;
  int rw = (r_margin >= 30 + gr) ? r_margin - gr - 2 : 24;
  if (rw > 56) rw = 56;
  int lx = (dst_x >= lw + gl) ? (dst_x - gl - lw) : 2;
  if (lx < 1) lx = 1;
  int rx = (r_margin >= rw + gr) ? (dst_x + dst_w + gr) : (w - rw - 2);
  if (rx + rw > w - 1) rx = w - rw - 1;
  int top_margin = 22;
  int avail_h = h - top_margin - 8;
  if (avail_h < 120) avail_h = 120;
  if (ui.pad_mode == 2) {
    int bh3 = (avail_h - 12) / 3;
    if (bh3 > 64) bh3 = 64;
    int start_y3 = top_margin + (avail_h - (bh3 * 3 + 12)) / 2;
    rects[0] = { lx, start_y3, lw, bh3 };
    rects[1] = { lx, start_y3 + bh3 + 6, lw, bh3 };
    rects[2] = { lx, start_y3 + (bh3 + 6) * 2, lw, bh3 };
    rects[4] = { rx, start_y3, rw, bh3 };
    rects[5] = { rx, start_y3 + bh3 + 6, rw, bh3 };
    rects[3] = { rx, start_y3 + (bh3 + 6) * 2, rw, bh3 };
  } else {
    int bh4 = (avail_h - 12) / 4;
    if (bh4 > 54) bh4 = 54;
    int start_y4 = top_margin + (avail_h - (bh4 * 4 + 12)) / 2;
    for (int i = 0; i < 4; i++) {
      rects[i] = { lx, start_y4 + i * (bh4 + 4), lw, bh4 };
    }
    int bh2 = (avail_h - 16) / 2;
    if (bh2 > 70) bh2 = 70;
    int start_y2 = top_margin + (avail_h - (bh2 * 2 + 12)) / 2;
    rects[4] = { rx, start_y2, rw, bh2 };
    rects[5] = { rx, start_y2 + bh2 + 12, rw, bh2 };
  }
}

static int hit_test_vpad(int tx, int ty, int w, int h, int dst_x, int dst_w, const ij_gj_ui_t& ui) {
  VPadRect rects[6];
  calc_vpad_rects(w, h, dst_x, dst_w, ui, rects);
  for (int i = 0; i < 6; i++) {
    if (tx >= rects[i].x && tx < rects[i].x + rects[i].w &&
        ty >= rects[i].y && ty < rects[i].y + rects[i].h) {
      return i;
    }
  }
  return -1;
}

static void get_bottom_panel_area(int w, int h, int dst_y, int dst_h, const ij_gj_ui_t& ui, int* out_y, int* out_h) {
  (void)w;
  int gap_b = (ui.gap_bottom >= 0) ? ui.gap_bottom : 6;
  int py = dst_y + dst_h + gap_b;
  if (ui.margin_bottom > 0) {
    int m_y = h - ui.margin_bottom;
    if (m_y > py) py = m_y;
  }
  if (py < 4) py = 4;
  if (py > h - 4) py = h - 4;
  *out_y = py;
  *out_h = h - py - 2;
}

static void calc_gb_rects(int w, int h, int dst_x, int dst_y, int dst_w, int dst_h, const ij_gj_ui_t& ui, VPadRect rects[8]) {
  if (w > h) {
    int gl = (ui.gap_left >= 0) ? ui.gap_left : 6;
    int gr = (ui.gap_right >= 0) ? ui.gap_right : 6;
    int lm = dst_x - gl;
    int rx0 = dst_x + dst_w + gr;
    int rm = w - rx0;
    if (lm < 24) lm = 24;
    if (rm < 24) rm = 24;

    int dpad_sz = lm - 6;
    if (dpad_sz > h - 46) dpad_sz = h - 46;
    if (dpad_sz > 108) dpad_sz = 108;
    if (dpad_sz < 24) dpad_sz = 24;
    int arm = dpad_sz / 3;
    int dpad_x = (lm - dpad_sz) / 2;
    if (dpad_x < 2) dpad_x = 2;
    int dpad_y = (h - 24 - dpad_sz) / 2;
    if (dpad_y < 4) dpad_y = 4;

    rects[0] = { dpad_x + arm, dpad_y, arm, arm };
    rects[1] = { dpad_x + arm, dpad_y + arm * 2, arm, arm };
    rects[2] = { dpad_x, dpad_y + arm, arm, arm };
    rects[3] = { dpad_x + arm * 2, dpad_y + arm, arm, arm };

    int btn_r = (rm - 12) / 2;
    if (btn_r > 46) btn_r = 46;
    if (btn_r > (h - 48) / 2) btn_r = (h - 48) / 2;
    if (btn_r < 16) btn_r = 16;
    int r_cx = rx0 + rm / 2;
    int r_cy = (h - 24) / 2;
    int gap = btn_r / 4 + 2;
    rects[4] = { r_cx + gap, r_cy - btn_r + 2, btn_r, btn_r };
    rects[5] = { r_cx - btn_r - gap, r_cy + 2, btn_r, btn_r };

    int sw_l = (lm - 8 > 54) ? 54 : (lm - 8);
    int sw_r = (rm - 8 > 54) ? 54 : (rm - 8);
    if (sw_l < 24) sw_l = 24;
    if (sw_r < 24) sw_r = 24;
    rects[6] = { (lm - sw_l) / 2, h - 22, sw_l, 18 };
    rects[7] = { rx0 + (rm - sw_r) / 2, h - 22, sw_r, 18 };
    return;
  }

  int py, ph;
  get_bottom_panel_area(w, h, dst_y, dst_h, ui, &py, &ph);
  int sw = 54, sh = (ph >= 90) ? 18 : 14;
  int sy = py + ph - sh - 4;
  int area_h = ph - sh - 10;
  if (area_h < 24) area_h = 24;
  int dpad_sz = (w * 38) / 100;
  if (dpad_sz > area_h) dpad_sz = area_h;
  if (dpad_sz < 24) dpad_sz = 24;
  int arm = dpad_sz / 3;
  int dpad_x = (w / 2 - dpad_sz) / 2;
  if (dpad_x < 10) dpad_x = 10;
  int dpad_y = py + (area_h - dpad_sz) / 2;
  if (dpad_y < py) dpad_y = py;

  rects[0] = { dpad_x + arm, dpad_y, arm, arm };
  rects[1] = { dpad_x + arm, dpad_y + arm * 2, arm, arm };
  rects[2] = { dpad_x, dpad_y + arm, arm, arm };
  rects[3] = { dpad_x + arm * 2, dpad_y + arm, arm, arm };

  int btn_r = arm + 8;
  if (btn_r > 48) btn_r = 48;
  if (btn_r > area_h / 2) btn_r = area_h / 2;
  if (btn_r < 16) btn_r = 16;
  int r_center = (w * 3) / 4;
  int gap = btn_r / 3 + 4;
  int by_mid = py + area_h / 2;
  rects[4] = { r_center + gap, by_mid - btn_r + 2, btn_r, btn_r };
  rects[5] = { r_center - btn_r - gap + 8, by_mid + 2, btn_r, btn_r };
  if (rects[4].y < py) rects[4].y = py;
  if (rects[5].y + rects[5].h > sy - 2) rects[5].y = sy - 2 - rects[5].h;

  rects[6] = { w / 2 - sw - 8, sy, sw, sh };
  rects[7] = { w / 2 + 8, sy, sw, sh };
}

// 4-button PS/Diamond controller:
// 0..3: D-pad, 4: Circle(Right), 5: Cross(Bottom), 6: Square(Left), 7: Triangle(Top), 8: ESC, 9: ENT
static void calc_ps_rects(int w, int h, int dst_x, int dst_y, int dst_w, int dst_h, const ij_gj_ui_t& ui, VPadRect rects[10]) {
  if (w > h) {
    int gl = (ui.gap_left >= 0) ? ui.gap_left : 6;
    int gr = (ui.gap_right >= 0) ? ui.gap_right : 6;
    int lm = dst_x - gl;
    int rx0 = dst_x + dst_w + gr;
    int rm = w - rx0;
    if (lm < 24) lm = 24;
    if (rm < 24) rm = 24;

    int dpad_sz = lm - 6;
    if (dpad_sz > h - 46) dpad_sz = h - 46;
    if (dpad_sz > 108) dpad_sz = 108;
    if (dpad_sz < 24) dpad_sz = 24;
    int arm = dpad_sz / 3;
    int dpad_x = (lm - dpad_sz) / 2;
    if (dpad_x < 2) dpad_x = 2;
    int dpad_y = (h - 24 - dpad_sz) / 2;
    if (dpad_y < 4) dpad_y = 4;

    rects[0] = { dpad_x + arm, dpad_y, arm, arm };
    rects[1] = { dpad_x + arm, dpad_y + arm * 2, arm, arm };
    rects[2] = { dpad_x, dpad_y + arm, arm, arm };
    rects[3] = { dpad_x + arm * 2, dpad_y + arm, arm, arm };

    int bsz = (rm - 10) / 3;
    if (bsz > 34) bsz = 34;
    if (bsz > (h - 46) / 3) bsz = (h - 46) / 3;
    if (bsz < 14) bsz = 14;
    int r_cx = rx0 + rm / 2;
    int r_cy = (h - 24) / 2;
    int step = bsz + 2;

    rects[7] = { r_cx - bsz / 2, r_cy - step - bsz / 2, bsz, bsz }; // Top: Triangle / Y
    rects[5] = { r_cx - bsz / 2, r_cy + step - bsz / 2, bsz, bsz }; // Bottom: Cross / B
    rects[6] = { r_cx - step - bsz / 2, r_cy - bsz / 2, bsz, bsz }; // Left: Square / X
    rects[4] = { r_cx + step - bsz / 2, r_cy - bsz / 2, bsz, bsz }; // Right: Circle / A

    int sw_l = (lm - 8 > 54) ? 54 : (lm - 8);
    int sw_r = (rm - 8 > 54) ? 54 : (rm - 8);
    if (sw_l < 24) sw_l = 24;
    if (sw_r < 24) sw_r = 24;
    rects[8] = { (lm - sw_l) / 2, h - 22, sw_l, 18 };
    rects[9] = { rx0 + (rm - sw_r) / 2, h - 22, sw_r, 18 };
    return;
  }

  int py, ph;
  get_bottom_panel_area(w, h, dst_y, dst_h, ui, &py, &ph);
  int sw = 54, sh = (ph >= 90) ? 18 : 14;
  int sy = py + ph - sh - 4;
  int area_h = ph - sh - 10;
  if (area_h < 24) area_h = 24;
  int dpad_sz = (w * 36) / 100;
  if (dpad_sz > area_h) dpad_sz = area_h;
  if (dpad_sz < 24) dpad_sz = 24;
  int arm = dpad_sz / 3;
  int dpad_x = (w / 2 - dpad_sz) / 2;
  if (dpad_x < 8) dpad_x = 8;
  int dpad_y = py + (area_h - dpad_sz) / 2;
  if (dpad_y < py) dpad_y = py;

  rects[0] = { dpad_x + arm, dpad_y, arm, arm };
  rects[1] = { dpad_x + arm, dpad_y + arm * 2, arm, arm };
  rects[2] = { dpad_x, dpad_y + arm, arm, arm };
  rects[3] = { dpad_x + arm * 2, dpad_y + arm, arm, arm };

  int bsz = arm + 4;
  if (bsz > 38) bsz = 38;
  if (bsz > area_h / 3) bsz = area_h / 3;
  if (bsz < 14) bsz = 14;
  int r_cx = (w * 3) / 4;
  int r_cy = py + area_h / 2;
  int step = bsz + 2;
  if (r_cy - step - bsz / 2 < py + 2) step = (area_h - bsz) / 2;
  if (step < bsz - 2) step = bsz - 2;

  rects[7] = { r_cx - bsz / 2, r_cy - step - bsz / 2, bsz, bsz }; // Top: Triangle / Y
  rects[5] = { r_cx - bsz / 2, r_cy + step - bsz / 2, bsz, bsz }; // Bottom: Cross / B
  rects[6] = { r_cx - step - bsz / 2, r_cy - bsz / 2, bsz, bsz }; // Left: Square / X
  rects[4] = { r_cx + step - bsz / 2, r_cy - bsz / 2, bsz, bsz }; // Right: Circle / A

  rects[8] = { w / 2 - sw - 8, sy, sw, sh };
  rects[9] = { w / 2 + 8, sy, sw, sh };
}

struct VKeyItem {
  const char* label;
  uint8_t code;
  uint8_t cols;
};

#define VK_SHIFT 0xFE
#define VK_KANA  0xFD

static const VKeyItem kKbdPages[5][5][10] = {
  // Page 0: ABC
  {
    { {"1",'1',1},{"2",'2',1},{"3",'3',1},{"4",'4',1},{"5",'5',1},{"6",'6',1},{"7",'7',1},{"8",'8',1},{"9",'9',1},{"0",'0',1} },
    { {"Q",'Q',1},{"W",'W',1},{"E",'E',1},{"R",'R',1},{"T",'T',1},{"Y",'Y',1},{"U",'U',1},{"I",'I',1},{"O",'O',1},{"P",'P',1} },
    { {"A",'A',1},{"S",'S',1},{"D",'D',1},{"F",'F',1},{"G",'G',1},{"H",'H',1},{"J",'J',1},{"K",'K',1},{"L",'L',1},{"\"",'\"',1} },
    { {"SH",VK_SHIFT,1},{"Z",'Z',1},{"X",'X',1},{"C",'C',1},{"V",'V',1},{"B",'B',1},{"N",'N',1},{"M",'M',1},{"BS",8,2},{nullptr,0,0} },
    { {"KN",VK_KANA,1},{"ESC",27,1},{"(",'(',1},{")",')',1},{":",':',1},{"?",'?',1},{"SPC",' ',2},{"ENT",'\n',2},{nullptr,0,0} }
  },
  // Page 1: SYM
  {
    { {"!",'!',1},{"@",'@',1},{"#",'#',1},{"$",'$',1},{"%",'%',1},{"&",'&',1},{"'",'\'',1},{"=",'=',1},{"-",'-',1},{"+",'+',1} },
    { {"*",'*',1},{"/",'/',1},{"<",'<',1},{">",'>',1},{"[",'[',1},{"]",']',1},{";",';',1},{",",',',1},{".",'.',1},{"_",'_',1} },
    { {"^",'^',1},{"~",'~',1},{"\\",'\\',1},{"|",'|',1},{"{",'{',1},{"}",'}',1},{"`",'`',1},{"?",'?',1},{"!",'!',1},{"\"",'\"',1} },
    { {"sh",VK_SHIFT,1},{"Z",'Z',1},{"X",'X',1},{"C",'C',1},{"V",'V',1},{"B",'B',1},{"N",'N',1},{"M",'M',1},{"BS",8,2},{nullptr,0,0} },
    { {"KN",VK_KANA,1},{"ESC",27,1},{"(",'(',1},{")",')',1},{":",':',1},{"?",'?',1},{"SPC",' ',2},{"ENT",'\n',2},{nullptr,0,0} }
  },
  // Page 2: KANA1 (ア-モ, ヤユヨ ラリルレロ)
  {
    { {nullptr,0xB1,1},{nullptr,0xB2,1},{nullptr,0xB3,1},{nullptr,0xB4,1},{nullptr,0xB5,1},{nullptr,0xB6,1},{nullptr,0xB7,1},{nullptr,0xB8,1},{nullptr,0xB9,1},{nullptr,0xBA,1} },
    { {nullptr,0xBB,1},{nullptr,0xBC,1},{nullptr,0xBD,1},{nullptr,0xBE,1},{nullptr,0xBF,1},{nullptr,0xC0,1},{nullptr,0xC1,1},{nullptr,0xC2,1},{nullptr,0xC3,1},{nullptr,0xC4,1} },
    { {nullptr,0xC5,1},{nullptr,0xC6,1},{nullptr,0xC7,1},{nullptr,0xC8,1},{nullptr,0xC9,1},{nullptr,0xCF,1},{nullptr,0xD0,1},{nullptr,0xD1,1},{nullptr,0xD2,1},{nullptr,0xD3,1} },
    { {nullptr,0xD4,1},{nullptr,0xD5,1},{nullptr,0xD6,1},{nullptr,0xD7,1},{nullptr,0xD8,1},{nullptr,0xD9,1},{nullptr,0xDA,1},{nullptr,0xDB,1},{"BS",8,2},{nullptr,0,0} },
    { {"KN2",VK_KANA,2},{"ESC",27,1},{nullptr,0xDE,1},{nullptr,0xDF,1},{nullptr,0xB0,1},{"SPC",' ',1},{"ENT",'\n',2},{nullptr,0xAF,1},{nullptr,0,0} }
  },
  // Page 3: KANA2 (ハ-ホ, ワヲン, 小文字, 句読点, 絵文字)
  {
    { {nullptr,0xCA,1},{nullptr,0xCB,1},{nullptr,0xCC,1},{nullptr,0xCD,1},{nullptr,0xCE,1},{nullptr,0xDC,1},{nullptr,0xA6,1},{nullptr,0xDD,1},{nullptr,0xA7,1},{nullptr,0xA8,1} },
    { {nullptr,0xA9,1},{nullptr,0xAA,1},{nullptr,0xAB,1},{nullptr,0xAC,1},{nullptr,0xAD,1},{nullptr,0xAE,1},{nullptr,0xAF,1},{nullptr,0xB0,1},{nullptr,0xDE,1},{nullptr,0xDF,1} },
    { {nullptr,0xA1,1},{nullptr,0xA2,1},{nullptr,0xA3,1},{nullptr,0xA4,1},{nullptr,0xA5,1},{nullptr,0xE0,1},{nullptr,0xE1,1},{nullptr,0xE2,1},{nullptr,0xE3,1},{nullptr,0xE4,1} },
    { {nullptr,0xE5,1},{nullptr,0xE6,1},{nullptr,0xE7,1},{nullptr,0xE8,1},{nullptr,0xE9,1},{nullptr,0xEA,1},{nullptr,0xEB,1},{nullptr,0xEC,1},{"BS",8,2},{nullptr,0,0} },
    { {"IJS",VK_KANA,2},{"ESC",27,1},{nullptr,0xED,1},{nullptr,0xEE,1},{nullptr,0xEF,1},{"SPC",' ',1},{"ENT",'\n',2},{nullptr,0xF0,1},{nullptr,0,0} }
  },
  // Page 4: IJ_SYM (0x80..0x9F + 0xF1..0xFF)
  {
    { {nullptr,0x80,1},{nullptr,0x81,1},{nullptr,0x82,1},{nullptr,0x83,1},{nullptr,0x84,1},{nullptr,0x85,1},{nullptr,0x86,1},{nullptr,0x87,1},{nullptr,0x88,1},{nullptr,0x89,1} },
    { {nullptr,0x8A,1},{nullptr,0x8B,1},{nullptr,0x8C,1},{nullptr,0x8D,1},{nullptr,0x8E,1},{nullptr,0x8F,1},{nullptr,0x90,1},{nullptr,0x91,1},{nullptr,0x92,1},{nullptr,0x93,1} },
    { {nullptr,0x94,1},{nullptr,0x95,1},{nullptr,0x96,1},{nullptr,0x97,1},{nullptr,0x98,1},{nullptr,0x99,1},{nullptr,0x9A,1},{nullptr,0x9B,1},{nullptr,0x9C,1},{nullptr,0x9D,1} },
    { {nullptr,0x9E,1},{nullptr,0x9F,1},{nullptr,0xF1,1},{nullptr,0xF2,1},{nullptr,0xF3,1},{nullptr,0xF4,1},{nullptr,0xF5,1},{nullptr,0xF6,1},{"BS",8,2},{nullptr,0,0} },
    { {"ABC",VK_KANA,2},{"ESC",27,1},{nullptr,0xF7,1},{nullptr,0xF8,1},{nullptr,0xF9,1},{"SPC",' ',1},{"ENT",'\n',2},{nullptr,0xFA,1},{nullptr,0,0} }
  }
};

static const VKeyItem kCalcRows[4][5] = {
  { {"7",'7',1},{"8",'8',1},{"9",'9',1},{"/",'/',1},{"BS",8,1} },
  { {"4",'4',1},{"5",'5',1},{"6",'6',1},{"*",'*',1},{"ESC",27,1} },
  { {"1",'1',1},{"2",'2',1},{"3",'3',1},{"-",'-',1},{"SPC",' ',1} },
  { {"0",'0',1},{".",'.',1},{"?",'?',1},{"+",'+',1},{"ENT",'\n',1} }
};

static void draw_ij_glyph_centered(int cx, int cy, int max_h, uint8_t ch, uint16_t col) {
  const uint8_t* font_rom = ij_get_font_rom();
  if (!font_rom) return;
  const uint8_t* g = &font_rom[(int)ch * 8];
  int scale = (max_h >= 20) ? 2 : 1;
  int x0 = cx - 4 * scale;
  int y0 = cy - 4 * scale;
  for (int row = 0; row < 8; row++) {
    uint8_t bits = g[row];
    if (!bits) continue;
    for (int c = 0; c < 8; c++) {
      if (bits & (0x80 >> c)) {
        if (scale == 1) IJ_DISPLAY.drawPixel(x0 + c, y0 + row, col);
        else IJ_DISPLAY.fillRect(x0 + c * 2, y0 + row * 2, 2, 2, col);
      }
    }
  }
}

static void draw_dpad_cross(const VPadRect rects[4], const ij_gj_ui_t& ui) {
  uint16_t dpad_col = IJ_DISPLAY.color565(42, 46, 56);
  uint16_t dpad_edge = IJ_DISPLAY.color565(120, 128, 145);
  for (int i = 0; i < 4; i++) {
    IJ_DISPLAY.fillRoundRect(rects[i].x, rects[i].y, rects[i].w, rects[i].h, 3, dpad_col);
    IJ_DISPLAY.drawRoundRect(rects[i].x, rects[i].y, rects[i].w, rects[i].h, 3, dpad_edge);
    IJ_DISPLAY.setFont(&fonts::Font0);
    IJ_DISPLAY.setTextSize(1);
    IJ_DISPLAY.setTextColor(TFT_LIGHTGREY, dpad_col);
    IJ_DISPLAY.drawCenterString(ui.pad_labels[i], rects[i].x + rects[i].w / 2, rects[i].y + rects[i].h / 2 - 4);
  }
  int cx = rects[2].x + rects[2].w;
  int cy = rects[0].y + rects[0].h;
  IJ_DISPLAY.fillRect(cx, cy, rects[0].w, rects[2].h, dpad_col);
  IJ_DISPLAY.drawCircle(cx + rects[0].w / 2, cy + rects[2].h / 2, rects[0].w / 3, dpad_edge);
}

static void ij_vpad_draw(int w, int h, int dst_x, int dst_y, int dst_w, int dst_h, const ij_gj_ui_t& ui) {
  if (ui.pad_mode == 0) return;
  if (ui.pad_mode <= 2) {
    VPadRect rects[6];
    calc_vpad_rects(w, h, dst_x, dst_w, ui, rects);
    IJ_DISPLAY.setFont(&fonts::Font0);
    IJ_DISPLAY.setTextSize(1);
    for (int i = 0; i < 6; i++) {
      uint16_t fill = (i >= 4) ? IJ_DISPLAY.color565(160, 40, 70) : IJ_DISPLAY.color565(55, 62, 78);
      uint16_t edge = IJ_DISPLAY.color565(180, 190, 210);
      IJ_DISPLAY.fillRoundRect(rects[i].x, rects[i].y, rects[i].w, rects[i].h, 4, fill);
      IJ_DISPLAY.drawRoundRect(rects[i].x, rects[i].y, rects[i].w, rects[i].h, 4, edge);
      IJ_DISPLAY.setTextColor(TFT_WHITE, fill);
      IJ_DISPLAY.drawCenterString(ui.pad_labels[i], rects[i].x + rects[i].w / 2, rects[i].y + rects[i].h / 2 - 4);
    }
    return;
  }

  if (ui.pad_mode == 3) {
    VPadRect rects[8];
    calc_gb_rects(w, h, dst_x, dst_y, dst_w, dst_h, ui, rects);
    draw_dpad_cross(rects, ui);

    uint16_t ab_col = IJ_DISPLAY.color565(168, 32, 82);
    uint16_t ab_edge = IJ_DISPLAY.color565(225, 160, 185);
    for (int i = 4; i <= 5; i++) {
      int rx = rects[i].x + rects[i].w / 2;
      int ry = rects[i].y + rects[i].h / 2;
      int rr = rects[i].w / 2;
      IJ_DISPLAY.fillCircle(rx, ry, rr, ab_col);
      IJ_DISPLAY.drawCircle(rx, ry, rr, ab_edge);
      IJ_DISPLAY.setFont(&fonts::Font0);
      IJ_DISPLAY.setTextSize(1);
      IJ_DISPLAY.setTextColor(TFT_WHITE, ab_col);
      IJ_DISPLAY.drawCenterString(ui.pad_labels[i], rx, ry - 4);
    }

    uint16_t sys_col = IJ_DISPLAY.color565(75, 80, 92);
    const char* slabels[2] = {"ESC", "ENT"};
    for (int i = 6; i < 8; i++) {
      IJ_DISPLAY.fillRoundRect(rects[i].x, rects[i].y, rects[i].w, rects[i].h, 7, sys_col);
      IJ_DISPLAY.drawRoundRect(rects[i].x, rects[i].y, rects[i].w, rects[i].h, 7, TFT_SILVER);
      IJ_DISPLAY.setFont(&fonts::Font0);
      IJ_DISPLAY.setTextSize(1);
      IJ_DISPLAY.setTextColor(TFT_WHITE, sys_col);
      IJ_DISPLAY.drawCenterString(slabels[i - 6], rects[i].x + rects[i].w / 2, rects[i].y + rects[i].h / 2 - 4);
    }
    return;
  }

  if (ui.pad_mode == 6) {
    VPadRect rects[10];
    calc_ps_rects(w, h, dst_x, dst_y, dst_w, dst_h, ui, rects);
    draw_dpad_cross(rects, ui);

    uint16_t bg_btn = IJ_DISPLAY.color565(42, 46, 56);
    uint16_t edge = IJ_DISPLAY.color565(135, 145, 165);
    const uint16_t sym_cols[4] = {
      IJ_DISPLAY.color565(235, 85, 90),   // 4: Circle (Red)
      IJ_DISPLAY.color565(85, 155, 240),  // 5: Cross (Blue)
      IJ_DISPLAY.color565(215, 110, 185), // 6: Square (Pink)
      IJ_DISPLAY.color565(70, 205, 130)   // 7: Triangle (Green)
    };
    const char* def_labels[4] = {"A", "B", "X", "Y"};
    for (int i = 4; i <= 7; i++) {
      int rx = rects[i].x + rects[i].w / 2;
      int ry = rects[i].y + rects[i].h / 2;
      int rr = rects[i].w / 2;
      int s = rr - 6;
      if (s < 4) s = 4;
      uint16_t scol = sym_cols[i - 4];
      IJ_DISPLAY.fillCircle(rx, ry, rr, bg_btn);
      IJ_DISPLAY.drawCircle(rx, ry, rr, edge);
      if (strcmp(ui.pad_labels[i], def_labels[i - 4]) == 0) {
        if (i == 4) {
          IJ_DISPLAY.drawCircle(rx, ry, s, scol);
          IJ_DISPLAY.drawCircle(rx, ry, s - 1, scol);
        } else if (i == 5) {
          IJ_DISPLAY.drawLine(rx - s, ry - s, rx + s, ry + s, scol);
          IJ_DISPLAY.drawLine(rx - s, ry + s, rx + s, ry - s, scol);
        } else if (i == 6) {
          IJ_DISPLAY.drawRect(rx - s, ry - s, s * 2 + 1, s * 2 + 1, scol);
        } else {
          IJ_DISPLAY.drawTriangle(rx, ry - s, rx - s, ry + s, rx + s, ry + s, scol);
        }
      } else {
        IJ_DISPLAY.setFont(&fonts::Font0);
        IJ_DISPLAY.setTextSize(1);
        IJ_DISPLAY.setTextColor(scol, bg_btn);
        IJ_DISPLAY.drawCenterString(ui.pad_labels[i], rx, ry - 4);
      }
    }

    uint16_t sys_col = IJ_DISPLAY.color565(75, 80, 92);
    const char* slabels[2] = {"ESC", "ENT"};
    for (int i = 8; i < 10; i++) {
      IJ_DISPLAY.fillRoundRect(rects[i].x, rects[i].y, rects[i].w, rects[i].h, 7, sys_col);
      IJ_DISPLAY.drawRoundRect(rects[i].x, rects[i].y, rects[i].w, rects[i].h, 7, TFT_SILVER);
      IJ_DISPLAY.setFont(&fonts::Font0);
      IJ_DISPLAY.setTextSize(1);
      IJ_DISPLAY.setTextColor(TFT_WHITE, sys_col);
      IJ_DISPLAY.drawCenterString(slabels[i - 8], rects[i].x + rects[i].w / 2, rects[i].y + rects[i].h / 2 - 4);
    }
    return;
  }

  int py, ph;
  get_bottom_panel_area(w, h, dst_y, dst_h, ui, &py, &ph);
  IJ_DISPLAY.setFont(&fonts::Font0);
  IJ_DISPLAY.setTextSize(1);

  if (ui.pad_mode == 4) {
    int rows = 5;
    int gap = 3;
    int kh = (ph - gap * (rows + 1)) / rows;
    if (kh < 18) kh = 18;
    int unit_w = (w - 8 - gap * 9) / 10;
    if (unit_w < 16) unit_w = 16;
    int total_row_w = unit_w * 10 + gap * 9;
    int x0 = (w - total_row_w) / 2;
    uint8_t page = (g_vpad_kbd_page < 5) ? g_vpad_kbd_page : 0;

    for (int r = 0; r < rows; r++) {
      int kx = x0;
      int ky = py + gap + r * (kh + gap);
      for (int c = 0; c < 10 && (kKbdPages[page][r][c].label != nullptr || kKbdPages[page][r][c].code != 0); c++) {
        int cols = kKbdPages[page][r][c].cols;
        int kw = unit_w * cols + gap * (cols - 1);
        uint8_t code = kKbdPages[page][r][c].code;
        uint16_t fill = IJ_DISPLAY.color565(50, 56, 70);
        if (code == VK_SHIFT && page == 1) fill = IJ_DISPLAY.color565(50, 120, 190);
        else if (code == VK_KANA) fill = IJ_DISPLAY.color565(85, 80, 155);
        else if (code == '\n') fill = IJ_DISPLAY.color565(45, 115, 70);
        else if (code == 27 || code == 8) fill = IJ_DISPLAY.color565(135, 55, 60);
        IJ_DISPLAY.fillRoundRect(kx, ky, kw, kh, 4, fill);
        IJ_DISPLAY.drawRoundRect(kx, ky, kw, kh, 4, IJ_DISPLAY.color565(150, 160, 180));
        if (kKbdPages[page][r][c].label != nullptr) {
          IJ_DISPLAY.setTextColor(TFT_WHITE, fill);
          IJ_DISPLAY.drawCenterString(kKbdPages[page][r][c].label, kx + kw / 2, ky + kh / 2 - 4);
        } else {
          draw_ij_glyph_centered(kx + kw / 2, ky + kh / 2, kh, code, TFT_WHITE);
        }
        kx += kw + gap;
      }
    }
    return;
  }

  if (ui.pad_mode == 5) {
    int rows = 4, cols = 5, gap = 4;
    int kw = (w - 12 - gap * (cols - 1)) / cols;
    int kh = (ph - gap * (rows + 1)) / rows;
    int x0 = (w - (kw * cols + gap * (cols - 1))) / 2;
    for (int r = 0; r < rows; r++) {
      for (int c = 0; c < cols; c++) {
        int kx = x0 + c * (kw + gap);
        int ky = py + gap + r * (kh + gap);
        uint8_t code = kCalcRows[r][c].code;
        uint16_t fill = (c < 3 && (r < 3 || c == 0)) ? IJ_DISPLAY.color565(62, 68, 84) : IJ_DISPLAY.color565(45, 82, 115);
        if (code == '\n') fill = IJ_DISPLAY.color565(45, 115, 70);
        else if (code == 27 || code == 8) fill = IJ_DISPLAY.color565(135, 55, 60);
        IJ_DISPLAY.fillRoundRect(kx, ky, kw, kh, 5, fill);
        IJ_DISPLAY.drawRoundRect(kx, ky, kw, kh, 5, IJ_DISPLAY.color565(165, 175, 195));
        IJ_DISPLAY.setTextColor(TFT_WHITE, fill);
        IJ_DISPLAY.drawCenterString(kCalcRows[r][c].label, kx + kw / 2, ky + kh / 2 - 4);
      }
    }
  }
}

static bool ij_vpad_touch(bool tdown, int tx, int ty, int w, int h, int dst_x, int dst_y, int dst_w, int dst_h,
                          const ij_gj_ui_t& ui, bool* need_redraw) {
  static int s_prev_id = -1;
  static uint32_t s_next_ms = 0;
  *need_redraw = false;

  if (!tdown || ui.pad_mode == 0) {
    s_prev_id = -1;
    ij_set_virtual_btn(0);
    return false;
  }

  int hit_id = -1;
  uint8_t key_code = 0;
  bool is_btn = false;

  if (ui.pad_mode <= 2) {
    int idx = hit_test_vpad(tx, ty, w, h, dst_x, dst_w, ui);
    if (idx >= 0) {
      hit_id = idx;
      key_code = ui.pad_keys[idx];
      is_btn = (idx == 5);
    }
  } else if (ui.pad_mode == 3) {
    VPadRect rects[8];
    calc_gb_rects(w, h, dst_x, dst_y, dst_w, dst_h, ui, rects);
    for (int i = 0; i < 8; i++) {
      if (tx >= rects[i].x && tx < rects[i].x + rects[i].w &&
          ty >= rects[i].y && ty < rects[i].y + rects[i].h) {
        hit_id = i;
        if (i < 6) {
          key_code = ui.pad_keys[i];
          is_btn = (i == 5);
        } else if (i == 6) {
          key_code = 27;
        } else {
          key_code = '\n';
        }
        break;
      }
    }
  } else if (ui.pad_mode == 6) {
    VPadRect rects[10];
    calc_ps_rects(w, h, dst_x, dst_y, dst_w, dst_h, ui, rects);
    for (int i = 0; i < 10; i++) {
      if (tx >= rects[i].x && tx < rects[i].x + rects[i].w &&
          ty >= rects[i].y && ty < rects[i].y + rects[i].h) {
        hit_id = i;
        if (i < 8) {
          key_code = ui.pad_keys[i];
          is_btn = (i == 5);
        } else if (i == 8) {
          key_code = 27;
        } else {
          key_code = '\n';
        }
        break;
      }
    }
  } else if (ui.pad_mode == 4) {
    int py, ph;
    get_bottom_panel_area(w, h, dst_y, dst_h, ui, &py, &ph);
    int rows = 5, gap = 3;
    int kh = (ph - gap * (rows + 1)) / rows;
    if (kh < 18) kh = 18;
    int unit_w = (w - 8 - gap * 9) / 10;
    if (unit_w < 16) unit_w = 16;
    int total_row_w = unit_w * 10 + gap * 9;
    int x0 = (w - total_row_w) / 2;
    uint8_t page = (g_vpad_kbd_page < 5) ? g_vpad_kbd_page : 0;
    for (int r = 0; r < rows && hit_id < 0; r++) {
      int kx = x0;
      int ky = py + gap + r * (kh + gap);
      for (int c = 0; c < 10 && (kKbdPages[page][r][c].label != nullptr || kKbdPages[page][r][c].code != 0); c++) {
        int cols = kKbdPages[page][r][c].cols;
        int kw = unit_w * cols + gap * (cols - 1);
        if (tx >= kx && tx < kx + kw && ty >= ky && ty < ky + kh) {
          hit_id = r * 16 + c;
          key_code = kKbdPages[page][r][c].code;
          break;
        }
        kx += kw + gap;
      }
    }
  } else if (ui.pad_mode == 5) {
    int py, ph;
    get_bottom_panel_area(w, h, dst_y, dst_h, ui, &py, &ph);
    int rows = 4, cols = 5, gap = 4;
    int kw = (w - 12 - gap * (cols - 1)) / cols;
    int kh = (ph - gap * (rows + 1)) / rows;
    int x0 = (w - (kw * cols + gap * (cols - 1))) / 2;
    for (int r = 0; r < rows && hit_id < 0; r++) {
      for (int c = 0; c < cols; c++) {
        int kx = x0 + c * (kw + gap);
        int ky = py + gap + r * (kh + gap);
        if (tx >= kx && tx < kx + kw && ty >= ky && ty < ky + kh) {
          hit_id = r * 16 + c;
          key_code = kCalcRows[r][c].code;
          break;
        }
      }
    }
  }

  ij_set_virtual_btn(is_btn ? 1 : 0);
  if (hit_id >= 0) {
    uint32_t now_ms = millis();
    if (key_code == VK_SHIFT) {
      if (hit_id != s_prev_id) {
        g_vpad_kbd_page = (g_vpad_kbd_page == 0) ? 1 : 0;
        *need_redraw = true;
      }
    } else if (key_code == VK_KANA) {
      if (hit_id != s_prev_id) {
        if (g_vpad_kbd_page < 2) g_vpad_kbd_page = 2;
        else if (g_vpad_kbd_page == 2) g_vpad_kbd_page = 3;
        else if (g_vpad_kbd_page == 3) g_vpad_kbd_page = 4;
        else g_vpad_kbd_page = 0;
        *need_redraw = true;
      }
    } else if (key_code > 0 && (hit_id != s_prev_id || now_ms >= s_next_ms)) {
      ij_push_key(key_code);
      s_next_ms = now_ms + ((hit_id != s_prev_id) ? 350 : 90);
    }
    s_prev_id = hit_id;
    return true;
  }
  s_prev_id = -1;
  return false;
}

#endif // __IJ_VPAD_UI_H__
