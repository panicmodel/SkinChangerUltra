"""Confere retorno de arma equipada/pendente sem acessar o jogo."""
import json
from pathlib import Path
import sys
import tempfile
import types

source=Path(__file__).resolve().parents[1]/"SkinChangerRebuild/runtime_overrides/imgui_menu/ponte.py"
scope={"__file__":str(source),"__name__":"ponte_test"}
exec(compile(source.read_text(encoding="utf-8"),str(source),"exec"),scope)
api=types.ModuleType("aplicador");api.make_script=lambda selection:"fixture"
sys.modules["aplicador"]=api
for name,fn in (("catalog_names","enrich_catalog"),("extra_catalog","append_heroes")):
    module=types.ModuleType(name);setattr(module,fn,lambda value:value);sys.modules[name]=module
sys.modules["extension_backend"]=types.ModuleType("extension_backend")
with tempfile.TemporaryDirectory() as temporary:
    root=Path(temporary);scope["ROOT"]=root
    request=root/"request.json";response=root/"response.json"
    request.write_text(json.dumps({"action":"apply","kind":"weapon","group":4,"skin":41199004}),encoding="utf-8")
    sys.argv=[str(source),str(request),str(response)]
    for counts,expected in (({"103":1},"queued"),({"103":1,"15":1},"updated")):
        report={"ok":True,"atualizados":sum(counts.values()),"equipamentos_resolvidos":{"15":41199004},
                "atualizados_por_equipamento":counts}
        api.run_script=lambda script:(root/"aplicacao_resultado.json").write_text(json.dumps(report),encoding="utf-8")
        scope["main"]()
        result=json.loads(response.read_text(encoding="utf-8"))
        assert result["ok"] and result["state"]==expected
        if expected=="updated":assert result["message"].startswith("1 modelos")
print("OK: arma ausente fica pendente; contadores de outras armas nao simulam atualizacao do alvo.")
