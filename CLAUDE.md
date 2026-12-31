# CWatch

Firmware for a Waveshare ESP32-S3-Touch-AMOLED-1.8 used as a watch, plus the web page that flashes it. The owner is not a programmer and often sends requests by voice from the watch, so allow for misheard words.

## Where things are

- `firmware/pocket_panel/ui.cpp`: every screen (LVGL 9.4, 368 x 448, rounded corners: keep 24 px clear at the sides)
- `firmware/pocket_panel/hw.h`: everything the screens may ask of the hardware. Screens include only this and LVGL.
- `hw_ask.cpp` microphone and AI (open models on Groq), `hw_wifi.cpp` Wi-Fi, time and Wi-Fi check, `hw_bluetooth.cpp` media remote, `hw_scan.cpp` port scanner, `hw_steps.cpp` step counter, `hw_mirror.cpp` the watch's web server (phone mirror; also serves the Reader upload pages), `hw_reader.cpp` Reader app (reads .txt from the SD card, read-aloud, the 192.168.8.8 upload hotspot) and the Files app (SD card browser), `hw_card.cpp` SD card and packet capture, `hw_update.cpp` updates over Wi-Fi, `web.cpp` HTTPS, `board.cpp` chips
- `tests/sim/sim.cpp`: runs the real screens on a computer with pretend hardware, checks behaviour and saves pictures
- `web/index.html`: flasher, backup and setup page, one file with no build step
- `tools/make_art.py`: draws the galactic home background (`bg_home.c`) and the round home icons (`icon_*.c`) as LVGL images. Re-run it (needs Pillow) and commit the generated `.c` files if you change the art.
- Home is a horizontal pager: page 1 has six round tiles, page 2 has Reader, Music and Files, with page dots. `font_icons` is still used elsewhere (back arrows, clock tabs, remote).
- The SD card must be FAT32 (cards 64 GB and up ship as exFAT and will not mount).

## Rules

- LVGL is used only from the main loop. Other tasks pass data through the functions in `hw.h`, which must return quickly.
- No secrets in the repository: it is public. Keys live in the watch's flash and arrive over USB.
- The watch never sends a feature request without the person pressing Send, and never retries one.
- The Wi-Fi check and the port scanner look only at the network the watch has joined. The scanner makes ordinary connections to one device at a time and sends no data. Keep it a tool for people checking their own devices.
- Packet capture stores complete packets only for the watch's own traffic. For the rest of the joined network it stores frame headers, never content or password handshakes. It never listens to other networks.
- Never format the SD card without the person confirming on the watch.
- When you add a function to `hw.h`, add a pretend version to `sim.cpp`, and visit any new screen there.
- Text on the watch: short, plain, sentence case. `font_text` has Greek and maths; the Montserrat fonts are ASCII only.
- The app partition is 3 MB. Check the size that the compile step prints.

## Testing

Screens (LVGL 9.4.0 source from github.com/lvgl/lvgl):

    cmake -S tests/sim -B /tmp/sim -DLVGL_DIR=/path/to/lvgl && cmake --build /tmp/sim -j4
    mkdir -p shots && ASAN_OPTIONS=detect_leaks=0 /tmp/sim/sim

Look at the pictures in `shots/`. The ESP32 compiler may not be available where you work: push a `claude/` branch and GitHub Actions compiles it. Wait for that to pass before you say the change works, and say that it has not been tried on the watch.

Work on a `claude/` branch and open a pull request. Merging to `main` publishes the build to the flasher page, and every watch offers to install it over Wi-Fi. A broken update path would strand watches on the cable, so take extra care with `hw_update.cpp`, `web.cpp`, `hw_wifi.cpp` and the partition scheme.
