<p align="center">
  <img src="images/misojam-icon.png" alt="MisoJam M5 Icon" width="72" valign="middle" />
  <img src="images/misojam-logo.png" alt="MisoJam M5" height="72" valign="middle" />
</p>

# Sample Programs

[English README](README.md) | [日本語 README](README_ja.md)

MisoJam M5 用のサンプルプログラム一覧と、実機へのダウンロード・実行方法です。

<p align="center">
  <img src="images/misojam-samples.png" alt="MisoJam M5 Sample Screen Preview" width="760" />
</p>

---

## 1. サンプル一覧（`samples/`）

| ファイル | 内容 | kidspod.club 番号 |
| :--- | :--- | :--- |
| [jp_quiz.bas](samples/jp_quiz.bas) | 日本語・漢字 4択クイズ（全5問） | `2256` |
| [jp_font_demo.bas](samples/jp_font_demo.bas) | **8×8 美咲** / **16×16 東雲** フォント切替＆おみくじ | `2257` |
| [jp_memo.bas](samples/jp_memo.bas) | `RUN` 中に `Tab` でかな漢字/英字を切り替えて入力できるミニメモ帳 | `2263` |

---

## 2. ダウンロードして実行する方法

### A. `kidspod.club` からダウンロードする（`MJ GKP`）
Wi-Fi に接続して以下のコマンドを実行するだけで、すぐに読み込んで遊べます。

```basic
?"MJ CON <SSID> <PASSWORD>"
```

- **日本語・漢字クイズ（Slot 0 に保存して実行）**
  ```basic
  ?"MJ GKP 2256"
  SAVE 0
  RUN
  ```
- **8×8 / 16×16 フォント切替＆おみくじ（Slot 1 に保存して実行）**
  ```basic
  ?"MJ GKP 2257"
  SAVE 1
  RUN
  ```

### B. Web URL（GitHub など）から直接ダウンロードする（`MJ GETS`）
UTF-8 の `.bas` ファイルを置いた公開 URL から直接ダウンロードできます。

```basic
?"MJ GETS https://raw.githubusercontent.com/micutil/MisoJam-M5/main/samples/jp_quiz.bas"
RUN
```
```basic
?"MJ GETS https://raw.githubusercontent.com/micutil/MisoJam-M5/main/samples/jp_font_demo.bas"
RUN
```
> **Note**: リポジトリが Private の間は GitHub の raw URL へ匿名アクセスできないため、公開（Public）後または公開サーバーに配置した URL でご利用ください。

### C. microSD カードから読み込む（`MJ SDLOAD`）
PC/Mac で microSD カード（ルートまたは `/files/`）に `.bas` ファイルをコピーし、M5Stack に挿して読み込みます。

```basic
?"MJ SDLOAD jp_quiz.bas"
RUN
```
