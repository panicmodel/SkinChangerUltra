import re, os, sys

P = r"C:\Users\azr\Downloads\SkinChangerSource\_unpacked\app\application.bin"
OUT = r"C:\Users\azr\Downloads\SkinChangerSource\_unpacked\app\py"
os.makedirs(OUT, exist_ok=True)
d = open(P, "rb").read()

# single pass line scan instead of catastrophic backtracking
lines = []
cur_start = None
i = 0
n = len(d)
runs = []
while i < n:
    # find newline
    j = d.find(b"\n", i)
    if j < 0: break
    line = d[i:j]
    printable = sum(1 for c in line if 32 <= c < 127 or c == 9)
    if len(line) >= 8 and printable >= len(line) * 0.98:
        if cur_start is None: cur_start = i
    else:
        if cur_start is not None and i - cur_start > 2000:
            runs.append((cur_start, i))
        cur_start = None
    i = j + 1
if cur_start is not None and n - cur_start > 2000:
    runs.append((cur_start, n))

print("runs:", len(runs))
tot = 0
for k, (s, e) in enumerate(runs):
    blob = d[s:e]
    py = sum(blob.count(x) for x in (b"def ", b"import ", b"    ", b"return", b"self"))
    if py < 40: continue
    open(os.path.join(OUT, f"py_{s:08x}_{e-s}.py"), "wb").write(blob)
    print(f"{s:#08x} {e-s:>9,} py={py}")
    tot += e - s
print("total py bytes", tot)
