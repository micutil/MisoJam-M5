<p align="center">
  <img src="images/misojam-icon.png" alt="MisoJam M5 Icon" width="88" valign="middle" />
  <img src="images/misojam-logo.png" alt="MisoJam M5 (味噌Jam)" height="88" valign="middle" />
</p>

[English](README.md) | [日本語](README_ja.md) | [サンプル (Sample.md)](Sample.md) | [Webキーボードガイド](WEBKBD_GUIDE_ja.md) | [Web インストーラー](https://micutil.github.io/MisoJam-M5/)

**MisoJam M5（味噌Jam）** は、`IJM5Stack` の LCD・タッチパネル・CardKB・MicJack 機能をベースに、**8×8 美咲フォント** と **16×16 東雲フォント** の両方および日本語ローマ字・かな漢字変換 IME を内蔵した M5Stack / ESP32 向け IchigoJam BASIC 互換環境です。

## 主な特徴
- **8×8 / 16×16 日本語フォント両対応（`mj_jp_font.h`、JIS第一・第二水準 6,998文字内蔵）**:
  - `?"MJ FONT 0"`：**16×16 東雲ゴシック**（Public Domain）— 画数の多い漢字もくっきり読める高精細表示（デフォルト）
  - `?"MJ FONT 1"`：**8×8 美咲ゴシック**（フリー）— レトロで味わい深い 8×8 ドット表示
- **日本語ローマ字・かな漢字変換 IME（`mj_jp_ime.h`）**:
  - `?"MJ IM0"`（`ASCII`）：標準の英数字・BASIC コマンド入力モード
  - `?"MJ IM1"`（`ひらがな`）：ローマ字 → ひらがなリアルタイム入力
  - `?"MJ IM2"`（`カタカナ`）：ローマ字 → 全角カタカナリアルタイム入力
  - `?"MJ IM3"`（`かな漢字`）：ローマ字でひらがなを入力し、**Space キー**で漢字変換（12,000 語内蔵辞書搭載。押すごとに候補切り替え、Enter や次の文字で確定）
  - `Tab` / `Ctrl+K`（`0x0B`）：押すたびに `ASCII`（`TAB:OFF`）→ `ひらがな`（`TAB:あ`）→ `カタカナ`（`TAB:ア`）→ `かな漢字`（`TAB:漢`）と順番に切り替わります（Web キーボードの `TAB` ボタンにも表示されます）。
- **サンプルプログラム（`samples/`）**:
  - `samples/jp_quiz.bas`：日本語・漢字 4択クイズ（kidspod.club：`?"MJ GKP 2256"`）
  - `samples/jp_font_demo.bas`：8×8 / 16×16 フォント切り替え＆おみくじデモ（kidspod.club：`?"MJ GKP 2257"`）
  - <img src="images/misojam-samples.png" alt="MisoJam M5 サンプル実行画面イメージ" width="640" />
- **IchigoJam BASIC + MicJack + CardKB + タッチ UI**:
  - IchigoJam BASIC 命令（`PRINT`, `LIST`, `SAVE`/`LOAD`, `OUT`/`IN`/`ANA`/`PWM`/`LED`/`BEEP`/`PLAY`/`I2C` 等）をフルサポート
  - CardKB (I2C)、Web キーボード（`MJ APC` / `MJ SVR`）、画面タッチパッド（`GJ PAD`）、外付け SPI LCD（`MJ EXTLCD`）、microSD（`MJ SDLOAD` / `MJ SDSAVE`）、kidspod.club（`MJ GKP` / `MJ PKP`）に対応。

## Web インストーラ
Chrome / Edge を使ってブラウザ上から直接ファームウェアを書き込めます：
- **MisoJam M5 Web Installer**: https://micutil.github.io/MisoJam-M5/
  *（GitHub リポジトリの `Settings > Pages` で `Branch: main` / `Folder: /docs` を設定すると公開されます）*

## ビルド方法（`arduino-cli`）
`arduino-cli` と、`m5stack:esp32` ボードパッケージ、および `M5Unified` / `M5GFX` / `NimBLE-Arduino` ライブラリが必要です。

### 1. 単体ビルド例（M5Stack Core2 4K 版）
```bash
cd ijm5stack
arduino-cli compile \
  --fqbn m5stack:esp32:core2:PSRAM=disabled,PartitionScheme=huge_app \
  --output-dir build/m5stack_core2_4k \
  --build-property "compiler.c.extra_flags=-DC99 -DIJ_BOARD_CORE2 -DIJ_4K_MODE=1 -I$(pwd)/src -I$(cd ../IchigoJam_BASIC && pwd) -I$(cd ../console/src && pwd)" \
  --build-property "compiler.cpp.extra_flags=-DC99 -DIJ_BOARD_CORE2 -DIJ_4K_MODE=1 -I$(pwd)/src -I$(cd ../IchigoJam_BASIC && pwd) -I$(cd ../console/src && pwd)" \
  .
```

### 2. Web インストーラ用バイナリ＆マニフェストの一括ビルド
```bash
python3 docs/build_firmware.py m5stack_core2_4k m5stack_cores3_4k m5stack_core_4k m5cardputer_4k m5stickc_plus2_4k generic_esp32_4k_ili9341
```

---

## ⚠️ 免責事項（Disclaimer）
本ソフトウェア（ファームウェア・Web インストーラ・ビルド済みバイナリ）、サンプルプログラム、およびドキュメントは **現状のまま（AS-IS）** 提供され、動作の完全性・安全性・特定目的への適合性を保証するものではありません。本プロジェクトを使用したことにより生じた機器の故障・データの消失・通信トラブルその他いかなる損害についても、作者および関係者は一切の責任を負いません。すべて **利用者ご自身の責任** においてご利用ください。（※ESP32 / ESP32-S3 の GPIO は **3.3V 専用・5V 非耐性** です）

- **生成 AI の利用について**：本プロジェクトのソースコード・ドキュメント・画像等の作成には生成 AI を利用しています。内容をご確認のうえ、自己責任でご利用ください。
