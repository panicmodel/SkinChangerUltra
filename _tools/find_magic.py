import struct, os

P = r"C:\Users\azr\Downloads\SkinChangerSource\2d21c8dcba63480db0bf37aea91bc568.exe"
size = os.path.getsize(P)
f = open(P, "rb")
# scan for magics
magics = [b"SCIDX001", b"SCBNDL01", b"SCIDX", b"SCBNDL"]
hits = {m: [] for m in magics}
f.seek(0)
prev = b""
CH = 1 << 24
pos = 0
while True:
    buf = f.read(CH)
    if not buf: break
    data = prev + buf
    for m in magics:
        s = 0
        while True:
            i = data.find(m, s)
            if i < 0: break
            hits[m].append(pos - len(prev) + i)
            s = i + 1
    prev = data[-16:]
    pos += len(buf)
for m, l in hits.items():
    print(m, [hex(x) for x in l[:20]], "count", len(l))
f.close()
