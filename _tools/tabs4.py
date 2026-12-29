import struct, re, os, shutil

SRC = r"C:\Users\azr\Downloads\SkinChangerSource"
APP = os.path.join(SRC, "_unpacked", "app", "application.bin")
DST = os.path.join(SRC, "SkinChangerRebuild")
os.makedirs(DST, exist_ok=True)
d = open(APP, "rb").read()

secs = [("text",0x1000,0x400,0xbc751),("rdata",0xbe000,0xbcc00,0xd50556),
        ("data",0xe0f000,0xe0d200,0x4bb820),("pdata",0x12cb000,0x128c400,0x7db8),
        ("UFw8P",0x12d3000,0x1294200,0x205f20),("7MC9u",0x14d9000,0x149a200,0xc79b),
        ("i",0x14e6000,0x14a6a00,0xb048d0),("rsrc",0x1feb000,0x1fab400,0x1e8),
        ("reloc",0x1fec000,0x1fab600,0x1000)]
def va2off(v):
    for n, va, ro, vsz in secs:
        if va <= v < va + vsz:
            return ro + (v - va)
    return None
def cstr(va, n=200):
    o = va2off(va)
    if o is None: return None
    e = d.find(b"\0", o)
    return d[o:e].decode("utf-8", "replace")

def glyph(va):
    s = cstr(va, 8)
    return s

print("=== 8 tabs from DAT_14069cca0 (stride 0x20) ===")
tabs = []
o = va2off(0x69cca0)
for i in range(8):
    icon, label, upper, extra = struct.unpack_from("<QQQQ", d, o + i*0x20)
    e = dict(i=i, icon_va=hex(icon), label_va=hex(label) if label else None,
             upper_va=hex(upper) if upper else None,
             icon=glyph(icon) if icon else None,
             label=cstr(label) if label else None,
             upper=cstr(upper) if upper else None)
    tabs.append(e)
    print(e)
