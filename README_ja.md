# MisoJam M5 (`味噌Jam`)

[English](README.md) | [日本語](README_ja.md) | [サンプル (Sample.md)](Sample.md)

**MisoJam M5（味噌Jam）** は、`IJM5Stack` の LCD・タッチパネル・CardKB・MicJack 機能をベースに、**8×8 美咲フォント** と **16×16 東雲フォント** の両方および日本語ローマ字・かな漢字変換 IME を内蔵した M5Stack / ESP32 向け IchigoJam BASIC 互換環境です。

## 主な特徴
- **8×8 / 16×16 日本語フォント両対応（`mj_jp_font.h`、JIS第一・第二水準 6,998文字内蔵）**:
  - `?"MJ FONT 0"`：**16×16 東雲ゴシック**（Public Domain）— 画数の多い漢字もくっきり読める高精細表示（デフォルト）
  - `?"MJ FONT 1"`：**8×8 美咲ゴシック**（フリー）— レトロで味わい深い 8×8 ドット表示
- **日本語ローマ字・かな漢字変換 IME（`mj_jp_ime.h`）**:
  - `?"MJ IM0"`（`ASCII`）：標準の英数字・BASIC コマンド入力モード
  - `?"MJ IM1"`（`ひらがな`）：ローマ字 → ひらがなリアルタイム入力
  - `?"MJ IM2"`（`カタカナ`）：ローマ字 → 全角カタカナリアルタイム入力
  - `?"MJ IM3"`（`かな漢字`）：ローマ字でひらがなを入力し、**Space キー**で漢字変換（押すごとに候補切り替え、Enter や次の文字で確定）
  - `Tab` / `Ctrl+K`（`0x0B`）：ASCII モードと直前の日本語 IME をワンタッチで切り替えられます。
- **サンプルプログラム（`samples/`）**:
  - `samples/jp_quiz.bas`：日本語・漢字 4択クイズ（kidspod.club：`?"MJ GKP 2256"`）
  - `samples/jp_font_demo.bas`：8×8 / 16×16 フォント切り替え＆おみくじデモ（kidspod.club：`?"MJ GKP 2257"`）
- **IchigoJam BASIC + MicJack + CardKB + タッチ UI**:
  - IchigoJam BASIC 命令（`PRINT`, `LIST`, `SAVE`/`LOAD`, `OUT`/`IN`/`ANA`/`PWM`/`LED`/`BEEP`/`PLAY`/`I2C` 等）をフルサポート
  - CardKB (I2C)、Web キーボード（`MJ APC` / `MJ SVR`）、画面タッチパッド（`GJ PAD`）、外付け SPI LCD（`MJ EXTLCD`）、microSD（`MJ SDLOAD` / `MJ SDSAVE`）、kidspod.club（`MJ GKP` / `MJ PKP`）に対応。
