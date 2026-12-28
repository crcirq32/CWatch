# Pocket Panel

A three-page touch interface for the Waveshare ESP32-S3-Touch-AMOLED-1.8, with a web page that flashes it. Written for V1 (SH8601/FT3168) and V2 (CO5300/CST820) boards. It has not been compiled with the ESP32 toolchain or tested on a board yet; the first GitHub Actions run is the first real build.

## Back up the board first

Flashing replaces everything on the board, including its AI chatbot. Open the flasher in Chrome or Edge, click **Connect and back up**, and download both files.

- **Full backup** restores the whole board. Keep it private and never commit it: it can hold your Wi-Fi password and device keys. `.gitignore` excludes `.bin` files for that reason.
- **OldDeviceBackUp.zip** holds the firmware and apps with saved settings blanked. That is the copy to upload to this repository. The flasher can upload it for you with a fine-grained GitHub token (this repository only, Contents: Read and write). It never replaces an existing backup.

## Flash it from the browser

1. Use this repository. On a free GitHub account it must be public for Pages.
2. In **Settings > Pages**, set **Source** to **GitHub Actions**.
3. Upload everything in this folder to the default branch (`main` or `master`), including the hidden `.github` folder (Cmd+Shift+. shows it in Finder).
4. Wait for the run in the **Actions** tab to turn green.
5. Open `https://crcirq32.github.io/CWatch/` in Chrome or Edge, plug in the board, and click **Connect and flash**.

If the board doesn't connect, unplug it, hold **BOOT** while plugging it back in, let go, and try again.

## Use Arduino IDE instead

1. Install the `esp32 by Espressif Systems` boards package, 3.3.10.
2. Install the libraries `lvgl` 9.4.0 and `GFX Library for Arduino` 1.6.9.
3. Copy `firmware/lv_conf.h` to `Documents/Arduino/libraries/`, beside the `lvgl` folder.
4. Open `firmware/pocket_panel/pocket_panel.ino` and set the Tools menu: ESP32S3 Dev Module, USB CDC On Boot enabled, 16MB flash, 16M Flash (3MB APP/9.9MB FATFS), OPI PSRAM.
5. Click **Upload**.

## Change it

| File | What it holds |
| --- | --- |
| `firmware/pocket_panel/ui.h` | Pages, colours, buttons |
| `firmware/pocket_panel/board.h` | Pins, touch, battery |
| `firmware/pocket_panel/pocket_panel.ino` | Startup, display and touch wiring to LVGL |
| `web/index.html` | The flasher page |

Every push to the default branch rebuilds the firmware and updates the flasher.
