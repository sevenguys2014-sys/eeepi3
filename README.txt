PebbleOS 2.0 - Lightweight Phone OS for QEMU & Native Raspberry Pi 3 A+
========================================================================

START (WINDOWS / QEMU)
  1. Install QEMU:   winget install --id SoftwareFreedomConservancy.QEMU --exact
  2. Unzip this folder anywhere you can write to.
  3. Double-click run.bat
  A window opens. The same screen is served over VNC at 127.0.0.1:5900.
  On smaller screens, run "run.bat small".

START (NATIVE RASPBERRY PI 3 A+)
  See rpi/README-RPI.md for full instructions, or on Raspberry Pi OS Lite 64-bit run:
    chmod +x build-rpi.sh rpi/install-rpi.sh
    sudo ./rpi/install-rpi.sh

WHAT'S NEW IN 2.0 (16 APPS TOTAL)
  Dock: Browser, Notes, Customize, Settings
  Grid: Calculator, Clock, Calendar, Photos, Files, Terminal, Tasks, SysMon,
        2048, Snake, Sketch, Convert

  - Customize Studio: 8 accent colors, 12 wallpapers, icon shapes (Squircle,
    Rounded, Circle, Sharp), corner style, frosted glass blur toggle, 3 lock
    screen styles, wallpaper dim, home greeting, clock seconds, status bar
    options, USB mouse cursor style, and Reset to Defaults.
  - Web Browser: Back/forward history, reload, home, persistent bookmarks,
    built-in offline pebble:// pages, real POSIX HTTP client, and automatic
    curl HTTPS fallback on Raspberry Pi / Linux.
  - File Manager, Interactive Terminal (built-ins + real /bin/sh on Pi),
    Tasks (persistent checklist), System Monitor (CPU, RAM, uptime, Pi CPU
    temperature), Sketch pad, Snake (high score saved), Unit Converter,
    and Calculator with history.

MOUSE & TOUCH
  Unlock ............ drag up on the lock screen (or press Enter)
  Control center .... drag down from the very top status bar
  Go home ........... drag up from the bottom bar (or click it, or press Esc)
  Scroll ............ drag or mouse wheel
  2048 / Snake ...... drag/swipe or use arrow keys (D-pad also in Snake)
  Photos ............ drag sideways to change picture

SAVING
  All settings, customization, notes, tasks, bookmarks, and game high scores
  are saved automatically (v1 data.img files migrate automatically to v2).
  In QEMU: data.img. On Raspberry Pi: /var/lib/pebbleos/data.img.
