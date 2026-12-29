@echo off
rem Starts PebbleOS in QEMU. A window opens, and the same screen is on VNC at 127.0.0.1:5900.
rem   run.bat        normal (works on every PC)
rem   run.bat fast   try Windows Hypervisor Platform acceleration first
rem   run.bat small  resizable window that scales the phone that starts small (for small screens)
setlocal
cd /d "%~dp0"

set "QEMU="
if exist "%ProgramFiles%\qemu\qemu-system-x86_64.exe" set "QEMU=%ProgramFiles%\qemu\qemu-system-x86_64.exe"
if not defined QEMU for /f "delims=" %%i in ('where qemu-system-x86_64.exe 2^>nul') do if not defined QEMU set "QEMU=%%i"
if not defined QEMU goto noqemu

if not exist data.img fsutil file createnew data.img 1048576 >nul

set "ACCEL=-accel tcg,thread=multi"
set "ZOOM=off"
if /i "%~1"=="small" set "ZOOM=on"
if /i "%~1"=="fast" set "ACCEL=-accel whpx,kernel-irqchip=off -accel tcg,thread=multi"

echo Starting PebbleOS...  (VNC: 127.0.0.1:5900)
"%QEMU%" -name PebbleOS -m 512 -smp 2 %ACCEL% ^
  -kernel boot\vmlinuz -initrd boot\initrd.img ^
  -append "console=ttyS0 quiet loglevel=3 vt.global_cursor_default=0" ^
  -vga none -device virtio-vga,xres=480,yres=960 ^
  -device virtio-tablet-pci ^
  -drive file=data.img,format=raw,if=virtio ^
  -rtc base=localtime -nic user,model=virtio-net-pci ^
  -display gtk,zoom-to-fit=%ZOOM%,show-menubar=off,show-cursor=on ^
  -vnc 127.0.0.1:0,to=9 ^
  -serial file:pebble.log
if errorlevel 1 (
  echo.
  echo QEMU stopped with an error. See the message above.
  pause
)
exit /b

:noqemu
echo QEMU was not found. Install it with:
echo.
echo     winget install --id SoftwareFreedomConservancy.QEMU --exact
echo.
echo then run this file again.
pause
exit /b 1
