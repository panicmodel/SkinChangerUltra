"""Une catalogos e recursos fornecidos, preservando as tabelas base."""
import collections
import csv
import hashlib
import io
import json
from pathlib import Path
import shutil
import struct

from PIL import Image
from PyInstaller.archive.readers import CArchiveReader
from extrair_recursos import png_end

ROOT = Path(__file__).resolve().parents[1]
PROJECT = ROOT / "SkinChangerRebuild"
DATA = PROJECT / "data"
ASSETS = PROJECT / "assets"
baseline = DATA / "skins_catalogo_base.csv"
if not baseline.exists():
    shutil.copy2(DATA / "skins_catalogo.csv", baseline)
with baseline.open(encoding="utf-8-sig", newline="") as stream:
    reader = csv.DictReader(stream)
    fields = list(reader.fieldnames)
    rows = list(reader)
original_rows = len(rows)
seen = {(r["item_id"], r["template_id"], r["level"], r["variant_label"], r["variant_set"]) for r in rows}
templates = {int(r["template_id"]) for r in rows if r["categoria"] in ("arma", "faca") and r["template_id"].isdigit()}
ids = {int(r["item_id"]) for r in rows}
backend = PROJECT / "backend"
extra = json.loads((backend / "extras_novas.json").read_text(encoding="utf-8"))
native = json.loads((backend / "dump_completo.json").read_text(encoding="utf-8"))
names = collections.defaultdict(collections.Counter)
for r in rows:
    if r["categoria"] == "arma" and r["equip_id"].isdigit():
        names[int(r["equip_id"])][r["arma"]] += 1
for source in extra["armas"]:
    for r in source.get("itens_origem", []):
        key = tuple(str(r.get(k, "")) for k in ("item_id", "template_id", "level", "variant_label", "variant_set"))
        if key not in seen:
            rows.append({k: str(r.get(k, "")) for k in fields}); seen.add(key)
            ids.add(int(r["item_id"]))
for source in native["skins"]:
    sid, group = int(source["skin_id"]), int(source["arma_id"])
    labels = source.get("nomes_extraidos", [])
    if not labels or sid in templates or sid in ids:
        continue
    label = " / ".join(dict.fromkeys(labels))
    if "占位" in label or "placeholder" in label.lower():
        continue
    weapon = names[group].most_common(1)[0][0] if names[group] else source["arma_nome"]
    if group == 888888:
        weapon = "Outras armas brancas"
    r = dict.fromkeys(fields, "")
    r.update(item_id=str(sid), template_id=str(sid), categoria="faca" if group == 888888 else "arma",
             arma=weapon, nome=label if group == 888888 else f"{weapon} - {label}",
             equip_id=str(group), level="-1", fonte_data="catalogo_nativo_fornecido",
             family=f"native:{group}:{sid}")
    rows.append(r); ids.add(sid); templates.add(sid)
for source in json.loads((backend / "herois_catalogo.json").read_text(encoding="utf-8"))["skins"]:
    sid = int(source["skin_id"])
    if sid in ids:
        continue
    r = dict.fromkeys(fields, "")
    r.update(item_id=str(sid), categoria="striker", arma=source["hero_nome"],
             nome=source["nome"], hero_id=str(source["hero_id"]),
             hero_skin_id=str(source.get("indice_local", "")), level="-1", fonte_data="catalogo_herois_fornecido")
    rows.append(r); ids.add(sid)
with (DATA / "skins_catalogo.csv").open("w", encoding="utf-8-sig", newline="") as stream:
    writer = csv.DictWriter(stream, fieldnames=fields); writer.writeheader(); writer.writerows(rows)

archive = CArchiveReader(r"C:\Users\azr\Downloads\SkinChanger\SkinChanger.exe")
prefix = "application/skins_dump/imgui_menu/assets/"
resources = {}
for original in archive.toc:
    name = original.replace("\\", "/")
    if not name.startswith(prefix):
        continue
    name = name[len(prefix):]
    if name.endswith((".png", ".ttf", "-OFL.txt", ".json")):
        resources[name] = archive.extract(original)
for name in ("Nunito-Bold.ttf", "Nunito-SemiBold.ttf", "Nunito-OFL.txt"):
    (ASSETS / name).write_bytes(resources[name])
blob = bytearray((ROOT / "_unpacked/assets/catalog/catalog.bin").read_bytes())
offsets, digests, pos = {}, {}, 0
while pos < len(blob):
    end = png_end(blob, pos)
    index = len(offsets); offsets[pos] = index
    digests[hashlib.sha256(blob[pos:end]).digest()] = index
    pos = end
base_count = len(offsets)
resource_indices = {}
for name, content in resources.items():
    if not name.endswith(".png") or name.startswith("categories/"):
        continue
    if png_end(content, 0) != len(content):
        raise ValueError(name)
    with Image.open(io.BytesIO(content)) as image:
        image.load()
    digest = hashlib.sha256(content).digest()
    if digest not in digests:
        digests[digest] = len(offsets)
        offsets[len(blob)] = digests[digest]
        blob.extend(content)
    resource_indices[name] = digests[digest]
(ASSETS / "catalog.bin").write_bytes(blob)
previews = json.loads(resources["skin_previews.json"])
native_image_links = json.loads((ROOT / "RecursosExtraidos/descritores_verificados.json").read_text(encoding="utf-8"))
numbered = {int(r["chave"]): offsets[r["offset_png"]] for r in native_image_links if r["tabela"] == "miniaturas_numeradas"}
old_links = {}
base_links = DATA / "vinculos_imagens_base.csv"
if not base_links.exists(): shutil.copy2(DATA / "vinculos_imagens.csv", base_links)
with base_links.open(encoding="utf-8-sig", newline="") as stream:
    old_links = {r["item_id"]: int(r["image_index"]) for r in csv.DictReader(stream)}
links = []
for r in rows:
    index, kind = -1, ""
    key = "skins/" + r["template_id"] + ".png"
    if r["categoria"] in ("arma", "faca") and key in resource_indices:
        index, kind = resource_indices[key], "model"
    elif r["categoria"] in ("arma", "faca"):
        p = previews.get(r["template_id"], {})
        if p.get("file") in resource_indices:
            index, kind = resource_indices[p["file"]], p["kind"]
        elif r["item_id"] in old_links:
            index, kind = old_links[r["item_id"]], "model"
    elif r["categoria"] == "striker":
        key = "heroes/" + r["hero_id"] + ".png"
        if key in resource_indices: index, kind = resource_indices[key], "hero_base"
    elif r["categoria"] == "camos" and r["family"].startswith("camo:set:") and r["target"].isdigit():
        index = numbered.get(int(r["target"]), -1); kind = "texture"
    if index >= 0:
        links.append({"item_id": r["item_id"], "image_index": index, "preview_kind": kind})
with (DATA / "vinculos_imagens.csv").open("w", encoding="utf-8-sig", newline="") as stream:
    writer = csv.DictWriter(stream, fieldnames=["item_id", "image_index", "preview_kind"])
    writer.writeheader(); writer.writerows(links)
report = {"registros_base": original_rows, "novos_registros": len(rows)-original_rows,
          "categorias": dict(collections.Counter(r["categoria"] for r in rows)),
          "pngs_base": base_count, "pngs_finais": len(offsets), "vinculos_visuais": len(links),
          "tipos_previa": dict(collections.Counter(r["preview_kind"] for r in links))}
(DATA / "resumo_atualizacao.json").write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
print(json.dumps(report, ensure_ascii=False))
