"""JSON bridge between the native interface and the existing application layer."""
import json
from pathlib import Path
import sys
import traceback
import ctypes
import time
import uuid
ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

def validate_batch(selection):
    from extra_catalog import append_weapons
    if not isinstance(selection, dict) or not selection:
        raise ValueError('Nenhuma skin pre-selecionada para aplicar.')
    catalog = append_weapons(json.loads((ROOT / 'dump_completo.json').read_text(encoding='utf-8')))
    valid = {(int(row['arma_id']), int(row['skin_id'])) for row in catalog['skins']}
    normalized = {}
    for group, skin in selection.items():
        group, skin = (int(group), int(skin))
        if (group, skin) not in valid:
            raise ValueError(f'Selecao fora do catalogo: arma {group}, skin {skin}.')
        if group in normalized:
            raise ValueError(f'Arma repetida na selecao: {group}.')
        normalized[group] = skin
    return normalized

def raze_script(api, level, variant, color_set=None, template_id=91000004):
    if color_set is None:
        raise ValueError('Escolha uma cor para o artefato antes de aplicar.')
    catalog = json.loads((ROOT / 'heirloom_catalog.json').read_text(encoding='utf-8'))
    if str(int(template_id)) not in catalog or str(int(level)) + ':' + str(int(variant)) not in catalog[str(int(template_id))]['styles']:
        raise ValueError('Modelo/nivel de artefato fora do catalogo.')
    values = {'RESTORE': False, 'LEVEL': int(level), 'VARIANT': int(variant), 'COLOR_SET': int(color_set), 'HEIRLOOM_ID': int(template_id), 'ARTIFACT_CATALOG': catalog, 'RAZE_RESULT_PATH': str(ROOT / 'raze_resultado.json')}
    return api.isolated_script((ROOT / 'raze_common.py').read_text(encoding='utf-8') + '\n' + (ROOT / 'raze_runtime.py').read_text(encoding='utf-8'), values)

def camera_operation(api, operation):
    if operation not in ('enable', 'disable', 'status', 'toggle'):
        raise ValueError('Operacao de camera invalida.')
    result_file = ROOT / ('camera_estado_' + uuid.uuid4().hex + '.json')
    profile = json.loads((ROOT / 'camera_profile.json').read_text(encoding='utf-8'))
    source = (ROOT / 'camera_runtime.py').read_text(encoding='utf-8')
    api.run_script(api.isolated_script(source, {'CAMERA_PROFILE': profile, 'CAMERA_ACTION': operation, 'CAMERA_RESULT': str(result_file)}))
    deadline = time.monotonic() + 20
    while time.monotonic() < deadline:
        if result_file.is_file():
            try:
                return json.loads(result_file.read_text(encoding='utf-8'))
            except json.JSONDecodeError:
                pass
        time.sleep(0.1)
    raise TimeoutError('O jogo nao confirmou a operacao de camera em 20 s.')

