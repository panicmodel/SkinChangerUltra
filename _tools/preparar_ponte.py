"""Prepara a ponte fornecida sem executar o pacote nem modificar o jogo."""
import argparse
import csv
import hashlib
import json
from pathlib import Path, PureWindowsPath

from PyInstaller.archive.readers import CArchiveReader

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--package", type=Path, default=Path(r"C:\Users\azr\Downloads\SkinChanger\SkinChanger.exe"))
parser.add_argument("--project", type=Path, default=Path(__file__).resolve().parents[1] / "SkinChangerRebuild")
args = parser.parse_args()
expected = "0597eefce0ac741736b8bc9e91a5cea0b909c846427897038cecba16ac2d482d"
if hashlib.file_digest(args.package.open("rb"), "sha256").hexdigest() != expected:
    raise ValueError("Pacote diferente do analisado")
archive = CArchiveReader(str(args.package))
root = args.project / "backend"
prefix = "application/skins_dump/"
manifest = []
for original, metadata in archive.toc.items():
    name = original.replace("\\", "/")
    if not name.startswith(prefix):
        continue
    name = name[len(prefix):]
    relative = PureWindowsPath(name)
    if relative.is_absolute() or ".." in relative.parts or ":" in name:
        raise ValueError("Caminho invalido")
    include = ("/" not in name and name.endswith((".py", ".json"))) or name.startswith("extensions/")
    include |= name == "imgui_menu/ponte.py" or name.startswith("imgui_menu/bridge_runtime/")
    if not include:
        continue
    if metadata[-1] not in ("b", "x", "s"):
        raise ValueError(f"Tipo de membro inesperado: {name}")
    blob = archive.extract(original)
    destination = root / Path(name)
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_bytes(blob)
    manifest.append({"arquivo": name, "bytes": len(blob), "sha256": hashlib.sha256(blob).hexdigest()})
(root / "manifesto_origem.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
overrides=args.project/"runtime_overrides"
if overrides.is_dir():
    import shutil
    changes=[]
    for source in overrides.rglob("*.py"):
        destination=root/source.relative_to(overrides)
        destination.parent.mkdir(parents=True,exist_ok=True)
        shutil.copy2(source,destination)
        changes.append({"arquivo":source.relative_to(overrides).as_posix(),"sha256":hashlib.sha256(source.read_bytes()).hexdigest()})
    (root/"manifesto_overrides.json").write_text(json.dumps(changes,indent=2),encoding="utf-8")
print(json.dumps({"arquivos": len(manifest), "bytes": sum(x["bytes"] for x in manifest), "pasta": str(root)}))

catalog = json.loads((root / "dump_completo.json").read_text(encoding="utf-8"))
extras = json.loads((root / "extras_novas.json").read_text(encoding="utf-8"))
weapons = {}
for row in catalog["skins"] + extras["armas"]:
    weapons.setdefault(int(row["skin_id"]), set()).add(int(row["arma_id"]))
heroes = json.loads((root / "herois_catalogo.json").read_text(encoding="utf-8"))["skins"]
hero_ids = {(int(r["skin_id"]), int(r["hero_id"])) for r in heroes}
sky_ids = {int(r["id"]) for r in json.loads((root / "colecao_cosmeticos.json").read_text(encoding="utf-8"))
           if r["category"] == "ceus"}
links = {}
with (args.project / "data/skins_catalogo.csv").open(encoding="utf-8-sig", newline="") as stream:
    for row in csv.DictReader(stream):
        item = int(row["item_id"])
        category = row["categoria"]
        binding = None
        if category in ("arma", "faca") and row["template_id"].isdigit():
            skin = int(row["template_id"])
            candidates = weapons.get(skin, set())
            group = 888888 if category == "faca" else int(row["equip_id"] or 0)
            aliases={4:15,64:76}
            compatible=[candidate for candidate in candidates if aliases.get(candidate,candidate)==aliases.get(group,group)]
            if group in candidates or len(compatible)==1:
                # O pedido conserva o ID do catalogo para a validacao de lote;
                # o runtime resolve o alias do equipamento em memoria.
                wire_group=group if group in candidates else compatible[0]
                binding = {"kind": "weapon", "group": wire_group, "skin": skin}
        elif category == "striker" and row["hero_id"].isdigit():
            hero = int(row["hero_id"])
            if (item, hero) in hero_ids:
                binding = {"kind": "hero", "group": hero, "skin": item}
        elif category == "ceus" and item in sky_ids:
            binding = {"kind": "sky", "group": 0, "skin": item}
        if binding:
            links[str(item)] = binding
(args.project / "data/bridge_targets.json").write_text(json.dumps(links, indent=2), encoding="utf-8")
from collections import Counter
print("Vinculos", len(links), dict(Counter(v["kind"] for v in links.values())))
