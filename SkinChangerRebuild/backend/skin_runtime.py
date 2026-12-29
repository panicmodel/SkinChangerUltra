"""Executado no interpretador do jogo pelo aplicador; nao executar isoladamente."""
import gc
import json
import sys
import traceback
result = {'ok': False, 'restaurar': RESTORE, 'selecao': SELECTION, 'atualizados': 0, 'falhas_refresh': []}
try:
    from gclient.gameplay.logic_base.equips.weapon_case import WeaponCase
    from gclient.gameplay.logic_base.equips.equip_case import EquipCaseFactory
    state = getattr(sys, '_local_skin_menu_state', None)
    if state is None:
        state = {'selection': {}, 'original_change': WeaponCase.ChangeWeaponGuise, 'original_init': WeaponCase.InitWeapon, 'create_descriptor': EquipCaseFactory.__dict__.get('Create'), 'original_create': EquipCaseFactory.Create}
        sys._local_skin_menu_state = state
    if RESTORE:
        state['selection'].clear()
        WeaponCase.ChangeWeaponGuise = state['original_change']
        WeaponCase.InitWeapon = state['original_init']
        descriptor = state['create_descriptor']
        if descriptor is None:
            if 'Create' in EquipCaseFactory.__dict__:
                delattr(EquipCaseFactory, 'Create')
        else:
            EquipCaseFactory.Create = descriptor
        delattr(sys, '_local_skin_menu_state')
    else:
        KNIFE_MAP = {101: 33, 132: 128, 133: 89, **{i: 33 for i in range(10000001, 10000012)}, **{i: 33 for i in range(11000001, 11000007)}, 11000007: 97, 11000008: 99, 11000009: 97, 11000010: 99, 11000011: 99, 11000012: 99, 11000013: 97, 11000014: 127, 11000015: 132, 11000016: 137, 11000017: 127, 11000018: 589, **{i: 130 for i in (20000001, 21000001, 21000002, 21000003, 21000004, 21000009, 21000010)}, **{i: 107 for i in (21000007, 21000008, 21000011)}, 21000006: 33, **{i: 128 for i in (31000001, 31000002, 31000003, 31000004, 31000005, 31000010, 31000011, 31000012, 31000019)}, **{i: 112 for i in (31000006, 31000007, 31000008)}, **{i: 584 for i in (31000014, 31000015, 31000016, 31000017)}, **{i: 89 for i in range(41000001, 41000005)}, **{i: 104 for i in (51000001, 51000003, 51000004, 51000006, 51000007, 51000008)}, 91000001: 141, 91000002: 147, 331100001: 103}
        knife_wids = {33, 97, 99, 127, 137, 132, 112, 589, 584, 130, 107, 141, 86, 89, 104, 147, 128}
        # 331100001 pertence a Kar98 (equipamento 103), nao ao slot de facas.
        KNIFE_MAP.pop(331100001, None)
        extra_melee = dict(globals().get('EXTRA_MELEE_MAP', {}))
        from pathlib import Path
        live_melee_path = Path(RESULT_PATH).parent / 'live_melee_map.json'
        if live_melee_path.is_file():
            live_melee = json.loads(live_melee_path.read_text(encoding='utf-8'))
            extra_melee.update({int(skin): int(equip) for skin, equip in live_melee.items()})
        extra_melee.pop(331100001, None)
        for sid, wid in extra_melee.items():
            if sid not in KNIFE_MAP:
                KNIFE_MAP[sid] = wid
        knife_wids.update(KNIFE_MAP.values())
        knife_wids.discard(103)
        state['melee_map'] = dict(KNIFE_MAP)
        equipment_aliases = {4: 15, 64: 76}
        for old_id, equip_id in equipment_aliases.items():
            if old_id in state['selection']:
                state['selection'][equip_id] = state['selection'].pop(old_id)
        resolved_selection = {equipment_aliases.get(wid, wid): skin for wid, skin in SELECTION.items()}
        state['selection'].update(resolved_selection)
        result['equipamentos_resolvidos'] = resolved_selection

        def selected_skin(obj):
            wid = getattr(obj, 'weapon_id', getattr(obj, 'gun_id', None))
            known_extra_guise = any((getattr(obj, key, None) in extra_melee for key in ('skin_id', 'guise_id')))
            if wid in knife_wids or known_extra_guise:
                return state['selection'].get(888888, state['selection'].get(wid))
            return state['selection'].get(wid)

        def change(self, guise_id, *args, **kwargs):
            skin = selected_skin(self)
            return state['original_change'](self, skin if skin is not None else guise_id, *args, **kwargs)

        def init(self, *args, **kwargs):
            value = state['original_init'](self, *args, **kwargs)
            skin = selected_skin(self)
            if skin is not None:
                state['original_change'](self, skin, True, True, skin, True)
            return value

        def create(wid, *args, **kwargs):
            try:
                wid = int(wid)
            except (TypeError, ValueError):
                pass
            is_knife = wid in knife_wids or (len(args) > 4 and args[4] in KNIFE_MAP)
            if wid == 16 and args:
                try:
                    from gclient.framework.entities.space import Space
                    local_owner = getattr(getattr(Space, '_instance', None), 'owner', None)
                    local_avatar = getattr(local_owner, 'combat_avatar', None)
                    is_knife = local_avatar is not None and args[0] is local_avatar
                except (ImportError, AttributeError):
                    pass
            skin = state['selection'].get(888888 if is_knife else wid)
            if skin is not None:
                args = list(args)
                if len(args) > 3:
                    args[3] = skin
                if len(args) > 4:
                    args[4] = skin
                variant_spec = getattr(sys, '_local_raze_variant_spec', None)
                if variant_spec and skin == variant_spec.get('template_id', 91000004):
                    if len(args) > 3:
                        args[3] = None
                    if len(args) > 6:
                        extra = dict(args[6] or {})
                        extra['attrs'] = dict(variant_spec['attrs'])
                        args[6] = extra
                if is_knife and skin in KNIFE_MAP:
                    wid = KNIFE_MAP[skin]
                    if len(args) > 2 and isinstance(args[2], int):
                        args[2] = wid
            value = state['original_create'](wid, *args, **kwargs)
            spec = getattr(sys, '_local_raze_variant_spec', None)
            if spec and value is not None and (getattr(value, 'guise_id', None) == spec.get('template_id', 91000004)) and callable(getattr(value, '_SetHeirloomAttrs', None)):
                try:
                    from gclient.framework.entities.space import Space
                    owner = getattr(getattr(Space, '_instance', None), 'owner', None)
                    if getattr(value, 'owner', None) is getattr(owner, 'combat_avatar', None):
                        value.SetCurLevel(spec['level'])
                        value._SetHeirloomAttrs(spec['attrs'])
                except (ImportError, AttributeError):
                    pass
            if skin is not None and value is not None:
                for attr in ('skin_id', 'guise_id'):
                    if hasattr(value, attr):
                        try:
                            artifact = spec and skin == spec.get('template_id', 91000004)
                            setattr(value, attr, None if artifact and attr == 'skin_id' else skin)
                        except (AttributeError, TypeError):
                            pass
            return value
        WeaponCase.ChangeWeaponGuise = change
        WeaponCase.InitWeapon = init
        EquipCaseFactory.Create = staticmethod(create)
    for obj in gc.get_objects():
        try:
            if isinstance(obj, WeaponCase) and getattr(obj, 'is_using', False):
                if not RESTORE and selected_skin(obj) is None:
                    continue
                obj.InitWeapon()
                refresh = getattr(obj, 'RefreshGuiseEffect', None)
                if refresh:
                    refresh()
                result['atualizados'] += 1
                wid = str(getattr(obj, 'weapon_id', getattr(obj, 'gun_id', 'unknown')))
                counts = result.setdefault('atualizados_por_equipamento', {})
                counts[wid] = counts.get(wid, 0) + 1
        except Exception as error:
            if len(result['falhas_refresh']) < 20:
                result['falhas_refresh'].append(str(error))
    result['ok'] = True
except BaseException:
    result['erro'] = traceback.format_exc()
    raise
finally:
    with open(RESULT_PATH, 'w', encoding='utf-8') as stream:
        json.dump(result, stream, ensure_ascii=False, indent=2)
