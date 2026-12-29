P = r"C:\Users\azr\Downloads\SkinChangerSource\_unpacked\app\application.bin"
d = open(P, "rb").read()
for a,b in [(0xd589f0,0xd58aa0),(0xd5a7f0,0xd5a830),(0xd5b980,0xd5b9f0)]:
    seg = d[a:b]
    print(hex(a))
    print(seg.hex(" "))
    print("".join(chr(c) if 32<=c<127 else "." for c in seg))
    print()
