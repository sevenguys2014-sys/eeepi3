#!/bin/sh
# One-command installer for running PebbleOS 2.0 natively on Raspberry Pi 3 A+
# (tested layout for Raspberry Pi OS Lite 64-bit / Bookworm).
set -e

if [ "$(id -u)" -ne 0 ]; then
  echo "Please run as root: sudo ./rpi/install-rpi.sh"
  exit 1
fi

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

echo "[1/5] Checking build & browser tools (gcc, curl)..."
if ! command -v gcc >/dev/null 2>&1 || ! command -v curl >/dev/null 2>&1; then
  apt-get update && apt-get install -y gcc libc6-dev curl
fi

echo "[2/5] Compiling PebbleOS 2.0 natively..."
chmod +x "$ROOT/build-rpi.sh"
"$ROOT/build-rpi.sh"

echo "[3/5] Installing binary & persistent storage..."
install -m 0755 "$ROOT/pebbleos-rpi" /usr/local/bin/pebbleos
mkdir -p /var/lib/pebbleos
if [ ! -f /var/lib/pebbleos/data.img ] && [ -f "$ROOT/data.img" ]; then
  cp "$ROOT/data.img" /var/lib/pebbleos/data.img
fi

echo "[4/5] Installing systemd service (pebbleos.service)..."
install -m 0644 "$ROOT/rpi/pebbleos.service" /etc/systemd/system/pebbleos.service
systemctl daemon-reload
systemctl disable getty@tty1.service 2>/dev/null || true
systemctl enable pebbleos.service

echo "[5/5] Done!"
echo "PebbleOS 2.0 will launch natively on HDMI/DSI on the next reboot."
echo "Start right now with:  sudo systemctl start pebbleos"
