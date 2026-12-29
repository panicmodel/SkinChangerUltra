"""Merge verified cosmetic definitions with the client's existing catalog."""
import collections
import csv
import hashlib
import io
import json
import msvcrt
import os
from pathlib import Path
import shutil
import unicodedata
import uuid


def normalized(value):
    text = unicodedata.normalize('NFKD', str(value)).casefold()
    return ''.join(char for char in text if char.isalnum())


def read_json(path, default=None):
    return json.loads(path.read_text(encoding='utf-8-sig')) if path.exists() else default


def csv_rows(path):
    with path.open(encoding='utf-8-sig', newline='') as stream:
        reader = csv.DictReader(stream)
        return list(reader.fieldnames), list(reader)


def csv_bytes(fields, rows):
    stream = io.StringIO(newline='')
    writer = csv.DictWriter(stream, fieldnames=fields, extrasaction='ignore')
    writer.writeheader()
    writer.writerows(rows)
    return stream.getvalue().encode('utf-8-sig')


def json_bytes(value):
    return json.dumps(value, ensure_ascii=False, indent=2).encode('utf-8')


def audit(project, rows=None, links=None):
    data = project / 'data'
    if rows is None:
        _, rows = csv_rows(data / 'skins_catalogo.csv')
    if links is None:
        links = read_json(data / 'bridge_targets.json', {})
    wanted = read_json(data / 'novidades_desejadas.json', {})
    index = collections.defaultdict(list)
    categories = {'arma': 'weapon', 'faca': 'melee', 'striker': 'hero'}
    for row in rows:
        category = categories.get(row['categoria'])
        entity = row['arma']
        label = row['nome']
        prefix, separator, suffix = label.partition(' - ')
        skin = suffix if separator and normalized(prefix) == normalized(entity) else label
        index[(category, normalized(entity), normalized(skin))].append(row)
    report = []
    for category, entities in wanted.items():
        for entity, names in entities.items():
            for name in names:
                matches = index.get((category, normalized(entity), normalized(name)), [])
                report.append({'categoria': category, 'alvo': entity, 'skin': name,
                               'item_ids': sorted({r['item_id'] for r in matches}),
                               'vinculada': any(r['item_id'] in links for r in matches),
                               'estado': 'encontrada' if matches else 'pendente'})
    return report


def commit(project, payloads, stamp):
    backup = project / 'backend/catalog_backups' / (stamp[:10] + '_' + uuid.uuid4().hex)
    backup.mkdir(parents=True)
    existed = {}
    for relative, content in payloads.items():
        current = project / relative
        existed[relative] = current.exists()
        if current.exists():
            saved = backup / 'before' / relative
            saved.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(current, saved)
        staged = backup / 'staged' / relative
        staged.parent.mkdir(parents=True, exist_ok=True)
        staged.write_bytes(content)
    changed = []
    try:
        for relative in payloads:
            os.replace(backup / 'staged' / relative, project / relative)
            changed.append(relative)
    except Exception:
        for relative in reversed(changed):
            if existed[relative]:
                os.replace(backup / 'before' / relative, project / relative)
            else:
                (project / relative).unlink()
        raise
    return str(backup)


def update(root, dump_path):
    root = Path(root)
    lock_path = root / 'catalog_update.lock'
    with lock_path.open('a+b') as lock:
        lock.seek(0, 2)
        if not lock.tell():
            lock.write(b'0')
            lock.flush()
        lock.seek(0)
        msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
        try:
            return merge(root, Path(dump_path))
        finally:
            lock.seek(0)
            msvcrt.locking(lock.fileno(), msvcrt.LK_UNLCK, 1)


