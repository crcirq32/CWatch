#!/bin/bash
# CWatch helper for macOS and the Waveshare ESP32-S3-Touch-AMOLED-1.8.
#
#   bash cwatch.sh check            Does this Mac see the board? (changes nothing)
#   bash cwatch.sh watch            Unplug/plug test, to find a bad cable or port
#   bash cwatch.sh extract          Copy everything off the board and split it into parts
#   bash cwatch.sh split FILE.bin   Split a backup you already have
#   bash cwatch.sh flash [FILE]     Install Pocket Panel, or FILE if you give one
#   bash cwatch.sh restore FILE     Put a full backup back on the board
#
# extract, flash and restore install Espressif's esptool into ~/.cwatch/venv the first time.
set -u

DEV="${CWATCH_DEV:-/dev}"
HOME_DIR="$HOME/.cwatch"
BACKUPS="$HOME/CWatch-backups"
FIRMWARE_URL="https://crcirq32.github.io/CWatch/firmware.bin"
PY="$HOME_DIR/venv/bin/python"

say()  { printf '%s\n' "$*"; }
fail() { printf '\n%s\n' "$*" >&2; exit 1; }

# Espressif's USB vendor ID, 0x303A, is 12346 in ioreg's decimal output.
usb_dump()    { ioreg -r -c IOUSBHostDevice -w0 -l 2>/dev/null; }
usb_names()   { usb_dump | sed -n 's/.*+-o \(.*\)  <class IOUSBHostDevice.*/\1/p' | sort -u; }
board_on_usb(){ usb_dump | grep -q '"idVendor" = 12346'; }
ports()       { ls "$DEV" 2>/dev/null | grep '^cu\.usbmodem' | sed "s|^|$DEV/|"; }

download_mode_help() {
  say "Put the board in download mode:"
  say "  1. Unplug the USB cable."
  say "  2. Hold PWR for at least 7 seconds, so the board is fully off. With a battery"
  say "     fitted, unplugging the cable does not turn it off."
  say "  3. Hold BOOT, and keep holding it."
  say "  4. Plug the cable into the Mac. If a battery is fitted, also press PWR once."
  say "  5. Count to three, then let go of BOOT. The screen stays dark. That is normal."
}

check() {
  local found_usb=no found_ports names
  board_on_usb && found_usb=yes
  found_ports="$(ports)"
  names="$(usb_names)"

  say "USB devices this Mac sees:"
  if [ -n "$names" ]; then say "$names" | sed 's/^/  /'; else say "  none"; fi
  say ""
  say "Board on USB (Espressif, 303a):  $found_usb"
  say "Serial port:                     ${found_ports:-none}"
  say ""

  if [ "$found_usb" = yes ] && [ -n "$found_ports" ]; then
    say "RESULT: the Mac sees the board. Next: bash cwatch.sh extract"
    if command -v lsof >/dev/null 2>&1; then
      local users
      users="$(say "$found_ports" | while IFS= read -r p; do lsof "$p" 2>/dev/null | awk 'NR>1{print "  "$1" (process "$2")"}'; done | sort -u)"
      [ -n "$users" ] && { say "These programs are using the port. Quit them first:"; say "$users"; }
    fi
    return 0
  fi
  if [ "$found_usb" = yes ]; then
    say "RESULT: the board is on USB, but its software offers no serial port."
    download_mode_help
    return 2
  fi
  if [ -n "$found_ports" ]; then
    say "RESULT: there is a serial port, but it does not belong to an Espressif chip."
    say "Unplug other USB devices and run this again."
    return 3
  fi
  say "RESULT: the Mac does not see the board at all. The usual causes, in order:"
  say "  1. A charge-only cable. The board lights up, but no data gets through."
  say "  2. A hub or adapter. Plug straight into the Mac."
  say "  3. An unanswered \"Allow accessory to connect?\" prompt. Unlock the Mac and look."
  say "  4. Software on the board that keeps USB off. Download mode gets past that."
  say ""
  download_mode_help
  say ""
  say "Then run: bash cwatch.sh watch"
  return 1
}

