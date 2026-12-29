"""Fills missing skin photos with the game's own icons.

Chain (each link measured on the build of 2026-11-22):
  lobby_item_data[item_id].icon           -> icon ID         (catalog dump)
  ui_icon_data[icon ID].ui_icon_path      -> icon name       (catalog dump, icon_discovery)
  spike_cloud_res.txt[icon name]          -> MD5             (LocalData/Patch)
  LocalData/CloudResCache/<MD5>           -> image (WebP)    (only after the game downloaded it)
Icons the game has not downloaded yet stay missing; the report says why per item.

Without --aplicar only the report is written. With --aplicar, PNGs are appended to
assets/catalog.bin and links to data/vinculos_imagens.csv (backups are kept).
"""
import argparse
import collections
import csv
import datetime
import glob
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import zlib

ROOT = Path(__file__).resolve().parents[1]
PROJECT = ROOT / "SkinChangerRebuild"
DATA = PROJECT / "data"
ASSETS = PROJECT / "assets"
DEFAULT_GAME = Path(r"C:\Program Files (x86)\Steam\steamapps\common\BLOODSTRIKE")
CATEGORIES = ("arma", "faca", "striker")
PLACEHOLDER_ICONS = {"test.png", ""}
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"


def png_end(data, start):
    if data[start:start + 8] != PNG_SIGNATURE:
        raise ValueError(f"sem assinatura PNG em {start:#x}")
    pos = start + 8
    while pos + 12 <= len(data):
        size = struct.unpack_from(">I", data, pos)[0]
        end = pos + 12 + size
        if end > len(data):
            break
        if zlib.crc32(data[pos + 4:pos + 8 + size]) & 0xffffffff != struct.unpack_from(">I", data, pos + 8 + size)[0]:
            raise ValueError(f"CRC invalido em {pos:#x}")
        if data[pos + 4:pos + 8] == b"IEND":
            return end
        pos = end
    raise ValueError(f"PNG incompleto em {start:#x}")


def newest_dump():
    pattern = os.path.join(os.environ.get("LOCALAPPDATA", ""), "UltraSkinChanger", "package-*", "backend",
                           "sessions", "catalog_*.json")
    found = sorted(glob.glob(pattern), key=os.path.getmtime)
    return Path(found[-1]) if found else None


