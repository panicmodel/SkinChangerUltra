import struct, re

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

base = 0xd4b390
o = va2off(base)
seg = d[o:o+0x500]
for m in re.finditer(rb"[ -~\x80-\xff]{3,}", seg):
    t = m.group()
    try: t2 = t.decode("utf-8")
    except: t2 = t.decode("latin-1")
    print(hex(0x140000000+base+m.start()), repr(t2))
