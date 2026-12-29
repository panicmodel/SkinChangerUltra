import struct, os

P = r"C:\Users\azr\Downloads\SkinChangerSource\_unpacked\app\application.bin"
d = open(P, "rb").read()
off = 0xe1a760
pe = struct.unpack_from("<I", d, off+0x3c)[0]
print("pe off rel", hex(pe))
nsec = struct.unpack_from("<H", d, off+pe+6)[0]
opt = struct.unpack_from("<H", d, off+pe+20)[0]
magic = struct.unpack_from("<H", d, off+pe+24)[0]
print("magic %x nsec %d opt %d" % (magic, nsec, opt))
chars = struct.unpack_from("<H", d, off+pe+22)[0]
print("characteristics %#x" % chars)
# subsystem, sizeOfImage
subsys = struct.unpack_from("<H", d, off+pe+24+68)[0]
img = struct.unpack_from("<I", d, off+pe+24+56)[0]
print("subsystem", subsys, "sizeofimage", hex(img))
so = off+pe+24+opt
mx = 0
for i in range(nsec):
    o = so + i*40
    nm = d[o:o+8].rstrip(b"\0").decode("latin-1")
    vsz, va, rsz, ro = struct.unpack_from("<IIII", d, o+8)
    print(f"  {nm:10} va={va:08x} vsz={vsz:08x} raw={ro:08x} rsz={rsz:08x}")
    mx = max(mx, ro+rsz)
print("total size needed", hex(mx))
print("imports? dll chars", struct.unpack_from("<I", d, off+pe+24+108)[0])
print("entry", hex(struct.unpack_from("<I", d, off+pe+24+16)[0]))
print("imagebase", hex(struct.unpack_from("<Q", d, off+pe+24+24)[0]))
