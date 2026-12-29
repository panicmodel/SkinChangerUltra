"""Export cosmetic definition tables without changing game objects."""
import datetime
import importlib
import json
import os
from pathlib import Path


def plain(value, depth=0):
    if value is None or isinstance(value, (str, int, float, bool)):
        return value
    if depth >= 12:
        return {'unserialized_type': type(value).__name__}
    if callable(getattr(value, 'items', None)):
        return {str(key): plain(item, depth + 1) for key, item in value.items()}
    if isinstance(value, (tuple, list, set)):
        return [plain(item, depth + 1) for item in value]
    return {'unserialized_type': type(value).__name__}


report = {'schema': 1, 'ok': False, 'pid': os.getpid(),
          'collected_at': datetime.datetime.now(datetime.timezone.utc).isoformat(),
          'tables': {}, 'errors': {}}
required = ('gun_skin_template_data', 'lobby_item_data', 'equip_data', 'hero_skin_data')
for name in required + ('hero_data', 'unit_model_data'):
    try:
        table = importlib.import_module('gclient.data.' + name).data
        if not callable(getattr(table, 'items', None)):
            raise TypeError('Table has no mapping interface')
        report['tables'][name] = plain(table)
    except Exception as error:
        report['errors'][name] = str(error)
report['ok'] = all(name in report['tables'] and report['tables'][name] for name in required)

# Optional read-only discovery of icon-to-resource tables.
try:
    import pkgutil
    data_package = importlib.import_module('gclient.data')
    names = {info.name for info in pkgutil.iter_modules(getattr(data_package, '__path__', [])) if 'icon' in info.name.lower()}
    names.update(('icon_data', 'icon_config_data', 'ui_icon_data', 'icon_info_data', 'icon_res_data', 'icon_path_data'))
    discovery = {'module_names': sorted(names), 'tables': {}, 'errors': {}}
    wanted = set()
    for item in report['tables'].get('lobby_item_data', {}).values():
        for key in ('icon', 'small_icon_id'):
            if isinstance(item, dict) and item.get(key) is not None:
                wanted.add(str(item[key]))
    for name in sorted(names)[:100]:
        try:
            table = getattr(importlib.import_module('gclient.data.' + name), 'data', None)
            if callable(getattr(table, 'items', None)):
                sample, matches = {}, {}
                for key, value in table.items():
                    key = str(key)
                    if len(sample) < 5:
                        sample[key] = plain(value)
                    if key in wanted and len(matches) < 200000:
                        matches[key] = plain(value)
                discovery['tables'][name] = {'count': len(table), 'sample': sample, 'matches': matches}
        except Exception as error:
            discovery['errors'][name] = str(error)
    report['icon_discovery'] = discovery
except Exception as error:
    report['icon_discovery'] = {'error': str(error)}

destination = Path(DUMP_PATH)
temporary = destination.with_suffix('.tmp')
temporary.write_text(json.dumps(report, ensure_ascii=False), encoding='utf-8')
os.replace(str(temporary), str(destination))
