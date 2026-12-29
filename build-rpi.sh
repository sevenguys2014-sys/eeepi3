#!/bin/sh
# Build PebbleOS 2.0 for native Raspberry Pi 3 A+ (ARM64 / ARMv7).
# Run directly on the Pi, or on a Linux PC with aarch64-linux-gnu-gcc installed.
set -e
cd "$(dirname "$0")"

ARCH=$(uname -m)
if [ -n "$CC" ]; then
  COMPILER="$CC"
elif [ "$ARCH" = "aarch64" ] || [ "$ARCH" = "armv7l" ] || [ "$ARCH" = "armhf" ]; then
  COMPILER="gcc"
elif command -v aarch64-linux-gnu-gcc >/dev/null 2>&1; then
  COMPILER="aarch64-linux-gnu-gcc"
else
  COMPILER="gcc"
  echo "Note: compiling for host arch ($ARCH). On a Raspberry Pi 3 A+, run this script directly on the Pi."
fi

echo "Building PebbleOS 2.0 with $COMPILER..."
"$COMPILER" -O2 -s -Wall -Wno-misleading-indentation -Isrc \
  src/shell.c src/gfx.c src/art.c src/apps.c src/apps_extra.c \
  -lm -o pebbleos-rpi

echo "Built ./pebbleos-rpi successfully!"
echo "Run directly on Pi OS Lite (no X11/Wayland needed):  sudo ./pebbleos-rpi"
echo "Or install auto-start on boot:                     sudo ./rpi/install-rpi.sh"
