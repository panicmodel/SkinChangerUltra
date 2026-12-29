import re, os

P = r"C:\Users\azr\Downloads\SkinChangerSource\_unpacked\app\application.bin"
OUT = r"C:\Users\azr\Downloads\SkinChangerSource\_unpacked\app\py"
os.makedirs(OUT, exist_ok=True)
d = open(P, "rb").read()

# Find python source regions: long runs with newlines of printable ascii, python syntax
pat = re.compile(rb"(?:[ -~\t]{40,}\n){6,}")
found = []
for m in pat.finditer(d):
    s, e = m.start(), m.end()
    blob = d[s:e]
    score = sum(blob.count(k) for k in (b"def ", b"import ", b"self.", b"return ", b"#", b"()", b":"))
    if score < 25: continue
    if e - s < 3000: continue
    found.append((s, e, len(blob)))

found.sort()
print("regions:", len(found))
merged = []
for s, e, n in found:
    if merged and s - merged[-1][1] < 4096:
        merged[-1] = (merged[-1][0], max(merged[-1][1], e))
    else:
        merged.append((s, e))
print("merged:", len(merged), "total", sum(e-s for s,e in merged))
for i, (s, e) in enumerate(merged):
    blob = d[s:e]
    p = os.path.join(OUT, f"py_{i:02d}_{s:08x}_{e-s}.py")
    open(p, "wb").write(blob)
    print(f"{i:02d} {s:#08x}-{e:#08x} {e-s:>9,}")
