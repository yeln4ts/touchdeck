"""Pack the icon fonts for the "icons" flash partition: b"TDIF", the two little-endian lengths, then
mdi.ttf (Material Design Icons) and simple-icons.ttf (Simple Icons brands)."""
import struct, sys
mdi, brands, out = sys.argv[1:4]
a, b = open(mdi, "rb").read(), open(brands, "rb").read()
open(out, "wb").write(b"TDIF" + struct.pack("<II", len(a), len(b)) + a + b)
