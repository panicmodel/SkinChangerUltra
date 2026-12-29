import struct, re, os

P = r"C:\Users\azr\Downloads\SkinChangerSource\_unpacked\app\application.bin"
OUT = r"C:\Users\azr\Downloads\SkinChangerSource\_unpacked\app\assets"
os.makedirs(OUT, exist_ok=True)
d = open(P, "rb").read()

# PNG scan
n = 0
for m in re.finditer(rb"\x89PNG\r\n\x1a\n", d):
    s = m.start()
    e = d.find(b"IEND", s)
    if e < 0: continue
    e += 8
    blob = d[s:e]
    if len(blob) < 100 or len(blob) > 8_000_000: continue
    n += 1
    p = os.path.join(OUT, f"png_{s:08x}_{len(blob)}.png")
    open(p, "wb").write(blob)
print("pngs:", n)

# TTF/OTF scan
for m in re.finditer(rb"\x00\x01\x00\x00\x00", d):
    s = m.start()
    ntables = struct.unpack_from(">H", d, s+4)[0]
    if ntables < 5 or ntables > 40: continue
    names = d[s+12:s+12+16*ntables]
    if b"head" not in names or b"cmap" not in names: continue
    # size guess: last table end
    mx = 0
    for i in range(ntables):
        o = s+12+i*16
        toff, tlen = struct.unpack_from(">II", d, o+8)
        mx = max(mx, toff+tlen)
    if mx <= 0 or s+mx > len(d): continue
    blob = d[s:s+mx]
    p = os.path.join(OUT, f"font_{s:08x}.ttf")
    open(p, "wb").write(blob)
    print("font", hex(s), mx)
