import struct

P = r"C:\Users\azr\Downloads\SkinChangerSource\_unpacked\app\application.bin"
d = open(P, "rb").read()
secs = [("text",0x1000,0x400,0xbc751),("rdata",0xbe000,0xbcc00,0xd50556),
        ("data",0xe0f000,0xe0d200,0x4bb820),("pdata",0x12cb000,0x128c400,0x7db8),
        ("UFw8P",0x12d3000,0x1294200,0x205f20),("7MC9u",0x14d9000,0x149a200,0xc79b),
        ("i",0x14e6000,0x14a6a00,0xb048d0),("rsrc",0x1feb000,0x1fab400,0x1e8),
        ("reloc",0x1fec000,0x1fab600,0x1000)]
def va2off(v):
    for n,va,ro,vsz in secs:
        if va <= v < va+vsz: return ro + (v-va)
    return None
def off2va(o):
    for n,va,ro,vsz in secs:
        if ro <= o < ro+vsz: return va + (o-ro)
    return None

for base, cnt in [(0xe1c480, 40), (0xe1c490, 8), (0xe1c4a0, 8), (0xe1c4c0, 8), (0xe1c4f0, 8)]:
    o = va2off(base)
    vals = struct.unpack_from("<%df" % cnt, d, o)
    print(hex(base), ["%.4g" % v for v in vals])

print()
o = va2off(0x69ccb0)
print("tab array at file", hex(o))
for i in range(10):
    p = struct.unpack_from("<Q", d, o + i*0x20)[0]
    extra = d[o+i*0x20+8 : o+i*0x20+0x20]
    if p:
        po = va2off(p & 0xffffffff)
        s = b""
        if po:
            e = d.find(b"\0", po)
            s = d[po:e]
        print(i, hex(p), s, "| pad", extra.hex())
    else:
        print(i, "NULL", "| pad", extra.hex())
