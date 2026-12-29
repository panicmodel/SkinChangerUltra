"""Confere facas e fotos contra os bytes do primeiro EXE, sem executa-lo."""
import csv
import hashlib
import json
from pathlib import Path

from extrair_recursos import png_end

ROOT=Path(__file__).resolve().parents[1]
PROJECT=ROOT/"SkinChangerRebuild"
entries=json.loads((ROOT/"_tools/manifest.json").read_text(encoding="utf-8"))
source=ROOT/"2d21c8dcba63480db0bf37aea91bc568.exe"
member=next(x for x in entries if x["name"]=="assets/catalog/catalog.bin")
with source.open("rb") as stream:
    stream.seek(member["offset"]); original=stream.read(member["size"])
assert hashlib.sha256(original).hexdigest()==member["sha"]
current=(PROJECT/"assets/catalog.bin").read_bytes()
def inventory(blob):
    pos=0;result=[]
    while pos<len(blob):
        end=png_end(blob,pos);result.append(hashlib.sha256(blob[pos:end]).hexdigest());pos=end
    return result
old_images=inventory(original);new_images=set(inventory(current))
assert set(old_images)<=new_images
read=lambda f:list(csv.DictReader(f.open(encoding="utf-8-sig",newline="")))
old=read(PROJECT/"data/skins_catalogo_base.csv")
rows=read(PROJECT/"data/skins_catalogo.csv")
key=lambda r:tuple(r.get(k,"") for k in ("item_id","template_id","level","variant_set"))
knives=[r for r in rows if r["categoria"]=="faca"]
original_knives=[r for r in old if r["categoria"]=="faca"]
missing=[r for r in original_knives if key(r) not in {key(x) for x in knives}]
assert not missing
descriptors=json.loads((ROOT/"RecursosExtraidos/descritores_verificados.json").read_text(encoding="utf-8"))
with (PROJECT/"data/fotos_artefatos.csv").open("w",encoding="utf-8-sig",newline="") as stream:
    writer=csv.DictWriter(stream,fieldnames=["item_id","image_index","model_id"]);writer.writeheader()
    count=0
    definitions=json.loads((PROJECT/"backend/heirloom_catalog.json").read_text(encoding="utf-8"))
    item_map={int(k):int(v["item_id"]) for k,v in definitions.items()}
    for row in descriptors:
        model=int(row["chave"])
        if row["tabela"]=="modelos" and model//10 in item_map:
            # O agrupamento identifica a familia; nao identifica nivel, variante ou cor.
            index=int(Path(row["imagem"]).stem)-1
            writer.writerow({"item_id":item_map[model//10],"image_index":index,"model_id":model});count+=1
links={r["item_id"]:r for r in read(PROJECT/"data/vinculos_imagens.csv")}
report={"facas_originais":len(original_knives),"facas_atuais":len(knives),"facas_originais_ausentes":len(missing),
        "pngs_catalogo_original_preservados":len(old_images),"pngs_catalogo_original_ausentes":0,
        "fotos_modelos_artefatos":count,"facas_com_previa":sum(r["item_id"] in links for r in knives),
        "observacao":"Fotos de familia/modelo nao comprovam correspondencia de nivel, variante ou cor. Fotos sem vinculo de ID nao foram atribuidas por suposicao."}
(PROJECT/"data/auditoria_facasefotos.json").write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding="utf-8")
print(json.dumps(report,ensure_ascii=False))
