# Web Keyboard & Wi-Fi Setup Guide (IJM5Stack Common Feature)

**English** | [日本語](WEBKBD_GUIDE_ja.md)

This step-by-step visual guide explains how to set up Wi-Fi (`QR Code`, `MJ APL`, `MJ APC`, `MJ SVR`) and use the **Web Keyboard + Live Screen Mirroring** on **IJM5Stack** and its multilingual editions (**MisoJam M5 / GochuJam M5 / DoubanJam M5**) using M5Stack Core2 and an iPhone.

---

## STEP 1: Hold `BtnA` (Bottom-Left Red Circle) on Core2 for 1.5 Seconds

Press and hold the **leftmost red touch circle (`BtnA`)** below the M5Stack Core2 screen for **1.5 seconds**. The built-in Web server starts automatically and displays a QR code based on your current Wi-Fi state.

<p align="center">
  <img src="images/webkbd-step1-btn-en.svg" alt="STEP 1: Hold BtnA for 1.5s and QR Code Flow" width="820" />
</p>

- **When NOT connected to Home Wi-Fi**: Core2 launches its own SoftAP (`IJM5Stack`) and displays the **`1/2 Wi-Fi AP`** QR code.
- **When ALREADY connected to Home Wi-Fi**: The `1/2` screen is skipped automatically, and the **`WebKbd URL`** QR code appears immediately.

---

## Case A: SoftAP Mode (Direct Connection — No Router Needed)

Use this mode when there is no Wi-Fi router around (outdoors, workshops, events) to connect your iPhone **1-to-1 directly** to Core2.

<p align="center">
  <img src="images/webkbd-step2-softap-en.svg" alt="Case A: SoftAP Direct Connection Flow" width="820" />
</p>

1. **Hold `BtnA` on Core2 for 1.5 seconds**
   - The screen shows **`1/2 Wi-Fi AP`** and **`IJM5Stack`** with a QR code.
   - Scan it with your **iPhone Camera** and tap **"Join 'IJM5Stack' Network"** (no password required).
   - *(Alternatively, open iPhone Settings → Wi-Fi and select `IJM5Stack`.)*
2. **Short-press `BtnA` on Core2 once**
   - The screen switches to **`2/2 WebKbd`** (`http://192.168.4.1/`).
   - Scan this second QR code with your **iPhone Camera** and tap the yellow URL banner to open **Safari**.
3. **Short-press `BtnA` on Core2 once more**
   - Core2 returns to the normal **IchigoJam BASIC** screen.

> **Note**: While connected to SoftAP (`IJM5Stack`), your iPhone cannot reach the external internet. Switch back to your regular Wi-Fi when finished.

---

## Case B: Connecting to Home Wi-Fi (First-Time Setup: `APL` → `APC` → `SVR`)

Connecting Core2 to your home Wi-Fi router lets you use the Web Keyboard **while keeping internet access on your iPhone**, and **auto-connects on every future boot**.

<p align="center">
  <img src="images/webkbd-step3-homewifi-en.svg" alt="Case B/C: Home Wi-Fi Setup Flow" width="820" />
</p>

> **Tip (No physical keyboard?)**: Start with **Case A (SoftAP)** to open the Web Keyboard on your iPhone first, then type the `MJ` commands below right from your phone!

1. **Scan nearby Wi-Fi networks (`MJ APL`)**
   ```basic
   ?"MJ APL"
   ```
   Core2 lists detected Wi-Fi networks with index numbers:
   ```text
   '0:MyHomeWiFi (-48dBm)
   '1:Guest-AP (-72dBm)
   ```
2. **Connect by index or SSID (`MJ APC`)**
   ```basic
   ?"MJ APC 0 password"
   ```
   *(You can also specify the SSID directly: `?"MJ APC MyHomeWiFi password"`.)*
   - On success, Core2 prints **`'CONNECTED 192.168.x.x`** and **automatically saves** the SSID and password to flash memory (up to 8 AP slots).
   - If SoftAP was active, it automatically stops and switches to Home Wi-Fi mode.
