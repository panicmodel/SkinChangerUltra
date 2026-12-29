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
def cstr(va):
    o = va2off(va & 0xffffffff)
    if o is None: return None
    e = d.find(b"\0", o)
    b = d[o:e]
    try: return b.decode("utf-8")
    except: return b.decode("latin-1")

print("=== tab table @0x14069cca0 (4 ptrs x 8) ===")
o = va2off(0x69cca0)
for i in range(8):
    p = o + i*0x20
    vals = struct.unpack_from("<QQQQ", d, p)
    print(i, [hex(v) if v else None for v in vals])
    print("   ", [cstr(v) if v else None for v in vals])
