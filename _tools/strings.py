import re, os, sys, json

P = r"C:\Users\azr\Downloads\SkinChangerSource\_unpacked\app\application.bin"
data = open(P, "rb").read()
print("size", len(data))

# ASCII strings
out = []
pat = re.compile(rb"[ -~]{5,}")
for m in pat.finditer(data):
    out.append((m.start(), m.group().decode("ascii")))
print("ascii strings", len(out))

# UTF-16LE
pat16 = re.compile(rb"(?:[ -~]\x00){4,}")
w = []
for m in pat16.finditer(data):
    w.append((m.start(), m.group().decode("utf-16le")))
print("utf16 strings", len(w))

with open(r"C:\Users\azr\Downloads\SkinChangerSource\_tools\strings.txt", "w", encoding="utf-8") as f:
    for off, s in out:
        f.write(f"{off:08x}\t{s}\n")
with open(r"C:\Users\azr\Downloads\SkinChangerSource\_tools\strings_w.txt", "w", encoding="utf-8") as f:
    for off, s in w:
        f.write(f"{off:08x}\t{s}\n")
