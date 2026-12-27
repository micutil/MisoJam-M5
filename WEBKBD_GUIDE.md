# Web キーボード & ネット接続ガイド（MisoJam / GochuJam / DoubanJam 共通）

M5Stack Core2（および対応デバイス）で **Web キーボード + ライブ画面ミラーリング** を使うための、ネット接続設定（QRコード表示、`MJ APL`、`MJ APC`、`MJ SVR`）から iPhone Safari での操作画面までを、ステップごとの図解付きで解説します。

> **対象機種**: **MisoJam M5**（日本語） / **GochuJam M5**（韓国語） / **DoubanJam M5**（中国語） 共通

---

## STEP 1：まずは Core2 で「BtnA」を 1.5 秒長押し

M5Stack Core2 の画面下部にある **左側の赤丸タッチボタン（`BtnA`）** を **1.5 秒間長押し** すると、自動で Web サーバーが起動し、接続状態に応じた QR コードが表示されます。

<p align="center">
  <img src="images/webkbd-step1-btn.svg" alt="STEP 1: BtnA 1.5秒長押しとQR表示の分岐" width="820" />
</p>

- **自宅 Wi-Fi に未接続のとき**: Core2 が親機（SoftAP: `IJM5Stack`）になり、**「`1/2 Wi-Fi AP`」** の QR コードが表示されます。
- **自宅 Wi-Fi に接続済みのとき**: `1/2` は自動でスキップされ、いきなり **「`WebKbd URL`」** の QR コードが表示されます。

---

## ケース A：SoftAP（直接接続・Wi-Fi ルーター不要）の場合

外出先やイベント会場など、Wi-Fi ルーターがない環境で iPhone と Core2 を **1対1で直接つなぐ** 方法です。

<p align="center">
  <img src="images/webkbd-step2-softap.svg" alt="ケースA: SoftAP（直接接続）の手順" width="820" />
</p>

1. **Core2 の `BtnA`（左下の赤丸）を 1.5 秒長押し**
   - 画面上部にシアンの文字で **`1/2 Wi-Fi AP`**、下に **`IJM5Stack`** と QR コードが表示されます。
   - **iPhone の標準カメラ** でこの QR コードを読み取り、画面上の **「ネットワーク "IJM5Stack" に接続」** をタップします（パスワードなし）。
   - ※ カメラでうまく読めない場合は、iPhone の「設定」→「Wi-Fi」から **`IJM5Stack`** を選んで接続してください。
2. **Core2 の `BtnA` を短く 1 回押す**
   - 画面が **`2/2 WebKbd`** に切り替わり、URL（`http://192.168.4.1/`）の QR コードが表示されます。
   - **iPhone の標準カメラ** でこの QR コードを読み取り、黄色い URL バナー（`192.168.4.1`）をタップすると **Safari** が開きます。
3. **Core2 の `BtnA` をもう一度短く押す**
   - Core2 の画面が通常の **IchigoJam BASIC 画面** に戻ります。

> **注意**: SoftAP（`IJM5Stack`）に接続している間、iPhone はインターネット（外部サイト）には繋がりません。使い終わったら iPhone の Wi-Fi を元の自宅 Wi-Fi に戻してください。

---

## ケース B：自宅 Wi-Fi に繋ぐ場合（初回設定：`APL` → `APC` → `SVR`）

自宅の Wi-Fi ルーターに Core2 を参加させると、**iPhone がネットに繋がったまま** Web キーボードが使え、**次回からは電源を入れるだけで自動接続** されます。

<p align="center">
  <img src="images/webkbd-step3-homewifi.svg" alt="ケースB/C: 自宅Wi-Fiへの接続手順" width="820" />
</p>

> **ヒント（キーボードが無いとき）**: 最初に **ケース A（SoftAP）** で iPhone の Web キーボードを開いておけば、スマホの画面から以下の `MJ` コマンドをそのまま打ち込めます！

1. **周囲の Wi-Fi をスキャン（`MJ APL`）**
   ```basic
   ?"MJ APL"
   ```
   Core2 の画面に、見つかった Wi-Fi が番号付きで表示されます。
   ```text
   '0:MyHomeWiFi (-48dBm)
   '1:Guest-AP (-72dBm)
   ```
2. **番号または SSID を指定して接続（`MJ APC`）**
   ```basic
   ?"MJ APC 0 パスワード"
   ```
   （例：`0` 番の `MyHomeWiFi` に接続する場合。`?"MJ APC MyHomeWiFi パスワード"` のように SSID 直接指定も可能です）
   - 接続に成功すると **`'CONNECTED 192.168.x.x`** と表示され、SSID とパスワードが本体フラッシュに **自動保存** されます（最大 8 箇所の AP を記憶）。
   - ※ SoftAP が動いていた場合は自動で停止し、自宅 Wi-Fi モードに切り替わります。
3. **Web サーバーを起動（`MJ SVR` または `BtnA` 1.5 秒長押し）**
   ```basic
   ?"MJ SVR"
   ```
   または Core2 の `BtnA` を 1.5 秒長押しします。
   - コマンド実行時は **`'SVR STARTED 192.168.x.x (http://micjack.local/)`** と表示されます。
   - `BtnA` 長押しの場合は、いきなり **`WebKbd URL`** の QR コードが表示されます。
