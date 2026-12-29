import json
import pathlib
import sys
import tempfile
import types
from unittest.mock import patch

SOURCE = pathlib.Path(__file__).resolve().parents[1] / 'SkinChangerRebuild/runtime_overrides/hero_runtime.py'
CODE = compile(SOURCE.read_text(encoding='utf-8'), str(SOURCE), 'exec')


class CombatAvatar:
    def __init__(self):
        self.hero_id = 102
        self.arm_clothes = {300: 2222}
        self.reloads = 0

    def _on_set_arm_clothes(self, previous):
        pass

    def InitAvatarModel(self):
        self.reloads += 1

    def GetHeroSkinProto(self):
        return {'id': 102, 'skin_item_id': 2222}


class Space:
    _instance = types.SimpleNamespace(owner=None)


def module(name, **values):
    result = types.ModuleType(name)
    result.__dict__.update(values)
    return result


modules = {
    'gclient.data.hero_skin_data': module('gclient.data.hero_skin_data', data={
        101: {0: {'id': 101, 'skin_item_id': 1111}},
        102: {0: {'id': 102, 'skin_item_id': 2222}},
    }),
    'gclient.framework.entities.space': module('gclient.framework.entities.space', Space=Space),
    'gclient.gameplay.logic_base.entities.combat_avatar': module(
        'gclient.gameplay.logic_base.entities.combat_avatar', CombatAvatar=CombatAvatar),
}

original = CombatAvatar.InitAvatarModel
with tempfile.TemporaryDirectory() as temporary, patch.dict(sys.modules, modules), patch('gc.get_objects', return_value=[]):
    result = pathlib.Path(temporary) / 'result.json'

    def run(maintain=False, restore=False, selection=(101, 1111), cross=True):
        exec(CODE, {'HERO_SELECTION': selection, 'RESTORE': restore,
                    'RESULT_PATH': str(result), 'CROSS_HERO': cross, 'MAINTAIN': maintain})
        report = json.loads(result.read_text(encoding='utf-8'))
        assert report['ok'] and not report['falhas'], report
        return report

    assert run()['aguardando_avatar']
    first = CombatAvatar()
    first.InitAvatarModel()  # The scene has not assigned its local avatar yet.
    Space._instance.owner = types.SimpleNamespace(combat_avatar=first)
    assert run(maintain=True)['partida_atualizada'] == 1
    assert first.arm_clothes[300] == 1111 and first.reloads == 2
    assert run(maintain=True)['visual_preservado']
    assert first.reloads == 2

    second = CombatAvatar()
    Space._instance.owner = types.SimpleNamespace(combat_avatar=second)
    assert run(maintain=True)['partida_atualizada'] == 1
    assert second.arm_clothes[300] == 1111 and second.reloads == 1
    assert first.reloads == 2
    remote = CombatAvatar()
    remote.InitAvatarModel()
    assert remote.arm_clothes[300] == 2222

    second.arm_clothes = {300: 2222}
    assert run(maintain=True)['partida_atualizada'] == 1
    assert second.reloads == 2 and second.arm_clothes[300] == 1111
    Space._instance.owner = None
    assert run(maintain=True)['aguardando_avatar']

    run(restore=True)
    assert CombatAvatar.InitAvatarModel is original
    assert not hasattr(sys, '_local_hero_menu_state')
    # A new game interpreter has no previous state, so maintenance reinstalls it.
    assert run(maintain=True)['persistencia_ativa']
    run(restore=True)

print('PASS: late local avatar, next match, reset appearance, no redundant reload, remote isolation, restore and fresh runtime.')
