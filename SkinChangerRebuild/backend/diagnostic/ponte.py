"""Verifica a conexao sem executar scripts no processo do jogo."""
import ctypes
import json
from pathlib import Path
import sys

import aplicador
profile = json.loads((Path(__file__).resolve().parent.parent / 'perfil_build.json').read_text(encoding='utf-8'))
aplicador.FUNCTIONS = {name: int(entry['rva'], 0) for name, entry in profile['funcoes'].items()}

report = {"ok": False, "game_calls": 0, "memory_writes": 0}
handle = None
try:
    handle, base, pid = aplicador.connect()
    report.update(ok=True, pid=pid, message="Conexao validada; nenhum comando aplicado.")
except Exception as error:
    report.update(message=str(error), error_code=getattr(error, "winerror", None) or getattr(error,"errno",None),
                  elevated=bool(ctypes.windll.shell32.IsUserAnAdmin()))
finally:
    if handle:
        aplicador.close(handle)
Path(sys.argv[2]).write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
