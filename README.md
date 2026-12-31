# CWatch

A voice assistant watch on the Waveshare ESP32-S3-Touch-AMOLED-1.8, with a web page that installs it. Written for V1 (SH8601/FT3168) and V2 (CO5300/CST820) boards.

**First install:** open <https://crcirq32.github.io/CWatch/> in Chrome or Edge and flash over USB.

**Updates:** the watch checks that site twice a day over Wi-Fi. When a white dot shows on Settings, open Settings > Update and tap Install.

| App | What it does |
| --- | --- |
| Ask Claude | Speak or type a question and read the answer. Can also send requests to change the watch itself. |
| Clock | Clock, alarm, timer and stopwatch |
| Wi-Fi check | Signal, security, channel, router, internet, DNS, login pages and copycat networks, for the network you joined |
| Settings | Brightness, saturation, black and white, Wi-Fi, Bluetooth, updates |
| Settings > Developer | Live Wi-Fi signal graph, and a port scanner for devices on your own network. Claude can explain the results. |
| Remote | Play, pause, skip and volume for a phone or Mac paired over Bluetooth |

Swipe the home screen for the remote. The BOOT button asks Claude a question from anywhere. The screen turns off after a minute; touch it to wake it.

## What it needs

- **Claude API key** from <https://platform.claude.com>. API use is billed separately from a Claude subscription.
- **Deepgram API key** from <https://deepgram.com>, which turns speech into text. Without it you can still type.
- **Optional, to add features by voice:** a Claude Code scheduled task with an API trigger. The flasher page explains the steps. This part uses your Claude subscription.

Enter them under **Set up watch** on the flasher page. They go straight to the watch over USB and are stored in its flash, which is not encrypted: anyone who has the watch and a USB cable could read them. Recordings go to Deepgram and questions go to Anthropic.

## Changing it

See [CLAUDE.md](CLAUDE.md) for the layout, rules and tests. Pushing to `main` builds the firmware and updates the flasher page.

To use Arduino IDE: install `esp32 by Espressif Systems` 3.3.10 and the libraries `lvgl` 9.4.0, `GFX Library for Arduino` 1.6.9 and `ArduinoJson` 7.4.2. Copy `firmware/lv_conf.h` into `Documents/Arduino/libraries/`, beside the `lvgl` folder. Open `firmware/pocket_panel/pocket_panel.ino` and choose ESP32S3 Dev Module, USB CDC On Boot enabled, 16MB flash, 16M Flash (3MB APP/9.9MB FATFS) and OPI PSRAM.

## Backups and connection problems

The flasher page can copy everything off a board before you flash it. Never commit a full backup: it can hold Wi-Fi passwords and keys.

If a Mac doesn't detect the board, run `curl -fsSLO https://crcirq32.github.io/CWatch/cwatch.sh` and then `bash cwatch.sh check`.