def main():
    import aplicador as api
    profile = json.loads((ROOT / 'perfil_build.json').read_text(encoding='utf-8'))
    api.FUNCTIONS = {name: int(entry['rva'], 0) for name, entry in profile['funcoes'].items()}
    from catalog_names import enrich_catalog
    from extra_catalog import append_heroes
    import extension_backend
    extension_backend.MODULES = ('items', 'sky')
    request_path, result_path = map(Path, sys.argv[1:3])
    request = json.loads(request_path.read_text(encoding='utf-8'))
    result = {'ok': False}
    try:
        action = request['action']
        if request.get('operation') in ('diagnostic', 'collect'):
            raise ValueError('Operacao indisponivel na edicao cliente.')
        if action == 'camera':
            report = camera_operation(api, request.get('operation', 'status'))
            result.update(ok=report.get('ok', False), camera_enabled=report.get('camera_enabled', False), message=report.get('message', 'Camera sem resposta.'), details=report)
        elif action == 'extension':
            report = extension_backend.run(api, ROOT, request.get('operation', 'apply'), request.get('params'))
            state = report.get('state', 'error')
            labels = {'applied': 'Aplicacao confirmada pelo adaptador.', 'queued': 'Escolha salva; aguardando cena, modelo ou recurso.', 'armed': 'Substituicao visual preparada.', 'resources_pending': 'Aguardando recursos do jogo.', 'preview': 'Previa visual solicitada.', 'restored': 'Overrides removidos.', 'ready': 'Diagnostico atualizado.'}
            result.update(ok=report.get('ok', False), state=state, message=report.get('message') or report.get('error') or labels.get(state, state), details=report)
        elif action in ('catalog_dump', 'catalog_update'):
            dump_path = ROOT / 'sessions' / ('catalog_' + uuid.uuid4().hex + '.json')
            dump_path.parent.mkdir(parents=True, exist_ok=True)
            payload = (ROOT / 'catalog_dump_runtime.py').read_text(encoding='utf-8')
            api.run_script(api.isolated_script(payload, {'DUMP_PATH': str(dump_path)}))
            report = json.loads(dump_path.read_text(encoding='utf-8'))
            result.update(ok=report.get('ok', False), message='Catalogo coletado.' if report.get('ok') else
                          'Coleta incompleta; catalogo atual preservado.', dump_path=str(dump_path),
                          tables={key: len(value) for key, value in report.get('tables', {}).items()},
                          errors=report.get('errors', {}))
            if action == 'catalog_update' and report.get('ok'):
                import catalog_update
                updated = catalog_update.update(ROOT, dump_path)
                result.update(ok=True, catalog_changed=True, added=updated['adicionadas'],
                              message=f"Catalogo atualizado: {updated['adicionadas']} registros adicionados.",
                              report_path=str(ROOT.parent / 'data/novidades_relatorio.json'))
        elif action == 'sync':
            api.run_script(api.catalog_script())
            path = ROOT / 'herois_catalogo.json'
            catalog = enrich_catalog(append_heroes(json.loads(path.read_text(encoding='utf-8'))))
            if not catalog.get('ok'):
                raise RuntimeError(catalog.get('erro', 'Falha na leitura dos herois'))
            path.write_text(json.dumps(catalog, ensure_ascii=False, indent=2), encoding='utf-8')
            result.update(ok=True, message=f"{len(catalog['skins'])} skins de herois carregadas.")
        elif action == 'raze_colors':
            payload = (ROOT / 'raze_common.py').read_text(encoding='utf-8') + '\n' + (ROOT / 'raze_colors_runtime.py').read_text(encoding='utf-8')
            catalog = json.loads((ROOT / 'heirloom_catalog.json').read_text(encoding='utf-8'))
            api.run_script(api.isolated_script(payload, {'ARTIFACT_CATALOG': catalog, 'COLORS_PATH': str(ROOT / 'raze_cores.json')}))
            palette = json.loads((ROOT / 'raze_cores.json').read_text(encoding='utf-8'))
            result.update(ok=palette.get('ok', False), message=f"Cores atualizadas: {len(palette.get('families', {}))} artefatos com tabelas disponiveis.")
        elif action == 'restore':
            camera_report = camera_operation(api, 'disable')
            if not camera_report.get('ok'):
                raise RuntimeError(camera_report.get('message', 'Falha ao restaurar a camera.'))
            restored = extension_backend.run(api, ROOT, 'restore')
            if not restored.get('ok'):
                raise RuntimeError(restored.get('error', 'Falha na restauracao de cosmeticos.'))
            api.run_script(api.make_script({}, True) + api.hero_script(restore=True))
            result.update(ok=True, camera_enabled=False, message='Metodos originais restaurados.')
        elif action == 'apply_all':
            selection = validate_batch(request.get('selection'))
            extras = request.get('extras', {})
            if not isinstance(extras, dict) or any((key not in extension_backend.ALLOWED_CATEGORIES for key in extras)):
                raise ValueError('Selecao adicional invalida.')
            catalog = extension_backend.read(ROOT / 'colecao_cosmeticos.json', [])
            for category, item in extras.items():
                if not any((row['category'] == category and int(row['id']) == int(item) for row in catalog)):
                    raise ValueError('Kit/ceu fora do catalogo.')
            artifact_catalog = json.loads((ROOT / 'heirloom_catalog.json').read_text(encoding='utf-8'))
            includes_raze = str(selection.get(888888)) in artifact_catalog
            normal = {key: value for key, value in selection.items() if not (includes_raze and key == 888888)}
            source = api.make_script(normal)
            if includes_raze:
                choice = request.get('raze', {'level': 1, 'variant': 0, 'color_set': 0})
                source += raze_script(api, choice['level'], choice['variant'], choice.get('color_set'), selection[888888])
            api.run_script(source)
            report = json.loads((ROOT / 'aplicacao_resultado.json').read_text(encoding='utf-8'))
            if not report.get('ok'):
                raise RuntimeError(report.get('erro', 'Aplicacao em lote falhou.'))
            updated = report.get('atualizados', 0)
            failures = len(report.get('falhas_refresh', []))
            extra_reports = {}
            for category, item in extras.items():
                try:
                    extra_reports[category] = extension_backend.run(api, ROOT, 'apply', {'category': category, 'id': int(item)})
                except Exception as error:
                    extra_reports[category] = {'ok': False, 'state': 'error', 'error': str(error)}
            report['extras'] = extra_reports
            extra_failures = sum((not row.get('ok') for row in extra_reports.values()))
            pending = sum((row.get('ok') and row.get('state') != 'applied' for row in extra_reports.values()))
            message = f'{updated} armas atualizadas; {failures} falhas de atualizacao.'
            if extras:
                message += f' Extras: {pending} aguardando cena/recursos; {extra_failures} falhas.'
            result.update(ok=not extra_failures, message=message, details=report)
        elif action == 'apply':
            if request.get('variant', -1) >= 0:
                if int(request['group']) != 888888:
                    raise ValueError('Selecao de variante nao corresponde a corpo a corpo')
                source = api.make_script({}) + raze_script(api, request['level'], request['variant'], request.get('color_set'), int(request['skin']))
                api.run_script(source)
                report = json.loads((ROOT / 'raze_resultado.json').read_text(encoding='utf-8'))
                result.update(ok=report.get('ok', False), message=f"{report.get('artefato', 'Artefato')} {report.get('tema', '')} {report.get('cor', '')} LV{report.get('nivel', '')}: {report.get('atualizados', 0)} modelos atualizados.", details=report)
            elif request['kind'] == 'hero':
                payload = (ROOT / 'hero_runtime.py').read_text(encoding='utf-8')
                source = api.isolated_script(payload, {'HERO_SELECTION': (int(request['group']), int(request['skin'])), 'RESTORE': False, 'RESULT_PATH': str(ROOT / 'heroi_resultado.json'), 'CROSS_HERO': bool(request.get('cross_hero', False)), 'MAINTAIN': bool(request.get('maintain', False))})
                api.run_script(source)
                report = json.loads((ROOT / 'heroi_resultado.json').read_text(encoding='utf-8'))
                updated = report.get('lobby_atualizado', 0) + report.get('partida_atualizada', 0)
                result.update(ok=bool(report.get('ok')), state='updated' if updated else 'queued',
                              message=f'Heroi: {updated} modelos atualizados; persistencia ativa.' if updated else
                              'Selecao do heroi mantida; aguardando o avatar da partida.', details=report)
            else:
                api.run_script(api.make_script({int(request['group']): int(request['skin'])}))
                if int(request['group']) == 888888:
                    report = json.loads((ROOT / 'melee_slot_resultado.json').read_text(encoding='utf-8'))
                    result.update(ok=report.get('ok', False), message=f"Corpo a corpo: {report.get('convertidos', 0)} punhos convertidos. {report.get('status', '')}", details=report)
                else:
                    report = json.loads((ROOT / 'aplicacao_resultado.json').read_text(encoding='utf-8'))
                    if not report.get('ok'):
                        raise RuntimeError(report.get('erro', 'Falha ao aplicar a skin.'))
                    counts = report.get('atualizados_por_equipamento', {})
                    updated = sum(int(counts.get(str(group), 0))
                                  for group in report.get('equipamentos_resolvidos', {}))
                    result.update(ok=True, state='updated' if updated else 'queued',
                                  message=f'{updated} modelos atualizados; confira o visual.' if updated else
                                  'Escolha salva; equipe a arma para atualizar o visual.', details=report)
        else:
            raise ValueError('Acao desconhecida')
    except Exception as error:
        result.update(message=str(error), traceback=traceback.format_exc())
        if isinstance(error, OSError) and error.errno == 5:
            elevated = bool(ctypes.windll.shell32.IsUserAnAdmin())
            result['requires_admin'] = not elevated
            result['message'] = 'Permissao insuficiente. Reabra o menu como administrador.' if not elevated else 'Acesso ao jogo negado mesmo como administrador. Elevacao nao resolveu o bloqueio.'
            result['details'] = {'error_code': 5, 'elevated': elevated}
    result_path.write_text(json.dumps(result, ensure_ascii=False), encoding='utf-8')
if __name__ == '__main__':
    main()
