import struct, os, json, hashlib

P = r"C:\Users\azr\Downloads\SkinChangerSource\2d21c8dcba63480db0bf37aea91bc568.exe"
size = os.path.getsize(P)
f = open(P, "rb")
f.seek(size - 64)
tr = f.read(64)
idx_off = struct.unpack_from("<Q", tr, 8)[0]
f.seek(idx_off)
idx = f.read(size - 64 - idx_off)
print("index region bytes", len(idx), hex(idx_off))

pos = 12
entries = []
while pos + 2 <= len(idx):
    nlen = struct.unpack_from("<H", idx, pos)[0]
    if nlen == 0 or nlen > 300 or pos + 2 + 8 + 32 + nlen > len(idx):
        print("stop at", hex(pos), "nlen", nlen, idx[pos:pos+16].hex(" "))
        break
    fsz = struct.unpack_from("<Q", idx, pos + 2)[0]
    sha = idx[pos + 10:pos + 42]
    name = idx[pos + 42:pos + 42 + nlen].decode("utf-8", "replace")
    entries.append({"name": name, "size": fsz, "sha": sha.hex()})
    pos += 42 + nlen

print("entries", len(entries), "table bytes", hex(pos))
tot = sum(e["size"] for e in entries)
print("blob region:", len(idx) - pos, "sum sizes:", tot, "delta:", len(idx) - pos - tot)

# gap between end of table and start of blobs
blob_off = idx_off + pos
print("blob start abs", hex(blob_off), "gap bytes", len(idx) - pos - tot)

for e in entries:
    print(f"{e['size']:>12,}  {e['sha'][:16]}  {e['name']}")

json.dump({"idx_off": idx_off, "table_bytes": pos, "entries": entries},
          open(r"C:\Users\azr\Downloads\SkinChangerSource\_tools\index.json", "w"), indent=1)
