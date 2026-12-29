"""Local hero appearance hooks with reversible class descriptors."""
import gc
import importlib
import json
import sys
import traceback
report = {'ok': False, 'restaurar': RESTORE, 'hero_selecao': HERO_SELECTION, 'lobby_atualizado': 0, 'partida_atualizada': 0, 'falhas': [], 'diagnostico': []}
cross_hero = bool(globals().get('CROSS_HERO', False))
maintain = bool(globals().get('MAINTAIN', False))
report['visual_livre'] = cross_hero
hero_state = getattr(sys, '_local_hero_menu_state', None)

def restore_hooks(state):
    for cls, key, own, original in reversed(state['hooks']):
        if own:
            setattr(cls, key, original)
        elif key in cls.__dict__:
            delattr(cls, key)
    state['hooks'].clear()
    state['forced'] = None
try:
    if RESTORE:
        if hero_state:
            restore_hooks(hero_state)
            delattr(sys, '_local_hero_menu_state')
        report['ok'] = True
    elif (maintain and hero_state and hero_state.get('forced')
          and tuple(map(int, HERO_SELECTION)) == tuple(hero_state['forced'][:2])
          and cross_hero == hero_state.get('cross_hero')
          and callable(hero_state.get('reconcile'))):
        hero_state['reconcile'](report)
        report['hooks'] = len(hero_state['hooks'])
        report['persistencia_ativa'] = True
        report['ok'] = True
    else:
        hero_id, skin_id = map(int, HERO_SELECTION)
        table = importlib.import_module('gclient.data.hero_skin_data').data
        skin_index = {}
        for key, skins in table.items():
            if isinstance(skins, dict):
                for idx, proto in skins.items():
                    try:
                        skin_index[int(proto['skin_item_id'])] = (int(key), idx, proto)
                    except (KeyError, ValueError, TypeError):
                        continue
        found = skin_index.get(skin_id)
        if not found or found[0] != hero_id:
            raise ValueError('Skin nao pertence ao heroi selecionado na tabela do jogo')
        if hero_state is None:
            hero_state = {'hooks': [], 'forced': None}
            sys._local_hero_menu_state = hero_state
        else:
            restore_hooks(hero_state)
        hero_state['forced'] = (hero_id, skin_id, found[1], found[2])
        hero_state['cross_hero'] = cross_hero
        hero_state.pop('last_avatar', None)
        proto_getters = {}
        resolving = set()

        def field(value, key, default=None):
            try:
                return value.get(key, default)
            except (AttributeError, TypeError):
                try:
                    return value[key]
                except (TypeError, KeyError, IndexError):
                    return default

        def clothes_dict(obj):
            value = getattr(obj, 'arm_clothes', None)
            if value is None:
                return {}
            if callable(getattr(value, 'items', None)):
                return dict(value.items())
            return dict(value)
        hero_ids = {entry[0] for entry in skin_index.values()}

        def hero_number(value):
            try:
                number = int(str(value).split('.')[0])
                return number if number in hero_ids else None
            except (TypeError, ValueError):
                return None

        def remember(cls, key, replacement):
            hero_state['hooks'].append((cls, key, key in cls.__dict__, cls.__dict__.get(key)))
            setattr(cls, key, replacement)

        def current_hero(obj):
            if obj is None or id(obj) in resolving:
                return None
            resolving.add(id(obj))
            try:
                clothes = getattr(obj, 'arm_clothes', None)
                raw = field(clothes, 300, field(clothes, '300'))
                try:
                    entry = skin_index.get(int(raw))
                except (TypeError, ValueError):
                    entry = None
                if entry:
                    return entry[0]
                for attr in ('hero_id', 'hero_type'):
                    value = hero_number(getattr(obj, attr, None))
                    if value is not None:
                        return value
                getter = next((proto_getters[c] for c in type(obj).__mro__ if c in proto_getters), None)
                proto = getter(obj) if getter else getattr(obj, 'hero_skin_proto', None)
                if proto is None:
                    method = getattr(obj, 'GetHeroSkinProto', None)
                    if callable(method):
                        proto = method()
                value = hero_number(field(proto, 'id'))
                if value is not None:
                    return value
                try:
                    entry = skin_index.get(int(field(proto, 'skin_item_id')))
                    return entry[0] if entry else None
                except (TypeError, ValueError):
                    return None
            finally:
                resolving.discard(id(obj))

        def applies(obj):
            forced = hero_state['forced']
            return forced is not None and (cross_hero or current_hero(obj) == forced[0])

        def local_avatar():
            Space = importlib.import_module('gclient.framework.entities.space').Space
            owner = getattr(getattr(Space, '_instance', None), 'owner', None)
            return (owner, getattr(owner, 'combat_avatar', None))

        def is_local(obj):
            try:
                return local_avatar()[1] is obj
            except (ImportError, AttributeError):
                return False

        def update_clothes(obj):
            clothes = clothes_dict(obj)
            clothes[300] = hero_state['forced'][1]
            obj.__dict__['arm_clothes'] = clothes
        objects = gc.get_objects()
        seen = set()
        for obj in objects:
            cls = type(obj)
            if cls in seen:
                continue
            if cls.__name__ == 'HallDollShowModel' and hasattr(cls, 'SetHeroSkinAnimInfo'):
                seen.add(cls)
                original = cls.SetHeroSkinAnimInfo

                def anim(self, *args, _original=original, **kwargs):
                    owner = getattr(self, 'owner', None)
                    forced = hero_state['forced']
                    incoming = args[2] if len(args) > 2 else kwargs.get('hero_id')
                    matches = forced and (cross_hero or (incoming == forced[0] if incoming is not None else applies(owner)))
                    if matches and getattr(owner, 'is_main_npc', False):
                        return _original(self, args[0] if args else '', forced[2], forced[0], args[3] if len(args) > 3 else False, args[4] if len(args) > 4 else False, forced[3])
                    return _original(self, *args, **kwargs)
                remember(cls, 'SetHeroSkinAnimInfo', anim)
            elif cls.__name__ == 'Doll':
                prop = next((c.__dict__['hero_skin_proto'] for c in cls.__mro__ if 'hero_skin_proto' in c.__dict__), None)
                if isinstance(prop, property) and prop.fget:
                    seen.add(cls)
                    proto_getters[cls] = prop.fget

                    def get_proto(self, _get=prop.fget):
                        if getattr(self, 'is_main_npc', False) and applies(self):
                            return hero_state['forced'][3]
                        return _get(self)
                    remember(cls, 'hero_skin_proto', property(get_proto, prop.fset, prop.fdel, prop.__doc__))
        try:
            CombatAvatar = importlib.import_module('gclient.gameplay.logic_base.entities.combat_avatar').CombatAvatar
            for name in ('_on_set_arm_clothes', 'InitAvatarModel'):
                original = getattr(CombatAvatar, name, None)
                if not callable(original):
                    continue

                def refresh(self, *args, _original=original, **kwargs):
                    if is_local(self) and applies(self):
                        update_clothes(self)
                    return _original(self, *args, **kwargs)
                remember(CombatAvatar, name, refresh)
            original = getattr(CombatAvatar, 'GetHeroSkinProto', None)
            if callable(original):

                def avatar_proto(self, *args, _original=original, **kwargs):
                    if is_local(self) and applies(self):
                        return hero_state['forced'][3]
                    return _original(self, *args, **kwargs)
                remember(CombatAvatar, 'GetHeroSkinProto', avatar_proto)
        except ImportError as error:
            report['falhas'].append(str(error))
        for obj in objects:
            if type(obj).__name__ != 'HallDollShowModel':
                continue
            owner = getattr(obj, 'owner', None)
            if not getattr(owner, 'is_main_npc', False):
                continue
            actual = current_hero(owner)
            report['diagnostico'].append({'alvo': 'lobby', 'classe': type(owner).__name__, 'heroi_detectado': actual, 'heroi_selecionado': hero_id, 'tipo_arm_clothes': type(getattr(owner, 'arm_clothes', None)).__name__})
            if not applies(owner):
                continue
            try:
                clothes = clothes_dict(owner)
                clothes[300] = skin_id
                owner.ChangeArmClothes(clothes)
                owner.is_show_hero_skin = True
                obj.SetHeroSkinAnimInfo('', found[1], hero_id, False, False, found[2])
                report['lobby_atualizado'] += 1
                for name in ('CheckPlayHeroSkinAnim', 'CheckHeroSkinEffect', 'CheckHeroAttachModel', 'CheckWatchModel'):
                    fn = getattr(owner, name, None)
                    if callable(fn):
                        try:
                            fn(is_reload=True) if name == 'CheckPlayHeroSkinAnim' else fn()
                        except Exception as error:
                            report['falhas'].append(name + ': ' + str(error))
            except Exception as error:
                report['falhas'].append('Lobby: ' + str(error))
        def reconcile(target_report):
            try:
                owner, avatar = local_avatar()
                if avatar is None or not applies(avatar):
                    target_report['aguardando_avatar'] = True
                    return
                selected_skin = hero_state['forced'][1]
                clothes = clothes_dict(avatar)
                actual_skin = field(clothes, 300, field(clothes, '300'))
                try:
                    matches = int(actual_skin) == selected_skin
                except (TypeError, ValueError):
                    matches = False
                if hero_state.get('last_avatar') == id(avatar) and matches:
                    target_report['visual_preservado'] = True
                    return
                update_clothes(avatar)
                if owner is not None:
                    owner.__dict__['arm_clothes'] = dict(avatar.arm_clothes)
                avatar._on_set_arm_clothes(clothes)
                avatar.InitAvatarModel()
                effect = getattr(avatar, 'CheckHeroSkinEffect', None)
                if callable(effect):
                    effect()
                hero_state['last_avatar'] = id(avatar)
                target_report['partida_atualizada'] += 1
            except Exception as error:
                target_report['falhas'].append('Partida: ' + str(error))

        hero_state['reconcile'] = reconcile
        reconcile(report)
        report['persistencia_ativa'] = True
        report['hooks'] = len(hero_state['hooks'])
        report['aplicacao_confirmada'] = bool(report['lobby_atualizado'] or report['partida_atualizada'])
        report['ok'] = True
except BaseException:
    report['erro'] = traceback.format_exc()
    if hero_state and (not RESTORE):
        restore_hooks(hero_state)
    raise
finally:
    with open(RESULT_PATH, 'w', encoding='utf-8') as stream:
        json.dump(report, stream, ensure_ascii=False, indent=2)
