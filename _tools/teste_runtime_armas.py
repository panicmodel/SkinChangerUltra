"""Regressao isolada: objetos simulados; nenhum processo do jogo e aberto."""
import json
from pathlib import Path
import sys
import tempfile
import types

source=Path(__file__).resolve().parents[1]/"SkinChangerRebuild/runtime_overrides/skin_runtime.py"

class WeaponCase:
    def __init__(self,wid):
        self.weapon_id=wid;self.is_using=True;self.changes=[];self.init_count=0
    def InitWeapon(self,*args,**kwargs):
        self.init_count+=1
    def ChangeWeaponGuise(self,skin,*args,**kwargs):
        self.changes.append(skin);return skin
    def RefreshGuiseEffect(self):
        pass

class EquipCaseFactory:
    @staticmethod
    def Create(wid,*args,**kwargs):
        obj=WeaponCase(wid);obj.received=args;return obj

module=types.ModuleType("gclient.gameplay.logic_base.equips.weapon_case");module.WeaponCase=WeaponCase
sys.modules[module.__name__]=module
module=types.ModuleType("gclient.gameplay.logic_base.equips.equip_case");module.EquipCaseFactory=EquipCaseFactory
sys.modules[module.__name__]=module
kar,glock,knife,other=[WeaponCase(wid) for wid in (103,15,33,40)]
fake_gc=types.ModuleType("gc");fake_gc.get_objects=lambda:[kar,glock,knife,other]
sys.modules["gc"]=fake_gc
native_init=WeaponCase.InitWeapon
native_change=WeaponCase.ChangeWeaponGuise
with tempfile.TemporaryDirectory() as temporary:
    result_path=Path(temporary)/"result.json"
    (Path(temporary)/"live_melee_map.json").write_text(json.dumps({51000009:95,331100001:103}),encoding="utf-8")
    scope={"RESTORE":False,"SELECTION":{888888:91000004,103:331199007,4:41199004},
           "EXTRA_MELEE_MAP":{331100001:103},"RESULT_PATH":str(result_path)}
    exec(compile(source.read_text(encoding="utf-8"),str(source),"exec"),scope)
    report=json.loads(result_path.read_text(encoding="utf-8"))
    assert report["ok"]
    assert kar.changes[-1]==331199007
    assert glock.changes[-1]==41199004
    assert knife.changes[-1]==91000004
    assert not other.changes and other.init_count==0
    assert report["atualizados_por_equipamento"]=={"103":1,"15":1,"33":1}
    assert 331100001 not in sys._local_skin_menu_state["melee_map"]
    assert sys._local_skin_menu_state["melee_map"][51000009]==95
    created=EquipCaseFactory.Create(103,None,None,103,331100001,331100001)
    assert created.weapon_id==103
    assert created.received[3]==331199007 and created.received[4]==331199007
    created=EquipCaseFactory.Create(15,None,None,15,41100001,41100001)
    assert created.received[3]==41199004 and created.received[4]==41199004
    scope["SELECTION"]={888888:51000009}
    exec(compile(source.read_text(encoding="utf-8"),str(source),"exec"),scope)
    created=EquipCaseFactory.Create(33,None,None,33,11000001,11000001)
    assert created.weapon_id==95 and created.received[3]==51000009
    scope["RESTORE"]=True
    exec(compile(source.read_text(encoding="utf-8"),str(source),"exec"),scope)
    assert WeaponCase.InitWeapon is native_init
    assert WeaponCase.ChangeWeaponGuise is native_change
print("OK: Kar98 separada de facas, Glock alias 4->15, atualizacao seletiva e restauracao dos hooks.")
