import struct
P = r"C:\Users\azr\Downloads\SkinChangerSource\_unpacked\app\application.bin"
d = open(P, "rb").read()
# find qword references to the device name VA 0x140e25060
target = 0x140e25060
pat = struct.pack("<Q", target)
for m in range(len(d)):
    pass
idx = -1
hits = []
while True:
    idx = d.find(pat, idx+1)
    if idx < 0: break
    hits.append(idx)
print("refs to device name:", [hex(h) for h in hits])
for h in hits[:20]:
    print(hex(h), d[h-40:h+20].hex(" "))
