import struct, re, os
P = r"C:\Users\azr\Downloads\SkinChangerSource\_unpacked\app\application.bin"
d = open(P, "rb").read()
# OTF / TTC / woff
for magic, lbl in [(b"OTTO", "OTF"), (b"ttcf", "TTC"), (b"wOFF", "WOFF"), (b"wOF2", "WOFF2"), (b"true","TTFtrue")]:
    for m in re.finditer(re.escape(magic), d):
        s = m.start()
        ctx = d[s:s+16]
        # sanity: version field
        print(lbl, hex(s), ctx.hex(" "))
print()
# Check for icon font by looking for glyph count near known offsets
# print full font table names of the 3 found
secs = [("text",0x1000,0x400,0xbc751),("rdata",0xbe000,0xbcc00,0xd50556),("data",0xe0f000,0xe0d200,0x4bb820)]
for s in (0xe0d370, 0xe11820, 0xe15cc0):
    n = struct.unpack_from(">H", d, s+4)[0]
    print(hex(s), "tables", n)
    for i in range(n):
        o = s+12+i*16
        tag = d[o:o+4].decode("latin-1")
        off, ln = struct.unpack_from(">II", d, o+8)
        print("   ", tag, hex(off), ln)
