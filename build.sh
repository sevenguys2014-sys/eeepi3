#!/bin/sh
# Rebuild PebbleOS 2.0 initrd.img for QEMU x86-64.
# Uses system <drm/drm.h> if available, otherwise falls back to src/drm_min.h.
set -e
cd "$(dirname "$0")"
[ -f src/font_data.h ] || python3 tools/bake_font.py
rm -rf /tmp/pebble-root && mkdir -p /tmp/pebble-root/lib
gcc -O2 -static -s -Wall -Wno-misleading-indentation -Isrc \
  src/shell.c src/gfx.c src/art.c src/apps.c src/apps_extra.c \
  -lm -o /tmp/pebble-root/init
if [ -n "$MODDIR" ] && [ -d "$MODDIR" ]; then
  for m in virtio/virtio_dma_buf gpu/drm/virtio/virtio-gpu virtio/virtio_input; do
    zstd -dqc "$MODDIR/$m.ko.zst" > "/tmp/pebble-root/lib/$(basename "$m").ko"
  done
elif [ -d /tmp/pebble-ko ]; then
  cp /tmp/pebble-ko/*.ko /tmp/pebble-root/lib/
fi
python3 tools/mkinitrd.py /tmp/pebble-root boot/initrd.img
echo "Rebuilt boot/initrd.img successfully!"
