# MisoJam M5 (`味噌Jam`)

[English](README.md) | [日本語](README_ja.md) | [Samples](Sample.md)

**MisoJam M5 (`味噌Jam`)** is a Japanese (Hiragana / Katakana / JIS Kanji) capable IchigoJam BASIC compatible environment for M5Stack / ESP32 devices, built on the `IJM5Stack` LCD, touch, CardKB, and MicJack platform.

## Key Features
- **Dual Built-in Japanese Bitmap Fonts (`mj_jp_font.h`, 6,998 glyphs JIS Level 1 & 2)**:
  - `?"MJ FONT 0"`: **16×16 Shinonome Gothic** (Public Domain) — crisp high-resolution Kanji & Kana
  - `?"MJ FONT 1"`: **8×8 Misaki Gothic** (Free) — retro 8×8 dot-art Kanji & Kana
- **Japanese Romaji & Kana-Kanji IME (`mj_jp_ime.h`)**:
  - `?"MJ IM0"` (`ASCII`): Standard English / BASIC command mode
  - `?"MJ IM1"` (`HIRA`): Romaji → Hiragana input
  - `?"MJ IM2"` (`KANA`): Romaji → Katakana input
  - `?"MJ IM3"` (`KANJI`): Romaji → Hiragana + **Space** key Kana-Kanji conversion (cycles candidates, Enter/next char commits)
  - `Tab` / `Ctrl+K` (`0x0B`): Quick toggle between ASCII and Japanese IME.
- **Samples (`samples/`)**:
  - `samples/jp_quiz.bas`: Japanese Kanji 4-choice quiz (`?"MJ GKP 2256"` on kidspod.club)
  - `samples/jp_font_demo.bas`: 8×8 / 16×16 font switcher & omikuji (`?"MJ GKP 2257"` on kidspod.club)
- **IchigoJam BASIC + MicJack + CardKB + Touch UI**:
  - Full IchigoJam BASIC compatibility (`PRINT`, `LIST`, `SAVE`/`LOAD`, `OUT`/`IN`/`ANA`/`PWM`/`LED`/`BEEP`/`PLAY`/`I2C`)
  - CardKB (I2C), Web Keyboard (`MJ APC` / `MJ SVR`), Touch Pads (`GJ PAD`), External SPI LCD (`MJ EXTLCD`), microSD (`MJ SDLOAD` / `MJ SDSAVE`), kidspod.club (`MJ GKP` / `MJ PKP`).
