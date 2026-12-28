<p align="center">
  <img src="images/misojam-icon.png" alt="MisoJam M5 Icon" width="88" valign="middle" />
  <img src="images/misojam-logo.png" alt="MisoJam M5" height="88" valign="middle" />
</p>

[English](README.md) | [日本語](README_ja.md) | [Samples](Sample.md) | [Web Keyboard Guide](WEBKBD_GUIDE.md) | [Web Installer](https://micutil.github.io/MisoJam-M5/)

**MisoJam M5 (`味噌Jam`)** is a Japanese (Hiragana / Katakana / JIS Kanji) capable IchigoJam BASIC compatible environment for M5Stack / ESP32 devices, built on the `IJM5Stack` LCD, touch, CardKB, and MicJack platform.

## Key Features
- **Dual Built-in Japanese Bitmap Fonts (`mj_jp_font.h`, 6,998 glyphs JIS Level 1 & 2)**:
  - `?"MJ FONT 0"`: **16×16 Shinonome Gothic** (Public Domain) — crisp high-resolution Kanji & Kana
  - `?"MJ FONT 1"`: **8×8 Misaki Gothic** (Free) — retro 8×8 dot-art Kanji & Kana
- **Japanese Romaji & Kana-Kanji IME (`mj_jp_ime.h`)**:
  - `?"MJ IM0"` (`ASCII`): Standard English / BASIC command mode
  - `?"MJ IM1"` (`HIRA`): Romaji → Hiragana input
  - `?"MJ IM2"` (`KANA`): Romaji → Katakana input
  - `?"MJ IM3"` (`KANJI`): Romaji → Hiragana + **Space** key Kana-Kanji conversion (12,000-entry built-in dictionary; cycles candidates, Enter/next char commits)
  - `Tab` / `Ctrl+K` (`0x0B`): Cycles through `ASCII` (`TAB:OFF`) → `HIRA` (`TAB:あ`) → `KANA` (`TAB:ア`) → `KANJI` (`TAB:漢`) on each press (also shown on the Web Keyboard `TAB` button).
- **Samples (`samples/`)**:
  - `samples/jp_quiz.bas`: Japanese Kanji 4-choice quiz (`?"MJ GKP 2256"` on kidspod.club)
  - `samples/jp_font_demo.bas`: 8×8 / 16×16 font switcher & omikuji (`?"MJ GKP 2257"` on kidspod.club)
  - <img src="images/misojam-samples.png" alt="MisoJam M5 Sample Screen Preview" width="640" />
- **IchigoJam BASIC + MicJack + CardKB + Touch UI**:
  - Full IchigoJam BASIC compatibility (`PRINT`, `LIST`, `SAVE`/`LOAD`, `OUT`/`IN`/`ANA`/`PWM`/`LED`/`BEEP`/`PLAY`/`I2C`)
  - CardKB (I2C), Web Keyboard (`MJ APC` / `MJ SVR`), Touch Pads (`GJ PAD`), External SPI LCD (`MJ EXTLCD`), microSD (`MJ SDLOAD` / `MJ SDSAVE`), kidspod.club (`MJ GKP` / `MJ PKP`).

## Web Installer
You can flash prebuilt binaries directly from Chrome / Edge via Web Serial:
- **MisoJam M5 Web Installer**: https://micutil.github.io/MisoJam-M5/
  *(Enable GitHub Pages from `Settings > Pages > Deploy from branch: main / docs`)*

## How to Build (`arduino-cli`)
Requires `arduino-cli` with the `m5stack:esp32` board package and `M5Unified` / `M5GFX` / `NimBLE-Arduino` libraries installed.

### 1. Build a single board (Example: M5Stack Core2 4K)
```bash
cd ijm5stack
arduino-cli compile \
  --fqbn m5stack:esp32:core2:PSRAM=disabled,PartitionScheme=huge_app \
  --output-dir build/m5stack_core2_4k \
  --build-property "compiler.c.extra_flags=-DC99 -DIJ_BOARD_CORE2 -DIJ_4K_MODE=1 -I$(pwd)/src -I$(cd ../IchigoJam_BASIC && pwd) -I$(cd ../console/src && pwd)" \
  --build-property "compiler.cpp.extra_flags=-DC99 -DIJ_BOARD_CORE2 -DIJ_4K_MODE=1 -I$(pwd)/src -I$(cd ../IchigoJam_BASIC && pwd) -I$(cd ../console/src && pwd)" \
  .
```

### 2. Build merged binaries & manifests for Web Installer
```bash
python3 docs/build_firmware.py m5stack_core2_4k m5stack_cores3_4k m5stack_core_4k m5cardputer_4k m5stickc_plus2_4k generic_esp32_4k_ili9341
```

---

## ⚠️ Disclaimer
This software (firmware, Web Installer, prebuilt binaries), sample programs, and documentation are provided **AS-IS** without any warranty of completeness, safety, or fitness for a particular purpose. Use everything at **your own risk**. The author and contributors shall not be held liable for any hardware damage, data loss, communication issues, or any other damages arising from the use of this project. (Note: ESP32 / ESP32-S3 GPIOs are **3.3V only** and NOT 5V-tolerant.)

- **Use of Generative AI**: Generative AI was used in the development and creation of this project's source code, documentation, and assets. Please review and use them at your own discretion.
