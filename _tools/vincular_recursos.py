"""Cruza descritores PNG do binario com IDs explicitos das tabelas locais."""
import collections
import csv
import hashlib
import json
from pathlib import Path
import struct

from extrair_recursos import gallery, save_json

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "RecursosExtraidos"
data = (ROOT / "_unpacked/app/application.bin").read_bytes()
images = json.loads((OUTPUT / "manifesto_imagens.json").read_text(encoding="utf-8"))
catalog = [i for i in images if i["grupo"] == "catalogo"]
lookup = {(i["offset"], i["bytes"], i["largura"], i["altura"]): i for i in catalog}

# Limites observados desta compilacao. O hash impede reutilizacao em outro EXE.
expected = "689179e03f442365d6a9e69edfcd94c7e66ef43c5e150437c64e1e8d8b20e81d"
if hashlib.sha256(data).hexdigest() != expected:
    raise ValueError("application.bin diferente da compilacao analisada")
tables = {"armas_base": (0x69BEE0, 38), "modelos": (0x69C280, 987),
          "miniaturas_numeradas": (0x6A1F10, 621), "herois_base": (0x6A5950, 20)}
descriptors = {}
evidence = []
for table, (start, count) in tables.items():
    index = {}
    for number in range(count):
        address = start + number * 24
        key, offset, length, width, height, flags = struct.unpack_from("<QIIHHI", data, address)
        image = lookup.get((offset, length, width, height))
        if image is None or flags:
            raise ValueError(f"Descritor divergente: {table}:{address:#x}")
        if key in index:
            raise ValueError(f"Chave duplicada: {table}:{key}")
        index[key] = image
        evidence.append({"tabela": table, "offset_descritor": hex(address), "chave": key,
                         "imagem": image["arquivo"], "offset_png": offset, "bytes_png": length})
    descriptors[table] = index

with (ROOT / "SkinChangerRebuild/data/skins_catalogo.csv").open(encoding="utf-8-sig", newline="") as stream:
    rows = list(csv.DictReader(stream))
links, bases = [], []
for row in rows:
    template = row["template_id"]
    if row["categoria"] not in ("arma", "faca") or not template.isdigit():
        continue
    image = descriptors["modelos"].get(int(template))
    if image:
        links.append({"item_id": row["item_id"], "template_id": template,
                      "nome": row["nome"], "arma": row["arma"], "categoria": row["categoria"],
                      "image_index": image["indice"] - 1, "arquivo": image["arquivo"]})
        image.setdefault("itens", []).append({"item_id": row["item_id"], "nome": row["nome"]})
        image["vinculo"] = "template_id -> descritor de modelo -> PNG validado"

# Retratos de heroi base sao registrados separadamente; nao sao fotos das variantes.
for hero, image in descriptors["herois_base"].items():
    names = sorted({r["arma"] for r in rows if r["categoria"] == "striker" and r["hero_id"] == str(hero)})
    name = next((n for n in names if " - " not in n), names[0] if names else f"Heroi {hero}")
    bases.append({"hero_id": hero, "nome": name, "image_index": image["indice"] - 1,
                  "arquivo": image["arquivo"], "tipo": "Retrato base; nao representa a skin selecionada"})
    image["heroi_base"] = name

for filename, records in [("vinculos_imagens.csv", links), ("retratos_herois.csv", bases)]:
    for folder in (OUTPUT, ROOT / "SkinChangerRebuild/data"):
        with (folder / filename).open("w", encoding="utf-8-sig", newline="") as stream:
            writer = csv.DictWriter(stream, fieldnames=list(records[0]))
            writer.writeheader()
            writer.writerows(records)
save_json(OUTPUT / "descritores_verificados.json", evidence)
save_json(OUTPUT / "manifesto_imagens.json", images)
gallery(OUTPUT, images)
summary = {"registros_com_imagem": len(links), "imagens_de_modelos_com_nome": len({r["arquivo"] for r in links}),
           "categorias": dict(collections.Counter(r["categoria"] for r in links)),
           "retratos_base": len(bases), "descritores_validados": len(evidence),
           "sem_associacao": len(rows) - len(links), "sha256_application": expected}
save_json(OUTPUT / "resumo_vinculos.json", summary)
(OUTPUT / "VINCULOS.md").write_text(
    "# Associacoes verificadas\n\n" + json.dumps(summary, ensure_ascii=False, indent=2) +
    "\n\nCadeia: item_id -> template_id da tabela -> chave do descritor nativo -> "
    "offset/tamanho/dimensoes do PNG. Todas as quatro propriedades do PNG foram conferidas.\n\n"
    "As imagens podem ser compartilhadas entre niveis/variantes que apontam ao mesmo modelo. "
    "Isso comprova a miniatura do modelo, nao uma foto exclusiva de cada nivel.\n\n"
    "Os 20 retratos base ficam separados das variantes de heroi. "
    "Os 621 indices numerados e as fotos sem chave semantica continuam sem nomes inferidos.\n",
    encoding="utf-8")
print(json.dumps(summary, ensure_ascii=False))
