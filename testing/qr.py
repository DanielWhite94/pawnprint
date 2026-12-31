#!/usr/bin/env python3
"""Makes pawnprint.png from the engine, then reads it back and checks that it is the same. Needs segno, zxing-cpp and pillow."""
import os, segno, zxingcpp
from PIL import Image
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
data = open("pawnprint", "rb").read()
q = segno.make(data, error="l", mode="byte", boost_error=False, micro=False); q.save("pawnprint.png", scale=6, border=4)
back = bytes(zxingcpp.read_barcodes(Image.open("pawnprint.png").convert("L"))[0].bytes)
print("version", q.version, "with", len(data), "bytes, reads back", "the same" if back == data else "WRONG")
if back != data: raise SystemExit(1)
