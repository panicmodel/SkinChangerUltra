"""Extrai e valida recursos locais sem executar o programa analisado."""
import argparse
import collections
import csv
import hashlib
import io
import json
from pathlib import Path
import struct
import zlib

from PIL import Image

SIGNATURE = b"\x89PNG\r\n\x1a\n"


def png_end(data, start):
    pos = start + 8
    first = True
    while pos + 12 <= len(data):
        size = struct.unpack_from(">I", data, pos)[0]
        kind = data[pos + 4:pos + 8]
        end = pos + 12 + size
        if end > len(data) or (first and (kind != b"IHDR" or size != 13)):
            raise ValueError(f"PNG truncado ou sem IHDR em {start:#x}")
        crc = zlib.crc32(data[pos + 4:pos + 8 + size]) & 0xffffffff
        if crc != struct.unpack_from(">I", data, pos + 8 + size)[0]:
            raise ValueError(f"CRC invalido em {pos:#x}")
        if kind == b"IEND":
            if size:
                raise ValueError("IEND invalido")
            return end
        first = False
        pos = end
    raise ValueError("PNG incompleto")


def save_json(path, value):
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2), encoding="utf-8")


def verify_bundle(root):
    # Recalcula os hashes do EXE e dos membros; nao confia no sha_ok antigo.
    entries = json.loads((root / "_tools/manifest.json").read_text(encoding="utf-8"))
    source = root / "2d21c8dcba63480db0bf37aea91bc568.exe"
    verified = []
    with source.open("rb") as stream:
        for entry in entries:
            name = entry["name"]
            relative = Path(name)
            if relative.is_absolute() or ".." in relative.parts or ":" in name:
                raise ValueError(f"Caminho invalido: {name}")
            stream.seek(entry["offset"])
            blob = stream.read(entry["size"])
            local = root / "_unpacked" / relative
            digest = hashlib.sha256(blob).hexdigest()
            if len(blob) != entry["size"] or digest != entry["sha"]:
                raise ValueError(f"Membro divergente no EXE: {name}")
            if hashlib.sha256(local.read_bytes()).hexdigest() != digest:
                raise ValueError(f"Arquivo extraido divergente: {name}")
            verified.append({"arquivo": name, "offset_exe": entry["offset"],
                             "bytes": len(blob), "sha256": digest})
    return verified


def extract(root, output):
    output.mkdir(parents=True, exist_ok=True)
    verified = verify_bundle(root)
    sources = [("catalogo", root / "_unpacked/assets/catalog/catalog.bin", True),
               ("fotos", root / "_unpacked/assets/catalog/photos.bin", True),
               ("interface", root / "_unpacked/app/application.bin", False)]
    images, errors, packages = [], [], []
    for group, source, contiguous in sources:
        data = source.read_bytes()
        destination = output / group
        destination.mkdir(exist_ok=True)
        pos, number, covered = 0, 0, 0
        while pos < len(data):
            start = data.find(SIGNATURE, pos)
            if start < 0:
                break
            if contiguous and start != pos:
                raise ValueError(f"Bytes nao reconhecidos em {source.name}:{pos:#x}")
            try:
                end = png_end(data, start)
                blob = data[start:end]
                with Image.open(io.BytesIO(blob)) as image:
                    image.load()
                    width, height = image.size
            except (ValueError, OSError) as exc:
                if contiguous:
                    raise
                errors.append({"arquivo": source.name, "offset": start, "erro": str(exc)})
                pos = start + 8
                continue
            number += 1
            relative = f"{group}/{number:05d}.png"
            (output / relative).write_bytes(blob)
            images.append({"grupo": group, "indice": number, "arquivo": relative,
                           "origem": str(source.relative_to(root)), "offset": start,
                           "bytes": len(blob), "largura": width, "altura": height,
                           "sha256": hashlib.sha256(blob).hexdigest(),
                           "item_id": None, "vinculo": "Nao determinado"})
            covered += len(blob)
            pos = end
        if contiguous and covered != len(data):
            raise ValueError(f"Pacote parcialmente extraido: {source}")
        packages.append({"arquivo": str(source.relative_to(root)), "grupo": group,
                         "imagens": number, "bytes_png": covered, "bytes_total": len(data),
                         "sha256": hashlib.sha256(data).hexdigest()})

    table = root / "SkinChangerRebuild/data/skins_catalogo.csv"
    with table.open(encoding="utf-8-sig", newline="") as stream:
        rows = list(csv.DictReader(stream))
    # Preserva todas as colunas e categorias, incluindo as ausentes no menu atual.
    with (output / "catalogo_completo.csv").open("w", encoding="utf-8-sig", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)
    counts = dict(collections.Counter(row["categoria"] for row in rows))
    summary = {"total_imagens": len(images), "imagens_unicas": len({i["sha256"] for i in images}),
               "registros_catalogo": len(rows), "categorias": counts, "pacotes": packages,
               "membros_verificados": verified, "candidatos_png_invalidos": errors,
               "limites": ["Os indices das imagens nao comprovam vinculo com item_id.",
                            "A extracao cobre os arquivos fornecidos, nao todo o conteudo atual do jogo.",
                            "PNG e uma imagem de previa; nao comprova recuperacao de modelos 3D.",
                            "O EXE e o driver nao foram executados."]}
    save_json(output / "manifesto_imagens.json", images)
    save_json(output / "resumo.json", summary)
    with (output / "manifesto_imagens.csv").open("w", encoding="utf-8-sig", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(images[0]))
        writer.writeheader()
        writer.writerows(images)
    gallery(output, images)
    report = ["# Recursos recuperados - Blood Strike", "",
              f"{len(images)} PNGs validados por CRC e decodificacao completa; "
              f"{summary['imagens_unicas']} conteudos unicos.",
              f"{len(verified)} membros conferidos contra os bytes do executavel original.",
              f"{len(rows)} registros preservados em catalogo_completo.csv.", "",
              "## Pacotes", ""]
    report.extend(f"- {p['grupo']}: {p['imagens']} imagens; {p['bytes_png']} bytes PNG."
                  for p in packages)
    report += ["", "## Categorias", ""]
    report.extend(f"- {key}: {value}" for key, value in counts.items())
    report += ["", "## Estado do projeto", "",
               "A reconstrucao tem menu Win32/DirectX11/ImGui e leitura das tabelas. "
               "main.cpp nao chama index_png_blob; os cartoes desenham rotulos sem carregar fotos. "
               "Os cliques em ui.cpp atualizam apenas sel_entry, sel_card e sel_character. "
               "Nao foi encontrada integracao de aplicacao ao jogo nos quatro arquivos .cpp de src.",
               "", "Os scripts Python recuperados, o driver e application.bin continuam em _unpacked. "
               "A presenca desses componentes nao demonstra funcionamento nesta versao do jogo.",
               "", "## Limites comprovados", ""]
    report.extend(f"- {value}" for value in summary["limites"])
    report += ["", "A galeria index.html funciona localmente, com busca por pacote, indice, "
               "dimensoes e hash. Nenhuma associacao entre foto e nome de skin foi inventada.",
               "", "Repetir: python _tools/extrair_recursos.py", ""]
    (output / "LEIA-ME.md").write_text("\n".join(report), encoding="utf-8")
    print(json.dumps({"saida": str(output), "imagens": len(images), "pacotes": packages,
                      "registros": len(rows), "membros_verificados": len(verified)}, ensure_ascii=False))