def read_csv(path):
    with path.open(encoding="utf-8-sig", newline="") as stream:
        reader = csv.DictReader(stream)
        return list(reader.fieldnames), list(reader)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--jogo", type=Path, default=DEFAULT_GAME)
    parser.add_argument("--dump", type=Path, default=None, help="catalog_*.json coletado pela ponte")
    parser.add_argument("--todos", action="store_true", help="inclui itens antigos sem foto, nao so novidades")
    parser.add_argument("--aplicar", action="store_true", help="grava catalog.bin e vinculos_imagens.csv")
    args = parser.parse_args()

    dump_path = args.dump or newest_dump()
    if not dump_path or not dump_path.is_file():
        raise SystemExit("Coleta do catalogo nao encontrada; use Atualizar catalogo no menu ou --dump.")
    dump = json.loads(dump_path.read_text(encoding="utf-8"))
    lobby = dump.get("tables", {}).get("lobby_item_data", {})
    ui_table = dump.get("icon_discovery", {}).get("tables", {}).get("ui_icon_data", {})
    ui = ui_table.get("matches", {})
    if not lobby or not ui:
        raise SystemExit("A coleta nao tem lobby_item_data/ui_icon_data; refaca com a ponte atualizada.")

    cloud_raw = json.loads((args.jogo / "LocalData/Patch/spike_cloud_res.txt").read_text(encoding="utf-8"),
                           object_pairs_hook=lambda pairs: pairs)
    cloud = {}
    for name, value in cloud_raw:
        if isinstance(value, str):
            cloud.setdefault(name.lower(), value)
    cache_dir = args.jogo / "LocalData/CloudResCache"
    cache = {p.name for p in cache_dir.iterdir() if p.is_file()} if cache_dir.is_dir() else set()

    _, rows = read_csv(DATA / "skins_catalogo.csv")
    link_fields, links = read_csv(DATA / "vinculos_imagens.csv")
    linked = {r["item_id"] for r in links}
    targets = [r for r in rows if r["item_id"] not in linked and r["categoria"] in CATEGORIES
               and (args.todos or r.get("novo") == "1")]

    report, ready = [], []
    for r in targets:
        entry = {"item_id": r["item_id"], "nome": r["nome"], "categoria": r["categoria"]}
        item = lobby.get(r["item_id"])
        icon_id = item.get("icon") if isinstance(item, dict) else None
        icon = ui.get(str(icon_id)) if icon_id is not None else None
        path = icon.get("ui_icon_path", "") if isinstance(icon, dict) else ""
        md5 = cloud.get(path.lower()) if path else None
        entry.update(icon_id=icon_id, icone=path or None, md5=md5)
        if item is None:
            entry["situacao"] = "item ausente na tabela do jogo"
        elif icon_id is None:
            entry["situacao"] = "item sem ID de icone"
        elif icon is None:
            entry["situacao"] = "ID de icone ausente na coleta (refazer Atualizar catalogo)"
        elif path in PLACEHOLDER_ICONS:
            entry["situacao"] = "o jogo usa icone provisorio"
        elif md5 is None:
            entry["situacao"] = "icone fora da lista de nuvem (pacote DLC, ainda sem caminho de extracao)"
        elif md5 not in cache:
            entry["situacao"] = "icone ainda nao baixado pelo jogo (abra a skin no Arsenal/Loja)"
        else:
            entry["situacao"] = "pronto"
            ready.append((entry, cache_dir / md5))
        report.append(entry)

    summary = collections.Counter(e["situacao"] for e in report)
    result = {"gerado_em": datetime.datetime.now().isoformat(timespec="seconds"), "coleta": str(dump_path),
              "ui_icon_data_total": ui_table.get("count"), "ui_icon_data_coletado": len(ui),
              "itens_sem_foto": len(targets), "resumo": dict(summary), "aplicado": False, "itens": report}

    if args.aplicar and ready:
        blob_path = ASSETS / "catalog.bin"
        blob = bytearray(blob_path.read_bytes())
        digests, pos, count = {}, 0, 0
        while pos < len(blob):
            end = png_end(blob, pos)
            digests.setdefault(hashlib.sha256(blob[pos:end]).digest(), count)
            count += 1; pos = end
        with tempfile.TemporaryDirectory() as work:
            jobs = [{"src": str(src), "dst": os.path.join(work, f"{i}.png")} for i, (_, src) in enumerate(ready)]
            job_file = os.path.join(work, "lista.json")
            Path(job_file).write_text(json.dumps(jobs), encoding="utf-8")
            completed = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
                                        str(ROOT / "_tools/imagem_para_png.ps1"), "-Lista", job_file],
                                       capture_output=True, text=True, encoding="utf-8")
            outcomes = {}
            for line in completed.stdout.splitlines():
                line = line.strip()
                if line.startswith("{"):
                    value = json.loads(line); outcomes[value["dst"]] = value
            added = []
            for job, (entry, _) in zip(jobs, ready):
                outcome = outcomes.get(job["dst"])
                if not outcome or not outcome["ok"]:
                    entry["situacao"] = "falha ao converter: " + (outcome["erro"] if outcome else completed.stderr[-300:])
                    continue
                png = Path(job["dst"]).read_bytes()
                if png_end(png, 0) != len(png):
                    entry["situacao"] = "PNG convertido invalido"; continue
                digest = hashlib.sha256(png).digest()
                if digest not in digests:
                    digests[digest] = count; count += 1; blob.extend(png)
                entry.update(situacao="adicionado", image_index=digests[digest],
                             tamanho=f"{outcome['largura']}x{outcome['altura']}")
                added.append({"item_id": entry["item_id"], "image_index": digests[digest], "preview_kind": "model"})
        if added:
            stamp = datetime.datetime.now().strftime("%Y%m%d_%H%M%S")
            shutil.copy2(blob_path, blob_path.with_name(f"catalog.bin.{stamp}.bak"))
            shutil.copy2(DATA / "vinculos_imagens.csv", DATA / f"vinculos_imagens.{stamp}.bak.csv")
            temporary = blob_path.with_suffix(".bin.tmp"); temporary.write_bytes(blob); os.replace(temporary, blob_path)
            with (DATA / "vinculos_imagens.csv").open("w", encoding="utf-8-sig", newline="") as stream:
                writer = csv.DictWriter(stream, fieldnames=link_fields)
                writer.writeheader(); writer.writerows(links + added)
            result["aplicado"] = True
        result["resumo"] = dict(collections.Counter(e["situacao"] for e in report))

    (DATA / "icones_jogo_relatorio.json").write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding="utf-8")
    print(json.dumps({k: result[k] for k in ("coleta", "ui_icon_data_total", "ui_icon_data_coletado",
                                            "itens_sem_foto", "resumo", "aplicado")}, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
