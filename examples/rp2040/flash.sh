#!/bin/sh
# Flash build/main.uf2: ask the running firmware for BOOTSEL, wait for the
# RPI-RP2 volume, copy. Works on macOS and Linux.
set -e

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
UF2="$SCRIPT_DIR/build/main.uf2"

[ -f "$UF2" ] || { echo "missing $UF2; run ./build.sh" >&2; exit 1; }

find_mount() {
  for d in /Volumes/RPI-RP2 \
           "/media/$USER/RPI-RP2" \
           "/run/media/$USER/RPI-RP2" \
           /mnt/RPI-RP2; do
    [ -d "$d" ] && { printf '%s\n' "$d"; return 0; }
  done
  return 1
}

find_tty() {
  for t in /dev/cu.usbmodem* /dev/ttyACM*; do
    [ -e "$t" ] && { printf '%s\n' "$t"; return 0; }
  done
  return 1
}

MOUNT="$(find_mount || true)"

if [ -z "$MOUNT" ]; then
  TTY="$(find_tty || true)"
  [ -n "$TTY" ] || { echo "no RPI-RP2 mount and no serial tty" >&2; exit 1; }
  echo "sending AT+BOOTSEL to $TTY"
  exec 3<>"$TTY" || { echo "cannot open $TTY" >&2; exit 1; }
  printf 'AT+BOOTSEL\r\n' >&3 || true
  exec 3>&-
  for i in $(seq 1 30); do
    MOUNT="$(find_mount || true)"
    [ -n "$MOUNT" ] && break
    sleep 1
  done
fi

[ -n "$MOUNT" ] || { echo "RPI-RP2 not mounted" >&2; exit 1; }

if [ "$(uname -s)" = Darwin ]; then
  COPYFILE_DISABLE=1 cp -X "$UF2" "$MOUNT/main.uf2"
else
  cp "$UF2" "$MOUNT/main.uf2"
  sync
fi
echo "flashed"
