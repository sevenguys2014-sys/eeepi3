# Drives PebbleOS over VNC with a simulated mouse and saves screenshots.
import subprocess, time, sys, os
from vncdotool import api
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
out = sys.argv[1] if len(sys.argv) > 1 else "/tmp/shots"; os.makedirs(out, exist_ok=True)
def start():
    return subprocess.Popen(["qemu-system-x86_64", "-m", "512", "-smp", "2", "-accel", "tcg,thread=multi",
        "-kernel", root+"/boot/vmlinuz", "-initrd", root+"/boot/initrd.img",
        "-append", "console=ttyS0 quiet vt.global_cursor_default=0", "-vga", "none",
        "-device", "virtio-vga,xres=480,yres=960", "-device", "virtio-tablet-pci",
        "-drive", "file=/tmp/data.img,format=raw,if=virtio", "-rtc", "base=localtime",
        "-nic", "none", "-display", "none", "-vnc", "127.0.0.1:7", "-serial", "file:/tmp/serial.log"])
def connect():
    time.sleep(2); c = api.connect("127.0.0.1::5907", timeout=60); return c
class P:
    def __init__(s): s.c = connect()
    def shot(s, n): s.c.captureScreen(f"{out}/{n}.png")
    def move(s, x, y): s.c.mouseMove(x, y)
    def click(s, x, y, wait=1.0): s.c.mouseMove(x, y); time.sleep(.05); s.c.mouseDown(1); time.sleep(.12); s.c.mouseUp(1); time.sleep(wait)
    def drag(s, x0, y0, x1, y1, wait=1.2, steps=10, hold=None):
        s.c.mouseMove(x0, y0); time.sleep(.1); s.c.mouseDown(1); time.sleep(.1)
        for i in range(1, steps+1): s.c.mouseMove(x0+(x1-x0)*i//steps, y0+(y1-y0)*i//steps); time.sleep(.03)
        if hold: time.sleep(.4); s.shot(hold)
        s.c.mouseUp(1); time.sleep(wait)
    def home(s): s.drag(240, 948, 240, 700)
