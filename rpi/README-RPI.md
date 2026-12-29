# Running PebbleOS 2.0 Natively on Raspberry Pi 3 A+

PebbleOS 2.0 runs directly on the Linux DRM/KMS display (`vc4`) or `/dev/fb0` framebuffer with **no X11 or Wayland required**, keeping RAM usage minimal on the Raspberry Pi 3 A+ (512 MB RAM, Cortex-A53 ARMv8).

## What works natively on Pi 3 A+
- **Display**: Auto-detects `/dev/dri/card0`, `/dev/dri/card1`, or `/dev/fb0`, scales & centers the 480×960 shell onto any HDMI or DSI resolution (1080p, 720p, 800×480, etc.).
- **Input**: USB keyboards, USB relative mice (with customizable software cursor in Customize Studio!), and multi-touch DSI/HDMI touchscreens (`ABS_MT_POSITION_X/Y`).
- **Web Browser**: Real HTTP sockets + automatic `curl` fallback for modern HTTPS websites over built-in Wi-Fi (`wlan0`).
- **Terminal & Files**: Real `/bin/sh` command execution and live SD card filesystem browsing.
- **System Monitor**: Live CPU %, RAM %, uptime, and BCM2837 CPU temperature (`/sys/class/thermal/thermal_zone0/temp`).
- **Persistence**: Saves notes, tasks, bookmarks, high scores, and customization settings to `/var/lib/pebbleos/data.img` (or override via `PEBBLE_DATA`).

## Quick Setup (Raspberry Pi OS Lite 64-bit)
1. Flash **Raspberry Pi OS Lite (64-bit)** to a microSD card using Raspberry Pi Imager (configure Wi-Fi & SSH in the imager settings).
2. Boot the Pi 3 A+ and copy this `PebbleOS` folder to it (e.g., `/home/pi/PebbleOS`).
3. SSH in and run the one-command installer:
   ```bash
   cd ~/PebbleOS
   chmod +x rpi/install-rpi.sh build-rpi.sh
   sudo ./rpi/install-rpi.sh
   ```
4. *(Optional)* Append `rpi/config.txt.snippet` to `/boot/firmware/config.txt` if HDMI doesn't auto-detect.
5. Reboot (`sudo reboot`) or launch immediately (`sudo systemctl start pebbleos`).

## Exiting or Managing the Service
- In **Settings → Exit PebbleOS**, PebbleOS exits cleanly without forcing a poweroff when running under Pi OS.
- Stop or disable auto-start anytime via SSH:
  ```bash
  sudo systemctl stop pebbleos
  sudo systemctl disable pebbleos
  sudo systemctl enable --now getty@tty1
  ```
