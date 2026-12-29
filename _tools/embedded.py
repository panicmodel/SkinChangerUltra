import struct, re, os

P = r"C:\Users\azr\Downloads\SkinChangerSource\_unpacked\app\application.bin"
d = open(P, "rb").read()
secs = [("text",0x1000,0x400,0xbc751),("rdata",0xbe000,0xbcc00,0xd50556),
        ("data",0xe0f000,0xe0d200,0x4bb820),("pdata",0x12cb000,0x128c400,0x7db8),
        ("UFw8P",0x12d3000,0x1294200,0x205f20),("7MC9u",0x14d9000,0x149a200,0xc79b),
        ("i",0x14e6000,0x14a6a00,0xb048d0),("rsrc",0x1feb000,0x1fab400,0x1e8),
        ("reloc",0x1fec000,0x1fab600,0x1000)]

# find embedded PE images
print("=== embedded MZ/PE candidates ===")
for m in re.finditer(rb"MZ", d):
    off = m.start()
    if off + 0x40 > len(d): continue
    pe = struct.unpack_from("<I", d, off + 0x3c)[0]
    if pe > 0x400 or off + pe + 4 >= len(d): continue
    if d[off+pe:off+pe+4] != b"PE\0\0": continue
    mach = struct.unpack_from("<H", d, off+pe+4)[0]
    if mach not in (0x8664, 0x14c, 0xaa64): continue
    nsec = struct.unpack_from("<H", d, off+pe+6)[0]
    if nsec == 0 or nsec > 40: continue
    chars = struct.unpack_from("<H", d, off+pe+22)[0]
    # map to VA
    va = None
    for n,v,ro,vsz in secs:
        if ro <= off < ro+vsz: va = 0x140000000 + v + (off-ro)
    print(f"off={off:#x} fileva={va and hex(va)} mach={mach:#x} nsec={nsec} char={chars:#x}")

print()
print("=== section entropy / head bytes ===")
import math
for n,va,ro,vsz in secs:
    seg = d[ro:ro+min(vsz, 1<<20)]
    if not seg: continue
    cnt = [0]*256
    for b in seg: cnt[b]+=1
    ent = -sum((c/len(seg))*math.log2(c/len(seg)) for c in cnt if c)
    print(f"{n:10} ent={ent:.2f} head={seg[:16].hex()}")
