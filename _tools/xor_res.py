import struct, os, re

P = r"C:\Users\azr\Downloads\SkinChangerSource\2d21c8dcba63480db0bf37aea91bc568.exe"
f = open(P, "rb")
f.seek(0x323F00)
data = f.read(0x3000)
f.close()

out = bytearray(b ^ 0xA7 for b in data)
s = out.decode("latin-1")
# print readable runs
runs = re.findall(r"[ -~]{6,}", s)
for r in runs:
    print(repr(r))
