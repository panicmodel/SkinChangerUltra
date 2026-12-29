import struct, os, json, hashlib

P = r"C:\Users\azr\Downloads\SkinChangerSource\2d21c8dcba63480db0bf37aea91bc568.exe"
OUT = r"C:\Users\azr\Downloads\SkinChangerSource\_unpacked"
size = os.path.getsize(P)
index = json.load(open(r"C:\Users\azr\Downloads\SkinChangerSource\_tools\index.json"))
idx_off = index["idx_off"]
table_bytes = index["table_bytes"]
blob_off = idx_off + table_bytes

f = open(P, "rb")
f.seek(blob_off)
cur = blob_off
manifest = []
for e in index["entries"]:
    name = e["name"].replace("\\", "/")
    dst = os.path.join(OUT, *name.split("/"))
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    remaining = e["size"]
    h = hashlib.sha256()
    with open(dst, "wb") as o:
        f.seek(cur)
        while remaining:
            chunk = f.read(min(1 << 20, remaining))
            if not chunk: raise SystemExit("short read at " + hex(cur))
            o.write(chunk); h.update(chunk); remaining -= len(chunk)
    ok = h.hexdigest() == e["sha"]
    manifest.append({**e, "offset": cur, "sha_ok": ok, "path": dst})
    print(("OK  " if ok else "BAD ") + f"{e['size']:>11,}  {name}")
    cur += e["size"]
f.close()
json.dump(manifest, open(r"C:\Users\azr\Downloads\SkinChangerSource\_tools\manifest.json", "w"), indent=1)
print("\nall verified:", all(m["sha_ok"] for m in manifest), "| end", hex(cur), "| eof", hex(size))