4. **iPhone のカメラで QR を読み取る**（同じ自宅 Wi-Fi に繋がった iPhone を使用）
   - Safari で `http://192.168.x.x/` または `http://micjack.local/` が開きます。

---

## ケース C：自宅 Wi-Fi を一度設定したあと（2回目以降）

一度 `MJ APC` で自宅 Wi-Fi への接続に成功すると、次回以降は設定作業は不要です。

1. **Core2 の電源を ON にする**
   - 起動と同時に、前回接続した自宅 Wi-Fi へ **自動で再接続** します（最大 8 秒）。
   - もし別の場所（会社・学校など）の登録済み Wi-Fi がある場合は、最大 8 スロットの記憶リストから電波の一番強い AP を自動で選んで接続します。
2. **Core2 の `BtnA` を 1.5 秒長押し**（または `?"MJ SVR"`）
   - **`1/2` 画面はスキップされ、即座に `WebKbd URL` の QR コード** が表示されます。
3. **iPhone Safari で開く**
   - QR コードを読み取るか、Safari に **`http://micjack.local/`** をブックマークしておけば、**次回からは QR を撮らずにそのまま開けます**。

---

## STEP 4：iPhone Safari 上での Web キーボードの見え方

ブラウザで開くと、Core2 の画面がリアルタイムで同期表示（ライブミラー）され、iPhone のキーボードから日本語・韓国語・中国語を直接入力できます。

<p align="center">
  <img src="images/webkbd-step4-iphone.svg" alt="STEP 4: iPhone Safari上のWebキーボード画面" width="820" />
</p>

### 画面の各部の説明
- **上部ヘッダー**:
  - **`DOT` / `TXT` ボタン**: 16×16 ドットの完全再現画面ミラーと、軽量なテキスト表示を切り替えます。
  - **`Live:ON` / `Line` ボタン**: `Live:ON` では 1 文字打つごとに即送信、`Line` ではまとめて 1 行送信します。
  - **`Virtual KB` ボタン**: ゲームパッドや特殊キー付きの専用仮想キーボード（`/ijkbl.html`）に切り替えます。
  - **`KB Close` ボタン**（または黒画面エリアをタップ）: iPhone のソフトウェアキーボードを閉じます。
- **中央（ライブミラー画面）**:
  - Core2 の液晶に表示されている日本語・ハングル・中国語がそのままリアルタイムで表示されます。
- **入力欄 & ワンタップボタン**:
  - 入力欄をタップすると iPhone の日本語フリック / 韓国語 / 中国語キーボードが開き、変換後の文字（UTF-8）をそのまま送信できます。
  - **`RUN` / `LIST` / `CLS` / `ESC` / `BS` / 矢印 / `" : ? ↵`**: よく使う命令や記号をワンタップで入力できます。
  - **IME 切替ボタン（機種ごとの違い）**:
    - **MisoJam / DoubanJam**: **`TAB:OFF`** ボタン（押すと本体の `Tab` IME 状態を切り替えます）
    - **GochuJam**: **`IME:OFF`** ボタン（押すたびに **`IME:OFF` → `IME:ROM`（ローマ字）→ `IME:2B`（2ボル式）** と切り替わります）

---

## よく使う Wi-Fi / Web 関連コマンド一覧 & トラブルシューティング

| コマンド | 動作 |
|---|---|
| `?"MJ APL"` | 周囲の Wi-Fi（SSID）をスキャンして番号付きで一覧表示 |
| `?"MJ APC 0 パスワード"` | 一覧の `0` 番の Wi-Fi に接続（成功で自動保存） |
| `?"MJ APC"` | 保存済みの Wi-Fi に手動で再接続（接続済みなら IP を表示） |
| `?"MJ APS"` | 現在の Wi-Fi 接続状態を確認（`1 (IP)` または `0`） |
| `?"MJ RGL"` | 自動保存されている最大 8 個の Wi-Fi スロット一覧を表示 |
| `?"MJ RGC 0"` | 記憶済みスロット `0` 番に接続 |
| `?"MJ SVR"` | Web キーボードサーバーを起動 |
| `?"MJ SVR STOP"` | Web サーバーと SoftAP を停止 |

### うまく繋がらないときは？
- **`http://micjack.local/` が開かない場合**:
  QR コードの下に表示されている IP アドレス（例: `http://192.168.1.45/`）を直接 Safari に入力してください。また、iPhone が **Core2 と同じ Wi-Fi（または `IJM5Stack`）** に繋がっているかご確認ください。
- **自宅の Wi-Fi が 5GHz の場合**:
  ESP32（M5Stack Core2）は **2.4GHz 帯の Wi-Fi のみ** 対応しています。`?"MJ APL"` に出てこない場合は 2.4GHz 側の SSID（`-G` や `2G` 等）をお選びください。
- **SSID にスペース（空白）が含まれる場合**:
  スペースの前に `\` を入れて `?"MJ APC My\ Home\ WiFi パスワード"` のように入力してください。