3. **Start the Web server (`MJ SVR` or Hold `BtnA` 1.5s)**
   ```basic
   ?"MJ SVR"
   ```
   Or hold `BtnA` on Core2 for 1.5 seconds.
   - The command prints **`'SVR STARTED 192.168.x.x (http://micjack.local/)`**.
   - Holding `BtnA` jumps straight to the **`WebKbd URL`** QR code.
4. **Scan the QR code with your iPhone** (connected to the same home Wi-Fi)
   - Safari opens `http://192.168.x.x/` or `http://micjack.local/`.

---

## Case C: Subsequent Boots (Already Configured)

Once `MJ APC` succeeds, no further setup is needed:

1. **Power ON Core2**
   - Automatically reconnects to your last saved Wi-Fi on boot (up to 8 seconds). If multiple locations (up to 8 slots) are saved, it picks the strongest available AP automatically.
2. **Hold `BtnA` for 1.5 seconds** (or run `?"MJ SVR"`)
   - Skips the `1/2` screen and immediately displays the **`WebKbd URL`** QR code.
3. **Open in iPhone Safari**
   - Scan the QR code, or **bookmark `http://micjack.local/` in Safari** so you don't even need to scan the QR code next time!

---

## STEP 4: Web Keyboard View & Controls on iPhone Safari

Once opened in Safari, Core2's screen is mirrored live in real time, and you can type directly from your iPhone keyboard.

<p align="center">
  <img src="images/webkbd-step4-iphone-en.svg" alt="STEP 4: iPhone Safari Web Keyboard Screen" width="820" />
</p>

### UI Overview
- **Header Controls**:
  - **`DOT` / `TXT`**: Switch between pixel-accurate dot mirroring and lightweight text view.
  - **`Live:ON` / `Line`**: `Live:ON` sends each keystroke immediately; `Line` sends a full line on Enter.
  - **`Virtual KB`**: Opens the full virtual keyboard & gamepad layout (`/ijkbl.html`).
  - **`KB Close`** (or tap the black mirror area): Dismisses the iPhone software keyboard.
- **Center (Live Mirror Screen)**:
  - Mirrors Core2's LCD in real time (ASCII, Kana, Japanese, Hangul, and Chinese).
- **Input Box & Quick Buttons**:
  - Tap the input box to type with your iPhone's native keyboard (supports UTF-8 multilingual input on MisoJam / GochuJam / DoubanJam).
  - **`RUN` / `LIST` / `CLS` / `ESC` / `BS` / Arrows / `" : ? ↵`**: One-tap shortcuts for common BASIC commands and symbols.
  - **IME Button Difference**:
    - **IJM5Stack / MisoJam / DoubanJam**: **`TAB:OFF`** button (sends `Tab`)
    - **GochuJam**: **`IME:OFF`** button (cycles **`IME:OFF` → `IME:ROM` (Romaja) → `IME:2B` (2-Beolsik)**)

---

## Quick Command Reference & Troubleshooting

| Command | Description |
|---|---|
| `?"MJ APL"` | Scan nearby Wi-Fi networks and show numbered list |
| `?"MJ APC 0 password"` | Connect to network #0 and auto-save credentials |
| `?"MJ APC"` | Reconnect to saved Wi-Fi (or show current IP) |
| `?"MJ APS"` | Check Wi-Fi status (`1 (IP)` or `0`) |
| `?"MJ RGL"` | List saved Wi-Fi slots (up to 8) |
| `?"MJ RGC 0"` | Connect to saved slot #0 |
| `?"MJ SVR"` | Start the Web Keyboard server |
| `?"MJ SVR STOP"` | Stop the Web server and SoftAP |

### Troubleshooting
- **`http://micjack.local/` doesn't open**:
  Enter the IP address shown below the QR code directly in Safari (e.g., `http://192.168.1.45/`), and verify your iPhone is on the **same Wi-Fi** (or `IJM5Stack`).
- **Home Wi-Fi is 5GHz**:
  ESP32 (M5Stack Core2) supports **2.4GHz Wi-Fi only**. Choose your 2.4GHz SSID if yours does not appear in `?"MJ APL"`.
- **SSID contains spaces**:
  Escape spaces with `\`, e.g. `?"MJ APC My\ Home\ WiFi password"`.
