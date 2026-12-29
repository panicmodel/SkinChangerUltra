import struct, os
APP = r"C:\Users\azr\Downloads\SkinChangerSource\_unpacked\app\application.bin"
d = open(APP, "rb").read()
secs = [("text",0x1000,0x400,0xbc751),("rdata",0xbe000,0xbcc00,0xd50556),
        ("data",0xe0f000,0xe0d200,0x4bb820),("pdata",0x12cb000,0x128c400,0x7db8),
        ("UFw8P",0x12d3000,0x1294200,0x205f20),("7MC9u",0x14d9000,0x149a200,0xc79b),
        ("i",0x14e6000,0x14a6a00,0xb048d0),("rsrc",0x1feb000,0x1fab400,0x1e8),
        ("reloc",0x1fec000,0x1fab600,0x1000)]
def va2off(v):
    v &= 0xffffffff
    for n, va, ro, vsz in secs:
        if va <= v < va + vsz: return ro + (v - va)
    return None
def s(va, n=64):
    o = va2off(va)
    if o is None: return None
    e = d.find(b"\0", o)
    if e < 0 or e - o > n: return None
    return d[o:e].decode("utf-8", "replace")

print("%-3s %-8s %-14s %-14s" % ("i", "label", "upper", "codepoints"))
o = va2off(0x69cca0)
rows = []
for i in range(8):
    icon, label, upper, extra = struct.unpack_from("<QQQQ", d, o + i*0x20)
    ic = s(icon, 8); lb = s(label); up = s(upper)
    cps = " ".join("U+%04X" % ord(c) for c in (ic or ""))
    rows.append((i, lb, up, cps))
    print("%-3d %-8s %-14s %s" % (i, lb, up, cps))

import json
json.dump(rows, open(r"C:\Users\azr\Downloads\SkinChangerSource\_tools\tabs.json", "w"), indent=1)