watch_usb() {
  local before after new i
  say "Unplug the board, then press Return."
  read -r _
  sleep 1
  before="$(usb_names)"
  say "Now plug it in. Watching for 60 seconds..."
  i=0
  while [ "$i" -lt "${CWATCH_WAIT:-60}" ]; do
    after="$(usb_names)"
    new="$(comm -13 <(say "$before") <(say "$after"))"
    if [ -n "$new" ]; then
      say "Something new appeared:"
      say "$new" | sed 's/^/  /'
      sleep 2
      say ""
      check
      return
    fi
    sleep 1
    i=$((i + 1))
  done
  say ""
  say "Nothing appeared, so no data is reaching the Mac through this cable and port."
  say "Try a cable that you know carries data (one that copies photos from a phone, say),"
  say "then the other USB port. If two good cables fail, try download mode:"
  say ""
  download_mode_help
  return 1
}

need_python() {
  python3 -c 'import venv' >/dev/null 2>&1 ||
    fail "Python 3 is missing. Run: xcode-select --install   then try again."
}

need_esptool() {
  need_python
  if ! "$PY" -c 'import esptool' >/dev/null 2>&1; then
    say "Installing esptool into $HOME_DIR/venv (first time only)..."
    mkdir -p "$HOME_DIR"
    python3 -m venv "$HOME_DIR/venv" && "$PY" -m pip install --quiet 'esptool>=4.8,<6' ||
      fail "esptool could not be installed. Check your internet connection and try again."
  fi
  # Version 5 renamed read_flash to read-flash, and so on.
  case "$("$PY" -c 'import esptool; print(esptool.__version__)')" in
    4.*) READ=read_flash;  WRITE=write_flash ;;
    *)   READ=read-flash;  WRITE=write-flash ;;
  esac
}

need_port() {
  PORT="$(ports | head -n 1)"
  if [ -z "$PORT" ]; then check; exit 1; fi
  board_on_usb || { check; exit 1; }
  if [ "$(ports | wc -l | tr -d ' ')" -gt 1 ]; then
    fail "More than one USB serial device is connected. Leave only the board plugged in."
  fi
}

no_answer() {
  say ""
  say "The board did not answer. Nothing more was done."
  download_mode_help
  exit 1
}

