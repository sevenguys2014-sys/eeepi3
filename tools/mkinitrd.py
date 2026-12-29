# Minimal "newc" cpio writer + gzip, including /dev/console (no root needed).
import sys, os, gzip
root, out = sys.argv[1], sys.argv[2]
buf = bytearray(); ino = [1]
def add(name, mode, data=b"", rmaj=0, rmin=0):
    n = name.encode() + b"\0"
    f = [ino[0], mode, 0, 0, 1, 0, len(data), 0, 0, rmaj, rmin, len(n), 0]; ino[0] += 1
    buf.extend(b"070701" + b"".join(b"%08X" % v for v in f) + n)
    while len(buf) % 4: buf.append(0)
    buf.extend(data)
    while len(buf) % 4: buf.append(0)
add("dev", 0o040755); add("dev/console", 0o020600, rmaj=5, rmin=1)
add("lib", 0o040755)
add("init", 0o100755, open(root + "/init", "rb").read())
for f in sorted(os.listdir(root + "/lib")): add("lib/" + f, 0o100644, open(root + "/lib/" + f, "rb").read())
add("TRAILER!!!", 0)
open(out, "wb").write(gzip.compress(bytes(buf), 9, mtime=0))
