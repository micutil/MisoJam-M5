# <img src="../images/ijm5stack-icon-256.png" height="28" align="absmiddle" alt=""> IJM5Stack (RISC-V / ESP32) 開発ベース

M5Stack 社の RISC-V マイコン（M5Stamp C3U Mate）および ESP32 シリーズ（M5Stack / AtomS3 / Stamp S3 等）向け **IJM5Stack**（IchigoJam BASIC 1.4 MIT版互換）ファームウェアの開発プロジェクトです。

## 📁 構成
- `ijm5stack.ino`: Arduino エントリポイント（FreeRTOS タスクから `ichigojam_main()` を起動）
- `platformio.ini`: PlatformIO 用ターゲットボード設定（`m5stamp_c3u` / ESP32-C3 RISC-V）
- `src/config.h`: タイトル・バージョン定数設定（`IJM5Stack 1.0.0`）
- `src/system.h` / `src/keyboard.h` / `src/flashstorage.h`: ハードウェア抽象化レイヤ（USB-CDC シリアル、`DRAW` の `0x16` MonWin 同期、NVS 保存）
- `src/ij_core.c`: `../IchigoJam_BASIC/main.c` の C99 ビルド用ラッパー
- `src/ij_port.cpp` / `src/ij_micjack.cpp`: Arduino I/O・I2C・IR・内蔵 MicJack ブリッジ

## 🔨 ビルドと書き込み（M5Stamp C3U Mate / `arduino-cli`）
XMC 4MB フラッシュでの安定起動と USB-CDC（`HWCDC`）有効化のため、`CDCOnBoot=cdc,FlashMode=dio,FlashFreq=40` を指定し、`build.extra_flags` を上書きしないよう `compiler.c.extra_flags` / `compiler.cpp.extra_flags` にインクルードパスを渡します。

```bash
# ビルド
arduino-cli compile \
  --fqbn m5stack:esp32:stamp_c3:CDCOnBoot=cdc,FlashMode=dio,FlashFreq=40 \
  --output-dir build/m5stamp_c3u \
  --build-property "compiler.c.extra_flags=-DC99 -I$(pwd)/src -I$(cd ../IchigoJam_BASIC && pwd) -I$(cd ../console/src && pwd)" \
  --build-property "compiler.cpp.extra_flags=-DC99 -I$(pwd)/src -I$(cd ../IchigoJam_BASIC && pwd) -I$(cd ../console/src && pwd)" \
  .

# 書き込み（中央ボタン GPIO9 を押したまま USB-C 接続してダウンロードモードに入れる）
arduino-cli upload \
  -p /dev/cu.usbmodem1101 \
  --fqbn m5stack:esp32:stamp_c3:CDCOnBoot=cdc,FlashMode=dio,FlashFreq=40 \
  --input-dir build/m5stamp_c3u
```

書き込み後は **ボタンを何も押さずに USB-C を抜き差し** して通常起動し、シリアル端末（`115200bps`）で接続してください。

## 🔗 IJUtilities 側の公開制御
`IJUtilities/AppModule.xojo_code` に定義した定数 `kEnableM5Stack As Boolean = False` により、開発中の M5Stack 関連 UI や機能は通常リリースから完全に隠せる構成になっています。
