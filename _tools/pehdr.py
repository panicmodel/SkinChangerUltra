import struct, os

P = r"C:\Users\azr\Downloads\SkinChangerSource\_unpacked\app\application.bin"
d = open(P, "rb").read()
pe = struct.unpack_from("<I", d, 0x3c)[0]
print("machine %04x" % struct.unpack_from("<H", d, pe+4)[0])
chars = struct.unpack_from("<H", d, pe+22)[0]
print("characteristics %04x  DLL=%s" % (chars, bool(chars & 0x2000)))
magic = struct.unpack_from("<H", d, pe+24)[0]
imgbase = struct.unpack_from("<Q", d, pe+24+24)[0]
ep = struct.unpack_from("<I", d, pe+24+16)[0]
print("magic %x imagebase %x entry %x" % (magic, imgbase, ep))
nd = struct.unpack_from("<I", d, pe+24+108)[0]
print("dllchar %x" % nd)

# section table
nsec = struct.unpack_from("<H", d, pe+6)[0]
opt = struct.unpack_from("<H", d, pe+20)[0]
so = pe+24+opt
secs = []
for i in range(nsec):
    o = so + i*40
    name = d[o:o+8].rstrip(b"\0").decode("latin-1")
    vsz, va, rsz, ro = struct.unpack_from("<IIII", d, o+8)
    secs.append((name, va, vsz, ro, rsz))
    print(f"{name:10} va={va:08x} vsz={vsz:08x} raw={ro:08x} rsz={rsz:08x}")

def off2va(off):
    for name, va, vsz, ro, rsz in secs:
        if ro <= off < ro + rsz:
            return va + (off - ro)
    return None

def va2off(v):
    for name, va, vsz, ro, rsz in secs:
        if va <= v < va + vsz:
            return ro + (v - va)
    return None

# resource directory
rd = pe+24+112
rva, size = struct.unpack_from("<II", d, rd)
print("rsrc rva %x size %x" % (rva, size))
if rva:
    base = va2off(rva)
    for i in range(0, min(size, 512), 8):
        pass
    print("rsrc head:", d[base:base+64].hex(" "))
