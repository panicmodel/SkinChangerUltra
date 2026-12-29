import struct, os

P = r"C:\Users\azr\Downloads\SkinChangerSource\_unpacked\app\application.bin"
OUT = r"C:\Users\azr\Downloads\SkinChangerSource\_unpacked\app"
d = open(P, "rb").read()
off = 0xe1a760
size = 0x468200
blob = d[off:off+size]
p = os.path.join(OUT, "driver_embedded.sys")
open(p, "wb").write(blob)
print("wrote", p, len(blob))

# check tail beyond mapped size
print("tail after image:", d[off+size:off+size+64].hex(" "))

# INIT section content
init_off = off + 0xa400
init = d[init_off:init_off+0x1000]
print("INIT head:", init[:64].hex(" "))
