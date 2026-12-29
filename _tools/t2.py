import struct
P = r"C:\Users\azr\Downloads\SkinChangerSource\_unpacked\app\application.bin"
d = open(P, "rb").read()
secs = [("text",0x1000,0x400,0xbc751),("rdata",0xbe000,0xbcc00,0xd50556),
        ("data",0xe0f000,0xe0d200,0x4bb820)]
def va2off(v):
    for n,va,ro,vsz in secs:
        if va <= v < va + vsz:
            return ro + (v - va)
    return None
print("test", hex(0xd4b498), va2off(0xd4b498))
o = va2off(0xd4b498)
print(d[o-8:o+40])
print(d[o:o+24].hex(" "))
