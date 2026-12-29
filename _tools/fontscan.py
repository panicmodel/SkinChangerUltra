import struct, re
P = r"C:\Users\azr\Downloads\SkinChangerSource\_unpacked\app\application.bin"
d = open(P, "rb").read()

# thorough TTF scan: version 0x00010000 or 'true'/'OTTO'
cands = []
for m in re.finditer(rb"\x00\x01\x00\x00", d):
    s = m.start()
    if s + 12 > len(d): continue
    n = struct.unpack_from(">H", d, s+4)[0]
    if not (5 <= n <= 60): continue
    if s + 12 + n*16 > len(d): continue
    tags = []
    ok = True
    mx = 0
    for i in range(n):
        o = s+12+i*16
        tag = d[o:o+4]
        if not all(32 <= c < 127 for c in tag): ok = False; break
        off, ln = struct.unpack_from(">II", d, o+8)
        tags.append((tag.decode(), off, ln))
        mx = max(mx, off+ln)
    if not ok or mx == 0 or s+mx > len(d): continue
    names = [t[0] for t in tags]
    if "head" not in names or "cmap" not in names or "glyf" not in names: continue
    cands.append((s, mx, names))
print("candidates:", len(cands))
for s, mx, names in cands:
    print(hex(s), mx, names)
    # find cmap and check for PUA glyphs