def gallery(output, images):
    payload = json.dumps(images, ensure_ascii=False).replace("<", "\\u003c")
    document = '''<!doctype html><html lang="pt-BR"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Recursos recuperados | Blood Strike</title>
<style>body{margin:0;background:#101217;color:#ebedf3;font:15px system-ui}
header{padding:24px;position:sticky;top:0;background:#191d26;z-index:1}
h1{margin:0 0 8px;font-size:23px}p{color:#bbc3d2}input,select,button{padding:10px;
border:1px solid #424a60;border-radius:6px;background:#242b3a;color:white;margin:4px}
main{padding:20px;display:grid;grid-template-columns:repeat(auto-fill,minmax(190px,1fr));gap:12px}
article{background:#202633;padding:12px;border-radius:10px;overflow:hidden}
img{width:100%;height:150px;object-fit:contain;background:#151922}a{color:#8edbd0}
small{display:block;color:#a9b7ca;margin-top:6px}footer{padding:20px;text-align:center}</style>
<header><h1>Recursos recuperados do executavel</h1>
<p>Imagens originais validadas. Nomes aparecem somente quando ha vinculo confirmado nas tabelas.</p>
<select id="group"><option value="">Todos os pacotes</option><option>catalogo</option>
<option>fotos</option><option>interface</option></select>
<input id="query" placeholder="Nome, item ID, indice ou hash" aria-label="Buscar imagens">
<a href="catalogo_completo.csv">Catalogo completo</a> · <a href="LEIA-ME.md">Relatorio</a>
<div id="status" role="status"></div></header><main id="grid"></main>
<footer><button id="prev">Anterior</button><span id="page"></span><button id="next">Proxima</button></footer>
<script>const items=__PAYLOAD__;let page=0;const size=120;
const group=document.getElementById('group'),query=document.getElementById('query');
function render(){const q=query.value.trim().toLowerCase();const list=items.filter(i=>
(!group.value||i.grupo===group.value)&&(!q||[i.arquivo,i.indice,
`${i.largura}x${i.altura}`,i.sha256,i.heroi_base||'',...(i.itens||[]).map(x=>x.nome+' '+x.item_id)].join(' ').toLowerCase().includes(q)));
const pages=Math.max(1,Math.ceil(list.length/size));page=Math.max(0,Math.min(page,pages-1));
const grid=document.getElementById('grid');grid.replaceChildren();
for(const i of list.slice(page*size,(page+1)*size)){const card=document.createElement('article');
const a=document.createElement('a');a.href=i.arquivo;a.target='_blank';a.rel='noopener';
const img=document.createElement('img');img.src=i.arquivo;img.alt=i.arquivo;img.loading='lazy';
a.append(img);const label=document.createElement('div');label.textContent=`${i.grupo} #${i.indice}`;
const info=document.createElement('small');info.textContent=`${i.largura} x ${i.altura} | ${i.bytes} bytes`;
const names=document.createElement('small');names.textContent=(i.itens||[]).slice(0,3).map(x=>x.nome).join(' / ')||
(i.heroi_base?`Retrato base: ${i.heroi_base}`:'Vinculo nao determinado');
card.append(a,label,info,names);grid.append(card)}
document.getElementById('status').textContent=`${list.length} imagens encontradas de ${items.length}`;
document.getElementById('page').textContent=` ${page+1} / ${pages} `;
document.getElementById('prev').disabled=page===0;document.getElementById('next').disabled=page>=pages-1}
group.onchange=query.oninput=()=>{page=0;render()};
document.getElementById('prev').onclick=()=>{page--;render();scrollTo(0,0)};
document.getElementById('next').onclick=()=>{page++;render();scrollTo(0,0)};render();</script></html>'''
    (output / "index.html").write_text(document.replace("__PAYLOAD__", payload), encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    extract(args.root, args.output or args.root / "RecursosExtraidos")