split_file() {
  need_python
  python3 - "$1" "$2" <<'PYEOF'
import struct, sys, time, zipfile
from pathlib import Path

src, out = Path(sys.argv[1]), Path(sys.argv[2])
d = src.read_bytes()
parts = []
for o in range(0x8000, 0x8C00, 32):
    if d[o:o + 2] != b"\xaa\x50":
        break
    kind, sub, at, size = struct.unpack("<BBII", d[o + 2:o + 12])
    name = d[o + 12:o + 28].split(b"\0")[0].decode("ascii", "replace")
    parts.append((name, kind, sub, at, size))
if not parts:
    sys.exit("No partition list found, so there is nothing to split. The .bin itself is unchanged.\n"
             "The flash may be encrypted, or this may not be a full backup.")

def text(b):
    return b.split(b"\0")[0].decode("ascii", "replace")

def describe(kind, at, size):
    line = f"{size / 1048576:.2f} MB"
    if kind != 0:
        return line
    a = d[at + 32:at + 288]
    if a[:4] != b"\x32\x54\xcd\xab":
        return line + ", empty app slot"
    return f'{line}, app "{text(a[48:80])}" {text(a[16:48])}, built {text(a[96:112])}'

folder = out / "parts"
folder.mkdir(parents=True, exist_ok=True)
rows = [("bootloader", 0, 0x8000, "starts the chip"), ("partition-table", 0x8000, 0x1000, "list of what is where")]
rows += [(n, at, size, describe(k, at, size)) for n, k, s, at, size in parts]
# Saved settings, keys and crash dumps can hold passwords.
private = {n for n, k, s, at, size in parts if k == 1 and s in (2, 3, 4)}
lines = []
for i, (name, at, size, note) in enumerate(rows):
    safe = "".join(c if c.isalnum() or c in "._-" else "_" for c in name) or "part"
    mark = "-PRIVATE" if name in private else ""
    (folder / f"{i:02d}-{safe}{mark}.bin").write_bytes(d[at:at + size])
    lines.append(f"{name:<16} 0x{at:06x}  {note}")
found = "found" if b"xiaozhi" in d.lower() else "name not found"
listing = "\n".join(lines + ["", f"XiaoZhi chatbot: {found}", ""])
(out / "contents.txt").write_text(listing)

clean = bytearray(d)
for n, k, s, at, size in parts:
    if n in private:
        end = min(at + size, len(clean))
        clean[at:end] = b"\xff" * (end - at)
with zipfile.ZipFile(out / "OldDeviceBackUp.zip", "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("OldDeviceBackUp.bin", bytes(clean))
    z.writestr("contents.txt", "Saved settings, keys and crash dumps are blanked in this copy.\n\n" + listing)
print(listing)
PYEOF
}

extract() {
  need_port
  need_esptool
  local dir="$BACKUPS/$(date +%Y%m%d-%H%M%S)"
  mkdir -p "$dir" && chmod 700 "$BACKUPS" "$dir"
  local file="$dir/board-full-backup-PRIVATE.bin"
  say "Reading all 16 MB from $PORT. This takes several minutes. Leave the cable alone."
  "$PY" -m esptool --chip esp32s3 --port "$PORT" "$READ" 0x0 0x1000000 "$file" || no_answer
  [ "$(wc -c < "$file" | tr -d ' ')" = 16777216 ] || fail "The backup is incomplete. Run extract again."
  say ""
  split_file "$file" "$dir"
  say ""
  say "Saved in $dir"
  say "  board-full-backup-PRIVATE.bin  the whole board. Keep it private."
  say "  parts/                         each piece as its own file"
  say "  OldDeviceBackUp.zip            settings blanked, for the CWatch repo"
  command -v open >/dev/null 2>&1 && open "$dir"
  return 0
}

write_board() {  # file
  [ -f "$1" ] || fail "File not found: $1"
  [ "$(head -c 1 "$1" | od -An -tx1 | tr -d ' ')" = e9 ] ||
    fail "$1 is not ESP32 firmware. Use a .bin file, not a .zip or .ino."
  # An app on its own has this marker at byte 32 and must not go to address 0.
  [ "$(head -c 36 "$1" | tail -c 4 | od -An -tx1 | tr -d ' \n')" != 3254cdab ] ||
    fail "$1 is only the app part. Use the file ending in merged.bin."
  "$PY" -m esptool --chip esp32s3 --port "$PORT" "$WRITE" 0x0 "$1" || no_answer
  say ""
  say "Done. If the screen stays dark, unplug the board, hold PWR for 7 seconds, then plug it in."
}

flash() {
  need_port
  need_esptool
  local file="${1:-}" answer
  if [ -z "$file" ]; then
    file="$HOME_DIR/pocket-panel.bin"
    say "Downloading Pocket Panel..."
    curl -fsSL "$FIRMWARE_URL" -o "$file" || fail "Could not download $FIRMWARE_URL"
  fi
  if ls "$BACKUPS"/*/board-full-backup-PRIVATE.bin >/dev/null 2>&1; then
    say "You have a full backup in $BACKUPS."
  else
    say "WARNING: no backup found in $BACKUPS. The AI chatbot will be lost."
    say "To save it first, stop here and run: bash cwatch.sh extract"
  fi
  printf 'This replaces the software on the board. Type FLASH to go on: '
  read -r answer
  [ "$answer" = FLASH ] || fail "Stopped. Nothing was changed."
  write_board "$file"
}

restore() {
  [ -n "${1:-}" ] || fail "Say which backup: bash cwatch.sh restore FILE.bin"
  need_port
  need_esptool
  local answer
  printf 'This puts %s back on the board, replacing what is there now. Type RESTORE to go on: ' "$1"
  read -r answer
  [ "$answer" = RESTORE ] || fail "Stopped. Nothing was changed."
  write_board "$1"
}

case "${1:-}" in
  check)   check ;;
  watch)   watch_usb ;;
  extract) extract ;;
  split)   [ -f "${2:-}" ] || fail "Say which file: bash cwatch.sh split FILE.bin"
           split_file "$2" "$(dirname "$2")/$(basename "$2" .bin)-extracted" &&
           say "Saved in $(dirname "$2")/$(basename "$2" .bin)-extracted" ;;
  flash)   flash "${2:-}" ;;
  restore) restore "${2:-}" ;;
  *)       sed -n '2,12s/^# \{0,1\}//p' "$0" ;;
esac
