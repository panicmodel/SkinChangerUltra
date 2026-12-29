import hashlib
import json
from pathlib import Path
import shutil
import sys
import tempfile
from unittest.mock import patch

PROJECT = Path(__file__).resolve().parents[1] / 'SkinChangerRebuild'
sys.path.insert(0, str(PROJECT / 'runtime_overrides'))
import catalog_update

dump = PROJECT.parent / 'Coletas/catalogo_jogo.json'
assert len(catalog_update.audit(PROJECT)) == 40
assert all(row['vinculada'] for row in catalog_update.audit(PROJECT))
with tempfile.TemporaryDirectory() as temporary:
    project = Path(temporary)
    shutil.copytree(PROJECT / 'data', project / 'data')
    backend = project / 'backend'
    backend.mkdir()
    for name in ('dump_completo.json', 'herois_catalogo.json', 'live_melee_map.json'):
        shutil.copy2(PROJECT / 'backend' / name, backend / name)
    result = catalog_update.update(backend, dump)
    assert result['adicionadas'] == 0
    assert all(row['vinculada'] for row in result['lista_solicitada'])
    _, rows = catalog_update.csv_rows(project / 'data/skins_catalogo.csv')
    assert sum(row.get('novo') == '1' for row in rows) == 211

    def hashes():
        paths = list((project / 'data').glob('*')) + list(backend.glob('*.json'))
        return {str(p.relative_to(project)): hashlib.sha256(p.read_bytes()).hexdigest()
                for p in paths if p.is_file()}

    before = hashes()
    broken = project / 'incomplete.json'
    broken.write_text(json.dumps({'ok': False, 'schema': 1}), encoding='utf-8')
    try:
        catalog_update.update(backend, broken)
        raise AssertionError('incomplete dump accepted')
    except ValueError:
        pass
    assert hashes() == before

    replace = catalog_update.os.replace
    counter = 0

    def interrupted(source, destination):
        global counter
        counter += 1
        if counter == 4:
            raise OSError('simulated interrupted commit')
        return replace(source, destination)

    with patch.object(catalog_update.os, 'replace', side_effect=interrupted):
        try:
            catalog_update.update(backend, dump)
            raise AssertionError('interrupted commit accepted')
        except OSError:
            pass
    assert hashes() == before
print('PASS: 40 requested combinations, 211 new flags, idempotence, incomplete collection, transaction rollback.')
