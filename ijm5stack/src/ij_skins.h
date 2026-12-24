#ifndef __IJ_SKINS_H__
#define __IJ_SKINS_H__

static uint32_t ij_skin_default_bg(uint8_t skin_id, int inv) {
  switch (skin_id) {
    case 1: return 0x262B38; // IJ-Pocket navy
    case 2: return 0x1E2024; // Retro monitor
    case 3: return 0xD8C288; // Classic Red/Gold
    case 4: return 0xCEB680; // Wide Vintage Gold
    case 5: return 0x2C2E35; // Charcoal Wide
    case 6: return 0xD4D2C8; // Classic Off-White
    case 7: return 0x6D5C8A; // Clear Purple
    case 8: return 0x4D3C9B; // Violet Wide
    case 9: return 0x23252B; // Two-tone Matte Dark
    default: return inv ? 0xFFFFFF : 0x000000;
  }
}

static void ij_skin_draw(int w, int h, int dst_x, int dst_y, int dst_w, int dst_h,
                         uint8_t skin_id, uint16_t b565) {
  int bx = (dst_x >= 4) ? dst_x - 4 : 0;
  int by = (dst_y >= 4) ? dst_y - 4 : 0;
  int bw = dst_w + (dst_x - bx) * 2;
  int bh = dst_h + (dst_y - by) * 2;

  if (skin_id == 1) {
    IJ_DISPLAY.drawRoundRect(bx, by, bw, bh, 4, TFT_DARKGREY);
    if (dst_y >= 16) {
      IJ_DISPLAY.setTextColor(TFT_LIGHTGREY, b565);
      IJ_DISPLAY.setFont(&fonts::Font0);
      IJ_DISPLAY.setTextSize(1);
      IJ_DISPLAY.drawCenterString("IJ-POCKET", w / 2, h - 12);
    }
    return;
  }

  if (skin_id == 2) {
    IJ_DISPLAY.drawRect(bx, by, bw, bh, TFT_SILVER);
    return;
  }

  if (skin_id == 3) {
    // Classic Red & Gold handheld
    uint16_t red_frame = IJ_DISPLAY.color565(168, 20, 30);
    uint16_t dark_red = IJ_DISPLAY.color565(110, 14, 22);
    uint16_t gold_hi = IJ_DISPLAY.color565(232, 214, 162);
    for (int i = 0; i < 6; i++) {
      IJ_DISPLAY.drawRect(i, i, w - i * 2, h - i * 2, red_frame);
    }
    IJ_DISPLAY.drawRoundRect(bx - 4, by - 4, bw + 8, bh + 8, 6, gold_hi);
    IJ_DISPLAY.drawRoundRect(bx - 2, by - 2, bw + 4, bh + 4, 4, dark_red);
    IJ_DISPLAY.drawRoundRect(bx, by, bw, bh, 3, dark_red);
    if (dst_y >= 18) {
      IJ_DISPLAY.setTextColor(dark_red, b565);
      IJ_DISPLAY.setFont(&fonts::Font0);
      IJ_DISPLAY.setTextSize(1);
      IJ_DISPLAY.drawCenterString("IJ-WATCH", w / 2, (dst_y - 8) / 2);
    }
    return;
  }

  if (skin_id == 4) {
    // Vintage Wide Gold + Wine Red trim
    uint16_t wine = IJ_DISPLAY.color565(74, 24, 40);
    uint16_t silver = IJ_DISPLAY.color565(170, 175, 185);
    for (int i = 0; i < 5; i++) {
      IJ_DISPLAY.drawRect(i, i, w - i * 2, h - i * 2, wine);
    }
    IJ_DISPLAY.drawRect(bx - 2, by - 2, bw + 4, bh + 4, silver);
    IJ_DISPLAY.drawRect(bx, by, bw, bh, wine);
    if (h - (dst_y + dst_h) >= 16) {
      IJ_DISPLAY.setTextColor(wine, b565);
      IJ_DISPLAY.setFont(&fonts::Font0);
      IJ_DISPLAY.setTextSize(1);
      IJ_DISPLAY.drawCenterString("WIDE SCREEN", w / 2, dst_y + dst_h + 6);
    }
    return;
  }

  if (skin_id == 5) {
    // Charcoal Gray Wide handheld
    uint16_t bezel = IJ_DISPLAY.color565(98, 104, 118);
    uint16_t led_r = IJ_DISPLAY.color565(220, 40, 40);
    IJ_DISPLAY.drawRoundRect(bx - 6, by - 6, bw + 12, bh + 12, 10, bezel);
    IJ_DISPLAY.drawRoundRect(bx, by, bw, bh, 4, TFT_BLACK);
    if (dst_x >= 18) {
      IJ_DISPLAY.fillCircle(dst_x - 12, dst_y + 16, 2, led_r);
      // 3-color accent dots
      IJ_DISPLAY.fillCircle(14, 14, 3, IJ_DISPLAY.color565(220, 50, 50));
      IJ_DISPLAY.fillCircle(23, 14, 3, IJ_DISPLAY.color565(40, 120, 220));
      IJ_DISPLAY.fillCircle(32, 14, 3, IJ_DISPLAY.color565(50, 185, 90));
      // Speaker dots bottom-left
      for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
          IJ_DISPLAY.fillCircle(12 + c * 6, h - 28 + r * 6, 1, TFT_BLACK);
        }
      }
    }
    return;
  }

  if (skin_id == 6) {
    // Classic Off-White Vertical handheld
    uint16_t bezel = IJ_DISPLAY.color565(92, 94, 104);
    uint16_t slit = IJ_DISPLAY.color565(140, 138, 128);
    uint16_t navy = IJ_DISPLAY.color565(40, 50, 110);
    uint16_t red = IJ_DISPLAY.color565(165, 35, 70);
    int bpad_x = (dst_x >= 14) ? 12 : 3;
    int bpad_y = (dst_y >= 16) ? 12 : 3;
    int fbx = (dst_x >= bpad_x) ? dst_x - bpad_x : 0;
    int fby = (dst_y >= bpad_y) ? dst_y - bpad_y : 0;
    int fbw = dst_w + (dst_x - fbx) * 2;
    int fbh = dst_h + (dst_y - fby) * 2;
    IJ_DISPLAY.fillRoundRect(fbx, fby, fbw, fbh, 8, bezel);
    IJ_DISPLAY.drawFastHLine(fbx + 8, fby + 5, fbw - 16, red);
    IJ_DISPLAY.drawFastHLine(fbx + 8, fby + 8, fbw - 16, navy);
    if (dst_x - fbx >= 10) {
      IJ_DISPLAY.fillCircle(fbx + 6, dst_y + 24, 2, IJ_DISPLAY.color565(230, 40, 40));
    }
    // Speaker diagonal slits bottom-right
    for (int i = 0; i < 5; i++) {
      int sx = w - 42 + i * 7;
      int sy = h - 12;
      IJ_DISPLAY.drawLine(sx, sy, sx + 8, sy - 14, slit);
      IJ_DISPLAY.drawLine(sx + 1, sy, sx + 9, sy - 14, slit);
    }
    return;
  }

  if (skin_id == 7) {
    // Clear Purple handheld
    uint16_t pcb = IJ_DISPLAY.color565(78, 64, 106);
    uint16_t trace = IJ_DISPLAY.color565(96, 82, 130);
    uint16_t bezel = IJ_DISPLAY.color565(28, 30, 36);
    IJ_DISPLAY.drawRect(8, h / 2, w - 16, h / 2 - 8, pcb);
    IJ_DISPLAY.drawRoundRect(16, h / 2 + 10, w / 3, h / 3, 4, trace);
    int bpad_x = (dst_x >= 12) ? 10 : 3;
    int bpad_y = (dst_y >= 12) ? 10 : 3;
    int fbx = (dst_x >= bpad_x) ? dst_x - bpad_x : 0;
    int fby = (dst_y >= bpad_y) ? dst_y - bpad_y : 0;
    IJ_DISPLAY.fillRoundRect(fbx, fby, dst_w + (dst_x - fbx) * 2, dst_h + (dst_y - fby) * 2, 6, bezel);
    if (dst_x - fbx >= 8) {
      IJ_DISPLAY.fillCircle(fbx + 5, dst_y + 20, 2, IJ_DISPLAY.color565(240, 50, 50));
    }
    return;
  }

  if (skin_id == 8) {
    // Violet Wide handheld
    uint16_t bezel = IJ_DISPLAY.color565(22, 24, 32);
    uint16_t slit = IJ_DISPLAY.color565(45, 34, 95);
    int bpad_x = (dst_x >= 10) ? 8 : 3;
    int bpad_y = (dst_y >= 10) ? 8 : 3;
    int fbx = (dst_x >= bpad_x) ? dst_x - bpad_x : 0;
    int fby = (dst_y >= bpad_y) ? dst_y - bpad_y : 0;
    IJ_DISPLAY.fillRoundRect(fbx, fby, dst_w + (dst_x - fbx) * 2, dst_h + (dst_y - fby) * 2, 8, bezel);
    if (w - (dst_x + dst_w) >= 16) {
      IJ_DISPLAY.fillCircle(w - 12, 14, 3, IJ_DISPLAY.color565(60, 230, 90));
    }
    for (int i = 0; i < 4; i++) {
      IJ_DISPLAY.drawFastHLine(w - 36, h - 24 + i * 4, 24, slit);
    }
    return;
  }

  if (skin_id == 9) {
    // Two-tone Cyan / Orange-Red Joy-style handheld
    uint16_t cyan = IJ_DISPLAY.color565(0, 184, 230);
    uint16_t orange = IJ_DISPLAY.color565(255, 75, 58);
    int lw = (dst_x > 8) ? dst_x - 4 : (w / 8);
    int rx = (dst_x + dst_w + 4 < w) ? (dst_x + dst_w + 4) : (w - w / 8);
    int rw = w - rx;
    if (lw > 6) IJ_DISPLAY.fillRoundRect(0, 0, lw, h, 8, cyan);
    if (rw > 6) IJ_DISPLAY.fillRoundRect(rx, 0, rw, h, 8, orange);
    IJ_DISPLAY.drawRoundRect(bx, by, bw, bh, 3, TFT_DARKGREY);
    return;
  }
}

#endif // __IJ_SKINS_H__
