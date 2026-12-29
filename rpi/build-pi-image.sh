#!/bin/sh
# Builds a REAL bootable Raspberry Pi 3 A+ .img file on Ubuntu/Debian/WSL2 (or GitHub Actions)
# by injecting the ARM64 PebbleOS 2.0 binary & systemd service into official Raspberry Pi OS Lite (64-bit).
#
# Usage:
#   sudo ./rpi/build-pi-image.sh [path-to-arm64-binary] [output.img]
set -e

if [ "$(id -u)" -ne 0 ]; then
  echo "Please run as root: sudo $0 [arm64-bin] [output.img]"
  exit 1
fi

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="${1:-$ROOT/pebbleos-rpi-arm64}"
OUT="${2:-$ROOT/pebbleos-rpi3aplus.img}"

if [ ! -f "$BIN" ]; then
  echo "ARM64 binary not found at $BIN. Cross-compiling with aarch64-linux-gnu-gcc..."
  aarch64-linux-gnu-gcc -O2 -s -Wall -Wno-misleading-indentation -I"$ROOT/src" \
    "$ROOT/src/shell.c" "$ROOT/src/gfx.c" "$ROOT/src/art.c" "$ROOT/src/apps.c" "$ROOT/src/apps_extra.c" \
    -lm -o "$BIN"
fi

WORKDIR="$(mktemp -d)"
cleanup() {
  set +e
  mountpoint -q "$WORKDIR/mnt/boot" && umount "$WORKDIR/mnt/boot"
  mountpoint -q "$WORKDIR/mnt" && umount "$WORKDIR/mnt"
  [ -n "$LOOP" ] && losetup -d "$LOOP" 2>/dev/null || true
  rm -rf "$WORKDIR"
}
trap cleanup EXIT

echo "[1/5] Downloading official Raspberry Pi OS Lite (64-bit)..."
RPI_URL="https://downloads.raspberrypi.com/raspios_lite_arm64_latest"
curl -fL "$RPI_URL" -o "$WORKDIR/raspios.img.xz"

echo "[2/5] Extracting image..."
unxz -c "$WORKDIR/raspios.img.xz" > "$OUT"

echo "[3/5] Mounting root and boot partitions..."
LOOP="$(losetup --find --show --partscan "$OUT")"
sleep 1
mkdir -p "$WORKDIR/mnt"
mount "${LOOP}p2" "$WORKDIR/mnt"
mkdir -p "$WORKDIR/mnt/boot/firmware"
if [ -b "${LOOP}p1" ]; then
  mount "${LOOP}p1" "$WORKDIR/mnt/boot/firmware"
fi

echo "[4/5] Installing PebbleOS 2.0 + auto-start service..."
install -m 0755 "$BIN" "$WORKDIR/mnt/usr/local/bin/pebbleos"
mkdir -p "$WORKDIR/mnt/var/lib/pebbleos"
if [ -f "$ROOT/data.img" ]; then
  cp "$ROOT/data.img" "$WORKDIR/mnt/var/lib/pebbleos/data.img"
fi
install -m 0644 "$ROOT/rpi/pebbleos.service" "$WORKDIR/mnt/etc/systemd/system/pebbleos.service"
mkdir -p "$WORKDIR/mnt/etc/systemd/system/multi-user.target.wants"
ln -sf /etc/systemd/system/pebbleos.service "$WORKDIR/mnt/etc/systemd/system/multi-user.target.wants/pebbleos.service"
rm -f "$WORKDIR/mnt/etc/systemd/system/getty.target.wants/getty@tty1.service"

if [ -f "$WORKDIR/mnt/boot/firmware/config.txt" ]; then
  printf "\n# PebbleOS 2.0 Raspberry Pi 3 A+\n" >> "$WORKDIR/mnt/boot/firmware/config.txt"
  cat "$ROOT/rpi/config.txt.snippet" >> "$WORKDIR/mnt/boot/firmware/config.txt"
fi

echo "[5/5] Unmounting & finishing..."
sync
echo "SUCCESS: Bootable image created at $OUT"
echo "Open Raspberry Pi Imager -> Choose OS -> Use custom -> select $OUT"