def merge(root, dump_path):
    dump = read_json(dump_path)
    required = ('gun_skin_template_data', 'lobby_item_data', 'equip_data', 'hero_skin_data')
    if dump.get('schema') != 1 or not dump.get('ok') or any(not dump.get('tables', {}).get(n) for n in required):
        raise ValueError('Coleta incompleta. O catalogo anterior foi preservado.')
    project = root.parent
    data = project / 'data'
    fields, rows = csv_rows(data / 'skins_catalogo.csv')
    if 'novo' not in fields:
        fields.append('novo')
    rows_by_id = collections.defaultdict(list)
    for row in rows:
        rows_by_id[row['item_id']].append(row)
    links = read_json(data / 'bridge_targets.json', {})
    native = read_json(root / 'dump_completo.json', {'skins': []})
    native_pairs = {(int(r['arma_id']), int(r['skin_id'])) for r in native['skins']}
    heroes = read_json(root / 'herois_catalogo.json', {'ok': True, 'skins': []})
    hero_pairs = {(int(r['hero_id']), int(r['skin_id'])) for r in heroes['skins']}
    subtype_fields, subtypes = csv_rows(data / 'skins_armas_novas.csv')
    subtype_ids = {r['item_id'] for r in subtypes}
    image_fields, images = csv_rows(data / 'vinculos_imagens.csv')
    image_by_id = {r['item_id']: r for r in images}
    template_images = {r['template_id']: image_by_id[r['item_id']] for r in rows
                       if r['template_id'] and r['item_id'] in image_by_id
                       and image_by_id[r['item_id']].get('preview_kind') == 'model'}
    melee_map = read_json(root / 'live_melee_map.json', {})
    tables = dump['tables']
    equipment = tables['equip_data']
    gun_equipment = collections.defaultdict(list)
    for key, equip in equipment.items():
        if equip.get('equip_case') == 'Weapon' and equip.get('gun_id') is not None:
            gun_equipment[int(equip['gun_id'])].append(int(key))
    known_names = {normalized(r['arma']): r['arma'] for r in rows if r['arma']}
    added, conflicts, references = [], [], {}
    stamp = dump['collected_at']

    def insert(row, target):
        item = row['item_id']
        old = rows_by_id[item]
        if old:
            expected = (row['categoria'], row['template_id'], row['hero_id'])
            if any((r['categoria'], r['template_id'], r['hero_id']) != expected for r in old):
                conflicts.append({'item_id': item, 'motivo': 'Vinculo existente difere da tabela atual.'})
                return False
        else:
            row['novo'] = '1'
            rows.append(row)
            rows_by_id[item].append(row)
            added.append(row)
        links[item] = target
        if item not in image_by_id and row['template_id'] in template_images:
            image = dict(template_images[row['template_id']], item_id=item)
            images.append(image)
            image_by_id[item] = image
        return True

    for item_key, item in tables['lobby_item_data'].items():
        subtype = item.get('sub_type')
        if subtype not in (510, 520, 530, 540, 550, 560, 201, 202, 203, 204, 205, 206, 207, 208, 209, 210):
            continue
        if item.get('use_code') == 'AddItemTime':
            continue
        template_id = (item.get('guise') or {}).get('template_id')
        template = tables['gun_skin_template_data'].get(str(template_id))
        name = item.get('name', '')
        if not template or not name or '占位' in name or 'placeholder' in name.casefold():
            continue
        if subtype in (510, 520, 530, 540, 550):
            choices = gun_equipment.get(template.get('gun_id'), [])
            if len(choices) != 1:
                continue
            equip_id, category, kind = choices[0], 'arma', 'weapon'
            group = equip_id
        else:
            equip_id = template.get('replace_equip_id')
            equip = equipment.get(str(equip_id), {})
            if equip.get('equip_case') not in ('Melee', 'Heirloom'):
                continue
            category, kind, group = 'faca', 'weapon', 888888
        entity = name.partition(' - ')[0] if ' - ' in name else equipment[str(equip_id)].get('name', '')
        if not entity:
            continue
        entity = known_names.get(normalized(entity), entity)
        row = dict.fromkeys(fields, '')
        row.update(item_id=str(item_key), template_id=str(template_id), categoria=category,
                   arma=entity, nome=name, equip_id=str(equip_id), level='-1', variant_set='-1',
                   variant_label='Item ' + str(item_key), fonte_data='live_game_dump',
                   primeiro_visto=stamp, data=stamp[:10], family='live:' + str(template_id))
        if not insert(row, {'kind': kind, 'group': group, 'skin': int(template_id)}):
            continue
        references[str(item_key)] = {key: item[key] for key in ('icon', 'small_icon_id') if key in item}
        if category == 'faca':
            melee_map[str(template_id)] = int(equip_id)
        if str(item_key) not in subtype_ids:
            subtypes.append({'template_id': str(template_id), 'item_id': str(item_key),
                             'arma': entity, 'nome': name, 'sub_type': str(subtype)})
            subtype_ids.add(str(item_key))
        if (group, int(template_id)) not in native_pairs:
            native['skins'].append({'arma_id': group, 'arma_nome': entity, 'skin_id': int(template_id),
                                    'nomes_extraidos': [name], 'fonte': 'live_game_dump'})
            native_pairs.add((group, int(template_id)))

    for hero_id, definitions in tables['hero_skin_data'].items():
        for local_index, proto in definitions.items():
            item_id = proto.get('skin_item_id')
            item = tables['lobby_item_data'].get(str(item_id), {})
            hero = tables.get('hero_data', {}).get(str(hero_id), {})
            entity = hero.get('hero_name') or ('Heroi ' + str(hero_id))
            name = item.get('name') or (entity + ' - Skin ' + str(item_id))
            if not item_id or '占位' in name or 'placeholder' in name.casefold():
                continue
            row = dict.fromkeys(fields, '')
            row.update(item_id=str(item_id), categoria='striker', arma=entity, nome=name,
                       hero_id=str(hero_id), hero_skin_id=str(local_index),
                       level='-1', variant_set='-1', fonte_data='live_game_dump',
                       primeiro_visto=stamp, data=stamp[:10])
            if not insert(row, {'kind': 'hero', 'group': int(hero_id), 'skin': int(item_id)}):
                continue
            references[str(item_id)] = {key: proto[key] for key in ('no_bg_skin_icon', 'hero_medium_icon') if key in proto}
            if (int(hero_id), int(item_id)) not in hero_pairs:
                heroes['skins'].append({'hero_id': int(hero_id), 'hero_nome': entity,
                                        'skin_id': int(item_id), 'nome': name, 'indice_local': str(local_index)})
                hero_pairs.add((int(hero_id), int(item_id)))

    added.sort(key=lambda row: (row['categoria'], normalized(row['arma']), row['nome'], int(row['item_id'])))
    wanted = audit(project, rows, links)
    report = {'ok': True, 'coletado_em': stamp, 'dump_sha256': hashlib.sha256(dump_path.read_bytes()).hexdigest(),
              'adicionadas': len(added), 'categorias': dict(collections.Counter(r['categoria'] for r in added)),
              'lista_solicitada': wanted, 'conflitos': conflicts,
              'referencias_imagens': references,
              'novas_sem_miniatura': [r['item_id'] for r in added if r['item_id'] not in image_by_id]}
    payloads = {'data/skins_catalogo.csv': csv_bytes(fields, rows),
                'data/skins_armas_novas.csv': csv_bytes(subtype_fields, subtypes),
                'data/vinculos_imagens.csv': csv_bytes(image_fields, images),
                'data/novas_skins.csv': csv_bytes(fields, added),
                'data/bridge_targets.json': json_bytes(links),
                'data/novidades_relatorio.json': json_bytes(report),
                'backend/dump_completo.json': json_bytes(native),
                'backend/herois_catalogo.json': json_bytes(heroes),
                'backend/live_melee_map.json': json_bytes(melee_map)}
    report['backup'] = commit(project, payloads, stamp)
    return report
