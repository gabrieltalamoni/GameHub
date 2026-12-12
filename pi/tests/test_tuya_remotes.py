"""Verificações sem hardware para catálogo privado e limites de envio Tuya."""
import ast
import copy
import importlib.util
import json
from pathlib import Path
import sys
import threading
import types
import unittest
from unittest.mock import Mock, patch

ROOT = Path(__file__).resolve().parent.parent / 'gamehub'
store = types.ModuleType('store')
store.load_json = lambda name, default: copy.deepcopy(default)
sys.modules['store'] = store
spec = importlib.util.spec_from_file_location('tuya_remotes_test', ROOT / 'tuya.py')
tuya = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tuya)


class RemoteTests(unittest.TestCase):
    def setUp(self):
        self.cfg = {'tuya_id': 'exemplo', 'tuya_secret': 'segredo-de-teste'}
        tuya.state.update(ok=True, at=tuya.time.time(), devices=[
            {'id': 'hub', 'cat': 'wnykq', 'name': 'Controle Universal', 'online': True}])
        tuya._remote_attempt = 0
        tuya._remote_config = ''
        tuya._remote_keys = {}
        tuya.remote_state.update(ok=False, err='', message='', devices=[], at=0)
        self.calls = []
        self.fail = False
        self.results = {
            '/v2.0/infrareds/hub/remotes': [
                {'remote_id': 'learn', 'remote_name': '  LED  Hexagonal ', 'category_id': 999},
                {'remote_id': 'lib', 'remote_name': 'Led total', 'category_id': '10'},
                {'remote_id': 'gate', 'remote_name': 'Portão', 'category_id': 999},
                {'remote_id': 'wrong', 'remote_name': 'Led total', 'category_id': 1},
            ],
            '/v2.0/infrareds/hub/remotes/learn/learning-codes': [
                {'id': 7, 'key': 'Power', 'key_name': 'Ligar', 'code': 'CODIGO_PRIVADO'}],
            '/v2.0/infrareds/hub/remotes/lib/learning-codes': [],
            '/v2.0/infrareds/hub/remotes/lib/keys': {'category_id': 10, 'key_list': [
                {'key_id': 9, 'key': 'PowerOff', 'key_name': 'Apagar'}]},
        }
        def call(cfg, method, path, query=None, body=None):
            self.calls.append((method, path, body))
            if self.fail:
                raise RuntimeError('Serviço não autorizado')
            return copy.deepcopy(self.results[path]) if method == 'GET' else True
        self.mock_call = patch.object(tuya, '_call', side_effect=call)
        self.mock_call.start()
        self.addCleanup(self.mock_call.stop)
        self.allowed = patch.object(tuya, 'REMOTE_ALLOWED', {
            ('hub', 'learn'): ('led hexagonal', 999), ('hub', 'lib'): ('led total', 10)})
        self.allowed.start()
        self.addCleanup(self.allowed.stop)

    def load(self):
        status = tuya.refresh_remotes(self.cfg, force=True)
        self.assertTrue(status['ok'], status['err'])
        return status

    def test_catalogo_publico_e_filtro(self):
        status = self.load()
        self.assertEqual({d['id'] for d in status['devices']}, {'learn', 'lib'})
        self.assertNotIn('CODIGO_PRIVADO', json.dumps(status))
        self.assertNotIn('segredo-de-teste', json.dumps(status))
        self.assertFalse(any('/gate/' in path or '/wrong/' in path for _, path, _ in self.calls))

    def test_envio_aprendido_e_biblioteca(self):
        self.load()
        self.assertTrue(tuya.remote_command(self.cfg, {'hub_id': 'hub', 'id': 'learn', 'key': 'learn:7'})['ok'])
        self.assertEqual(self.calls[-1], ('POST', '/v2.0/infrareds/hub/remotes/learn/learning-codes', {'code': 'CODIGO_PRIVADO'}))
        self.assertTrue(tuya.remote_command(self.cfg, {'hub_id': 'hub', 'id': 'lib', 'key': 'key:9:PowerOff'})['ok'])
        self.assertEqual(self.calls[-1], ('POST', '/v2.0/infrareds/hub/remotes/lib/raw/command', {'category_id': 10, 'key': 'PowerOff', 'key_id': 9}))

    def test_rejeita_ids_chaves_e_payloads_desconhecidos(self):
        self.load()
        count = len(self.calls)
        for selection in (None, [], {}, {'hub_id': 'hub', 'id': 'gate', 'key': 'learn:7'},
                          {'hub_id': 'outro', 'id': 'learn', 'key': 'learn:7'},
                          {'hub_id': 'hub', 'id': 'learn', 'key': 'inventado'},
                          {'hub_id': [], 'id': 'learn', 'key': 'learn:7'}):
            self.assertFalse(tuya.remote_command(self.cfg, selection)['ok'])
        self.assertEqual(len(self.calls), count)

    def test_offline_expirado_ou_config_trocada_nao_envia(self):
        self.load()
        count = len(self.calls)
        selection = {'hub_id': 'hub', 'id': 'learn', 'key': 'learn:7'}
        tuya.state['devices'][0]['online'] = False
        self.assertFalse(tuya.remote_command(self.cfg, selection)['ok'])
        tuya.state['devices'][0]['online'] = True
        with patch.object(tuya.time, 'time', return_value=tuya.remote_state['at'] + tuya.REMOTE_TTL + 1):
            self.assertFalse(tuya.remote_command(self.cfg, selection)['ok'])
        self.assertFalse(tuya.remote_command({**self.cfg, 'tuya_secret': 'outra'}, selection)['ok'])
        self.assertEqual(len(self.calls), count)

    def test_leitura_sem_rede_e_cache_15_min(self):
        self.load()
        count = len(self.calls)
        tuya.remotes_status(self.cfg)
        tuya.refresh_remotes(self.cfg)
        self.assertEqual(len(self.calls), count)

    def test_falha_de_renovacao_descarta_codigos(self):
        self.load()
        self.fail = True
        status = tuya.refresh_remotes(self.cfg, force=True)
        self.assertFalse(status['ok'])
        self.assertEqual(status['devices'], [])
        self.assertEqual(tuya._remote_keys, {})
        count = len(self.calls)
        self.assertFalse(tuya.remote_command(self.cfg, {'hub_id': 'hub', 'id': 'learn', 'key': 'learn:7'})['ok'])
        self.assertEqual(len(self.calls), count)

    def test_id_inventado_com_nome_correto_nao_e_catalogado(self):
        self.results['/v2.0/infrareds/hub/remotes'].append({
            'remote_id': 'clone', 'remote_name': 'Led hexagonal', 'category_id': 999})
        status = self.load()
        self.assertNotIn('clone', {d['id'] for d in status['devices']})

    def test_categoria13_real_e_erro_anterior_limpado(self):
        tuya.REMOTE_ALLOWED[('hub', 'learn')] = ('led hexagonal', 13)
        self.results['/v2.0/infrareds/hub/remotes'][0]['category_id'] = 13
        self.load()
        tuya.remote_state['err'] = 'Falha anterior'
        result = tuya.remote_command(self.cfg, {'hub_id': 'hub', 'id': 'learn', 'key': 'learn:7'})
        self.assertTrue(result['ok'])
        self.assertEqual(tuya.remotes_status(self.cfg)['err'], '')

    def test_get_nao_espera_pela_rede_da_renovacao(self):
        entered, release, finished = threading.Event(), threading.Event(), threading.Event()
        original = tuya._call
        def slow_call(*args, **kwargs):
            entered.set()
            release.wait(2)
            return original(*args, **kwargs)
        with patch.object(tuya, '_call', side_effect=slow_call):
            worker = threading.Thread(target=lambda: tuya.refresh_remotes(self.cfg, force=True))
            worker.start()
            self.assertTrue(entered.wait(1))
            reader = threading.Thread(target=lambda: (tuya.remotes_status(self.cfg), finished.set()))
            reader.start()
            try:
                self.assertTrue(finished.wait(.5), 'GET bloqueou durante I/O da Tuya')
            finally:
                release.set()
                worker.join(3)
                reader.join(3)

    def test_portao_generico_bloqueado_mesmo_com_switch(self):
        tuya.state['devices'].append({'id': 'gate', 'cat': 'rf_garage_door', 'switch': 'switch', 'bri_code': 'bright_value'})
        tuya.command(self.cfg, 'gate', on=True, bri=100)
        self.assertEqual(self.calls, [])
        self.assertIn('somente leitura', tuya.state['err'])

    def prepare_rf(self):
        fixture = {'hub_id': 'hub', 'device_id': 'rf', 'home_id': 'home',
                   'scene_id': 'scene', 'key_id': 'one-key', 'name': 'Ligar led fundo'}
        rf_patch = patch.object(tuya, 'RF_SCENE', fixture)
        rf_patch.start()
        self.addCleanup(rf_patch.stop)
        tuya.state['devices'].append({'id': 'rf', 'cat': 'rf_diy', 'name': 'Led total', 'online': True})
        self.scene = {'scene_id': 'scene', 'name': 'Ligar led fundo', 'enabled': True, 'status': '1', 'actions': [
            {'action_executor': 'irIssueVii', 'entity_id': 'rf', 'executor_property': {'keyId': 'one-key'}}]}
        self.results['/v1.1/homes/home/scenes'] = [self.scene]
        return {'hub_id': 'hub', 'id': 'rf', 'key': 'scene:scene'}

    def test_rf_cena_confere_antes_de_cada_trigger(self):
        selection = self.prepare_rf()
        status = self.load()
        rf = next(d for d in status['devices'] if d['id'] == 'rf')
        self.assertEqual(rf['keys'], [{'id': 'scene:scene', 'name': 'Ligar led fundo'}])
        self.assertIn('somente esse botão', status['message'])
        self.assertTrue(tuya.remote_command(self.cfg, selection)['ok'])
        self.assertEqual(self.calls[-2:], [
            ('GET', '/v1.1/homes/home/scenes', None),
            ('POST', '/v1.0/homes/home/scenes/scene/trigger', None)])
        count = sum(method == 'POST' for method, _, _ in self.calls)
        self.scene['actions'][0]['entity_id'] = 'portao'
        self.assertFalse(tuya.remote_command(self.cfg, selection)['ok'])
        self.assertEqual(sum(method == 'POST' for method, _, _ in self.calls), count)

    def test_rf_cena_adulterada_ou_desabilitada_nunca_dispara(self):
        selection = self.prepare_rf()
        self.load()
        original = copy.deepcopy(self.scene)
        action = original['actions'][0]
        cases = [
            {'enabled': False}, {'enabled': 1}, {'status': '0'}, {'name': 'Abrir portão'},
            {'actions': []}, {'actions': [action, action]},
            {'actions': [{**action, 'entity_id': 'portao'}]},
            {'actions': [{**action, 'action_executor': 'deviceIssue'}]},
            {'actions': [{**action, 'executor_property': {'keyId': 'outra'}}]},
            {'actions': [{**action, 'executor_property': {'keyId': 'one-key', 'switch': True}}]},
            {'actions': [{**action, 'extra': 'acao_nao_validada'}]},
        ]
        for delta in cases:
            with self.subTest(delta=delta):
                self.results['/v1.1/homes/home/scenes'] = [{**copy.deepcopy(original), **copy.deepcopy(delta)}]
                self.assertFalse(tuya.remote_command(self.cfg, selection)['ok'])
        self.assertFalse(any(method == 'POST' for method, _, _ in self.calls))

    def test_rf_cena_ausente_duplicada_ou_formato_errado_nao_dispara(self):
        selection = self.prepare_rf()
        self.load()
        for result in ([], [self.scene, self.scene], {'scene_id': 'scene'}, [{**self.scene, 'scene_id': 'outra'}]):
            with self.subTest(result=result):
                self.results['/v1.1/homes/home/scenes'] = result
                self.assertFalse(tuya.remote_command(self.cfg, selection)['ok'])
        self.assertFalse(any(method == 'POST' for method, _, _ in self.calls))

    def test_rf_identidade_device_e_botao_sao_restritos(self):
        selection = self.prepare_rf()
        self.load()
        device = tuya.state['devices'][-1]
        count = len(self.calls)
        for delta in ({'online': False}, {'name': 'Portão'}, {'cat': 'rf_garage_door'}):
            saved = dict(device)
            device.update(delta)
            self.assertFalse(tuya.remote_command(self.cfg, selection)['ok'])
            device.clear()
            device.update(saved)
        self.assertFalse(tuya.remote_command(self.cfg, {**selection, 'key': 'scene:outra'})['ok'])
        self.assertEqual(len(self.calls), count)

    def test_rf_invalido_na_descoberta_preserva_hexagonal(self):
        self.prepare_rf()
        self.scene['actions'].append({'entity_id': 'portao'})
        status = self.load()
        self.assertNotIn('rf', {d['id'] for d in status['devices']})
        self.assertIn('learn', {d['id'] for d in status['devices']})
        self.assertIn('bloqueou', status['message'])
        self.assertFalse(any(method == 'POST' for method, _, _ in self.calls))

    def test_rotas_controle_nao_aplicam_fitas_ou_cenas(self):
        tree = ast.parse((ROOT / 'app.py').read_text(encoding='utf-8'))
        function = next(n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == 'api_lights_post')
        function.decorator_list = []
        lights = Mock()
        remote = Mock()
        remote.remote_command.return_value = {'ok': False, 'message': 'Recusado'}
        remote.refresh_remotes.return_value = {'ok': True, 'err': '', 'message': 'Atualizados'}
        request = Mock()
        namespace = {'request': request, 'tuya': remote, 'cfg': {}, 'lights_out': lambda: {}, 'jsonify': lambda value: value, 'lights': lights}
        exec(compile(ast.Module(body=[function], type_ignores=[]), '<rota>', 'exec'), namespace)
        for payload in ({'remote': None, 'on': True, 'scene': 'jogar'}, {'remote_refresh': True, 'on': True}):
            request.get_json.return_value = payload
            result = namespace['api_lights_post']()
            self.assertIn('remote_result', result)
        lights.apply.assert_not_called()
        lights.apply_async.assert_not_called()
        lights.scene.assert_not_called()
        lights.scene_async.assert_not_called()


if __name__ == '__main__':
    unittest.main(verbosity=2)
