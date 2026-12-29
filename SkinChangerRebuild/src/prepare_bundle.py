from pathlib import Path
import hashlib, struct
root = Path(__file__).resolve().parents[1]
out = root / "build" / "bundle.bin"
out.parent.mkdir(exist_ok=True)
files=[]
for folder in ("assets", "data"):
    files.extend(p for p in (root/folder).rglob("*") if p.is_file())
backend=root/"backend"
excluded={"extensoes_ultra.json", "ultimo_diagnostico_ultra.json", "_skybox_status.txt", "manifesto_origem.json", "manifesto_overrides.json"}
files.extend(p for p in backend.iterdir() if p.is_file() and p.suffix in (".py", ".json") and p.name not in excluded and "resultado" not in p.name and not p.name.startswith("extensao_"))
for folder in ("diagnostic", "extensions", "imgui_menu"):
    files.extend(p for p in (backend/folder).rglob("*") if p.is_file() and "__pycache__" not in p.parts and p.suffix != ".pyc")
files.sort(key=lambda p:p.relative_to(root).as_posix().lower())
with out.open("wb") as f:
    f.write(b"ULTRAPK1")
    f.write(struct.pack("<I",len(files)))
    for p in files:
        name=p.relative_to(root).as_posix().encode("utf-8")
        data=p.read_bytes()
        f.write(struct.pack("<IQ",len(name),len(data)))
        f.write(name); f.write(data)
digest=hashlib.sha256(out.read_bytes()).hexdigest()[:20]
(root/"src"/"bundle_version.h").write_text('#pragma once\n#define ULTRA_BUNDLE_VERSION "'+digest+'"\n',encoding="ascii")
print(f"Pacote: {len(files)} arquivos, {out.stat().st_size} bytes, versao {digest}")
