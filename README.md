# CWatch

A voice assistant watch on the Waveshare ESP32-S3-Touch-AMOLED-1.8, with a web page that installs it. Written for V1 (SH8601/FT3168) and V2 (CO5300/CST820) boards.

**First install:** open <https://crcirq32.github.io/CWatch/> in Chrome or Edge and flash over USB.

**Updates:** the watch checks that site twice a day over Wi-Fi. When a white dot shows on Settings, open Settings > Update and tap Install.

| App | What it does |
| --- | --- |
| Ask AI | Speak or type a question and read the answer, from an open model. Can also send requests to change the watch itself. |
| Clock | Clock, alarm, timer and stopwatch |
| Wi-Fi check | Signal, security, channel, router, internet, DNS, login pages and copycat networks, for the network you joined |
| Steps | The day's step count and distance, from the motion sensor |
| Phone mirror | View and control the watch from a phone on the same Wi-Fi (Settings → Developer) |
| Reader | Reads .txt files from the SD card and can read them aloud; upload files over a 192.168.8.8 hotspot |
| Files | Browse the SD card and preview text files |
| Settings | Brightness, saturation, black and white, Wi-Fi, Bluetooth, updates |
| Settings > Developer | Live Wi-Fi signal graph, and a port scanner for devices on your own network, and packet capture to an SD card. The AI can explain scan results. |
| Remote | Play, pause, skip and volume for a phone or Mac paired over Bluetooth |

The home screen is a grid of six round apps on a starfield: Ask AI, Clock, Wi-Fi check, Steps, Settings and Remote. The BOOT button asks a question from anywhere. The screen turns off after a minute; touch it to wake it.

## What it needs

- **Groq API key**, free from <https://console.groq.com/keys>. One key covers speech to text (Whisper) and answers (Qwen 3.8 27B, or gpt-oss-120b). The free plan has limits per minute and per day.
- **Optional: a microSD card** for packet captures. The watch checks it and can format it, which erases it.
- **Optional, to add features by voice:** a Claude Code scheduled task with an API trigger. The flasher page explains the steps. This part uses your Claude subscription.

Enter them under **Set up watch** on the flasher page. They go straight to the watch over USB and are stored in its flash, which is not encrypted: anyone who has the watch and a USB cable could read them. Recordings and questions go to Groq.

## Packet captures

Settings > Developer > Packet capture saves `.pcap` files in the card's `CWatch` folder. Open them in Wireshark.

- **This watch:** complete packets the watch sends and receives.
- **Network:** radio frames of the access point you joined. Data frames are cut to their headers, so the file shows which devices talk, when and how much, but not what they say.

A capture stops by itself after an hour or 200 MB. Capture only networks you own or have permission to test.

## Changing it

See [CLAUDE.md](CLAUDE.md) for the layout, rules and tests. Pushing to `main` builds the firmware and updates the flasher page.

To use Arduino IDE: install `esp32 by Espressif Systems` 3.3.10 and the libraries `lvgl` 9.4.0, `GFX Library for Arduino` 1.6.9 and `ArduinoJson` 7.4.2. Copy `firmware/lv_conf.h` into `Documents/Arduino/libraries/`, beside the `lvgl` folder. Open `firmware/pocket_panel/pocket_panel.ino` and choose ESP32S3 Dev Module, USB CDC On Boot enabled, 16MB flash, 16M Flash (3MB APP/9.9MB FATFS) and OPI PSRAM.

## Backups and connection problems

The flasher page can copy everything off a board before you flash it. Never commit a full backup: it can hold Wi-Fi passwords and keys.

If a Mac doesn't detect the board, run `curl -fsSLO https://crcirq32.github.io/CWatch/cwatch.sh` and then `bash cwatch.sh check`.
