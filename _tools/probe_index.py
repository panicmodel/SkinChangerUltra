import struct, sys, io

P = r"C:\Users\azr\Downloads\SkinChangerSource\2d21c8dcba63480db0bf37aea91bc568.exe"
idx_off = 0x1A4600
f = open(P, "rb")
f.seek(idx_off)
head = f.read(64)
print("magic", head[:8])
print("u32@8 ", struct.unpack_from("<I", head, 8)[0])
print("u32@12", struct.unpack_from("<I", head, 12)[0])
print("u64@16", hex(struct.unpack_from("<Q", head, 16)[0]))
print("u64@24", hex(struct.unpack_from("<Q", head, 24)[0]))
print("hex:", head.hex(" "))

# locate first ASCII path
f.seek(idx_off)
buf = f.read(0x2000)
i = buf.find(b"app/application.bin")
print("first path at rel", hex(i))
print("bytes before path:", buf[:i].hex(" "))

# try: entries start right after header; assume u32 len prefix for name
