import ast
import copy
import sys
import threading
import time
import types
import unittest
from pathlib import Path
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'gamehub'))
import shutdown_all as shutdown
import pc
import tv


class ShutdownTests(unittest.TestCase):
    def setUp(self):
        shutdown._job = None
        shutdown._last_started.clear()
        pc._global_shutdown.clear()
        pc.state.update(seen=time.time(), pending=[])
        self.cfg = {'lights': {'cob_ip': 'mesa', 'ceiling_ip': 'teto', 'ws_mac': 'bluetooth'}}

    def completed(self, job_id):
        end = time.monotonic() + 8
        while time.monotonic() < end:
            result = shutdown.job_status(job_id, self.cfg)
            if result['done']:
                return result
            time.sleep(.01)
        self.fail('Operação não terminou no prazo de teste')

    @staticmethod
    def item(identity):
        return {'id': identity, 'name': identity, 'mode': 'off', 'available': True, 'reason': ''}

    def test_consulta_nao_envia_comandos(self):
        action = Mock()
        with patch.object(shutdown, '_build', return_value=[(self.item('luz'), action)]):
            current = shutdown.status(self.cfg)
        self.assertTrue(current['can_start'])
        action.assert_not_called()
        self.assertIsNone(shutdown._job)

    def test_duplicata_bloqueada_e_pc_recebe_por_ultimo(self):
        entered, release = threading.Event(), threading.Event()
        calls = []
        def light():
            calls.append('luz')
            entered.set()
            release.wait(5)
            return 'done', 'apagada'
        def computer():
            calls.append('pc')
            return 'scheduled', '60 s'
        with patch.object(shutdown, '_build', return_value=[(self.item('luz'), light), (self.item('pc'), computer)]):
            accepted = shutdown.start(self.cfg)
            self.assertTrue(entered.wait(5))
            try:
                self.assertFalse(shutdown.start(self.cfg)['ok'])
            finally:
                release.set()
            result = self.completed(accepted['job_id'])
            self.assertFalse(shutdown.start(self.cfg)['ok'])
        self.assertTrue(result['ok'])
        self.assertEqual(calls, ['luz', 'pc'])

    def test_falha_isolada_nao_impede_outros_e_nao_vaza_excecao(self):
        good = Mock(return_value=('sent', 'enviado'))
        bad = Mock(side_effect=RuntimeError('TOKEN_SECRETO'))
        with patch.object(shutdown, '_build', return_value=[(self.item('a'), bad), (self.item('b'), good)]):
            result = self.completed(shutdown.start(self.cfg)['job_id'])
        self.assertFalse(result['ok'])
        self.assertNotIn('TOKEN_SECRETO', str(result))
        good.assert_called_once()
        bad.assert_called_once()

    def test_grupo_tv_nao_aciona_pc_consoles_ou_luzes(self):
        actions = {key: Mock(return_value=('sent', 'enviado')) for key in ['tv', 'pc', 'xbox', 'ps5', 'cob']}
        with patch.object(shutdown, '_build', return_value=[(self.item(key), fn) for key, fn in actions.items()]):
            result = self.completed(shutdown.start(self.cfg, scene='tv')['job_id'])
        self.assertEqual([row['id'] for row in result['steps']], ['tv'])
        actions['tv'].assert_called_once()
        for key in ['pc', 'xbox', 'ps5', 'cob']:
            actions[key].assert_not_called()

    def test_selecao_repete_id_sem_repetir_acao_e_outro_grupo_pode_iniciar(self):
        television, xbox = Mock(return_value=('sent', 'tv')), Mock(return_value=('sent', 'xbox'))
        with patch.object(shutdown, '_build', return_value=[(self.item('tv'), television), (self.item('xbox'), xbox)]):
            result = self.completed(shutdown.start(self.cfg, targets=['tv', 'tv'])['job_id'])
            self.assertFalse(shutdown.start(self.cfg, scene='tv')['ok'])
            self.assertFalse(shutdown.start(self.cfg)['ok'])
            groups = {g['id']: g for g in shutdown.status(self.cfg)['groups']}
            self.assertFalse(groups['tv']['can_start'])
            self.assertTrue(groups['xbox']['can_start'])
            self.assertTrue(self.completed(shutdown.start(self.cfg, scene='xbox')['job_id'])['ok'])
        television.assert_called_once()
        xbox.assert_called_once()

    def test_selecao_invalida_nunca_cai_em_desligar_tudo(self):
        action = Mock()
        with patch.object(shutdown, '_build', return_value=[(self.item('tv'), action)]):
            for targets in [[], 'tv', ['tv', 'tuya:gate'], [True], [None], ['tv'] * 101]:
                self.assertFalse(shutdown.start(self.cfg, targets=targets)['ok'])
            for scene in ['', 'portao', 'rf', 'tomadas']:
                self.assertFalse(shutdown.start(self.cfg, scene=scene)['ok'])
            self.assertFalse(shutdown.start(self.cfg, targets=['tv'], scene='tv')['ok'])
        self.assertIsNone(shutdown._job)
        action.assert_not_called()

    def test_selecao_pc_continua_ultima_e_cancelamento_sem_pc_e_recusado(self):
        calls = []
        with patch.object(shutdown, '_build', return_value=[
                (self.item('pc'), lambda: (calls.append('pc') or ('scheduled', '60 s'))),
                (self.item('tv'), lambda: (calls.append('tv') or ('sent', 'enviado'))),
                (self.item('xbox'), Mock())]):
            result = self.completed(shutdown.start(self.cfg, targets=['pc', 'tv'])['job_id'])
        self.assertEqual(calls, ['tv', 'pc'])
        self.assertEqual({row['id'] for row in result['steps']}, {'pc', 'tv'})
        shutdown._job = {'job_id': 'sem-pc', 'steps': [self.item('tv')]}
        with patch.object(pc, 'cancel_global_shutdown') as cancel:
            self.assertFalse(shutdown.cancel_pc(self.cfg, 'sem-pc')['ok'])
        cancel.assert_not_called()

    def test_grupo_luzes_nao_inclui_tv_pc_ou_consoles(self):
        plan = [self.item(key) for key in ['cob', 'ws', 'ceiling', 'hexagonal', 'tuya:luz', 'tv', 'pc', 'ps5', 'xbox']]
        group = next(g for g in shutdown._groups(plan) if g['id'] == 'lights')
        self.assertEqual(set(group['targets']), {'cob', 'ws', 'ceiling', 'hexagonal', 'tuya:luz'})

    def test_cenas_escolhidas_pelo_usuario_mantem_os_outros_aparelhos(self):
        plan = [self.item(key) for key in ['cob', 'ws', 'ceiling', 'tv', 'pc', 'ps5', 'xbox']]
        groups = {g['id']: g for g in shutdown._groups(plan)}
        self.assertEqual(groups['videogame']['targets'], ['tv', 'ps5', 'xbox'])
        self.assertEqual(groups['setup-pc']['targets'], ['ws', 'pc'])

    def test_outro_grupo_pode_ser_usado_sem_repetir_aparelhos_recentes(self):
        tv_action = Mock(return_value=('sent', 'tv'))
        xbox_action = Mock(return_value=('sent', 'xbox'))
        with patch.object(shutdown, '_build', return_value=[(self.item('tv'), tv_action), (self.item('xbox'), xbox_action)]):
            self.completed(shutdown.start(self.cfg, targets=['tv', 'tv'])['job_id'])
            self.assertFalse(shutdown.start(self.cfg, targets=['tv'])['ok'])
            self.completed(shutdown.start(self.cfg, targets=['xbox'])['job_id'])
        tv_action.assert_called_once()
        xbox_action.assert_called_once()

    def test_alvos_invalidos_nao_executam_nada_nem_viram_desligar_tudo(self):
        action = Mock(return_value=('sent', 'tv'))
        with patch.object(shutdown, '_build', return_value=[(self.item('tv'), action)]):
            for selection in [[], ['gate'], ['tv', 'gate'], 'tv', [True], [None]]:
                self.assertFalse(shutdown.start(self.cfg, targets=selection)['ok'])
            self.assertFalse(shutdown.start(self.cfg, scene='desconhecida')['ok'])
            self.assertFalse(shutdown.start(self.cfg, scene='tv', targets=['tv'])['ok'])
        action.assert_not_called()

    def test_cancelamento_antes_da_etapa_pc_nao_entrega_off(self):
        entered, release = threading.Event(), threading.Event()
        def light():
            entered.set()
            release.wait(5)
            return 'done', 'fim'
        def build(cfg, job_id):
            return [(self.item('luz'), light), (self.item('pc'), lambda: shutdown._pc_off(cfg, job_id))]
        with patch.object(shutdown, '_build', side_effect=build), patch.object(pc, 'queue_global_shutdown') as send:
            accepted = shutdown.start(self.cfg)
            self.assertTrue(entered.wait(5))
            try:
                self.assertTrue(shutdown.status(self.cfg)['job']['can_cancel_pc'])
                self.assertTrue(shutdown.cancel_pc(self.cfg, accepted['job_id'])['ok'])
            finally:
                release.set()
            result = self.completed(accepted['job_id'])
        send.assert_not_called()
        self.assertEqual(result['steps'][-1]['state'], 'canceled')

    def test_pc_nao_desliga_ao_reconectar_depois_do_prazo(self):
        with patch.object(pc.time, 'monotonic', return_value=100):
            pc.queue_global_shutdown('teste')
        with patch.object(pc.time, 'monotonic', return_value=121):
            commands = pc.hello({}, {})
        self.assertNotIn('off', commands)
        self.assertEqual(pc.global_shutdown_status('teste')['state'], 'expired')

    def test_pc_entrega_leds_e_off_uma_unica_vez(self):
        pc.queue_global_shutdown('teste')
        self.assertEqual(pc.hello({}, {}), ['rgb:off', 'off'])
        self.assertEqual(pc.hello({}, {}), [])
        self.assertEqual(pc.global_shutdown_status('teste')['state'], 'delivered')

    def test_cancelamento_antes_de_entregar_ao_windows(self):
        pc.queue_global_shutdown('teste')
        pc.cancel_global_shutdown('teste', {})
        self.assertNotIn('off', pc.hello({}, {}))

    def test_cancelamento_depois_da_entrega_envia_cancel_sem_off_extra(self):
        pc.queue_global_shutdown('teste')
        pc.hello({}, {})
        pc.cancel_global_shutdown('teste', {})
        self.assertEqual(pc.hello({}, {}), ['cancel'])

    def test_portao_tomada_e_rf_cancelado_ficam_fora_do_plano(self):
        devices = [{'id': 'led', 'name': 'Luz', 'cat': 'dd', 'light': True, 'online': True, 'switch': 'switch_led'},
                   {'id': 'gate', 'name': 'Portão', 'cat': 'rf_garage_door', 'light': True, 'switch': 'switch'},
                   {'id': 'plug', 'name': 'Videogames', 'cat': 'cz', 'light': False, 'switch': 'switch'},
                   {'id': 'rf', 'name': 'Led tv e mesa', 'cat': 'rf_colour_light', 'light': False}]
        consoles = {'ps5': {'paired': True, 'available': True}, 'xbox': {'authenticated': True, 'available': True}}
        with patch.dict(shutdown.tuya.state, {'devices': devices}), \
                patch.object(shutdown.tuya, 'remotes_status', return_value={'devices': []}), \
                patch.object(shutdown.consoles, 'status', return_value=consoles), \
                patch.object(tv, 'status', return_value={'paired': True, 'connected': True}):
            steps = shutdown._build(self.cfg, 'teste')
        identities = {item['id'] for item, _ in steps}
        self.assertIn('tuya:led', identities)
        self.assertFalse({'tuya:gate', 'tuya:plug', 'tuya:rf'} & identities)

    def test_fallback_tuya_nunca_envia_para_portao(self):
        devices = [{'id': 'led', 'name': 'Luz', 'cat': 'dd', 'light': True, 'switch': 'switch_led', 'linked': ['gate']},
                   {'id': 'gate', 'name': 'Portão', 'cat': 'rf_garage_door'}]
        with patch.dict(shutdown.tuya.state, {'devices': devices}), \
                patch.object(shutdown.tuya, '_call', side_effect=RuntimeError()) as send:
            with self.assertRaises(shutdown.StepError):
                shutdown._tuya_off({}, 'led')
        self.assertEqual(send.call_count, 1)
        self.assertNotIn('gate', send.call_args.args[2])

    def test_tv_usa_sleep_discreto_em_vez_de_power_alternante(self):
        remote = Mock()
        import asyncio
        with patch.dict(tv.state, {'connected': True, 'on': True}), \
                patch.dict(tv._remote, {'r': remote}), patch.object(tv, '_run', side_effect=asyncio.run):
            tv.command('off', {})
        remote.send_key_command.assert_called_once_with('SLEEP')

    def _off_then_wait(self, on_after):
        remote = Mock()
        import asyncio
        st = {'connected': True, 'on': True}
        with patch.dict(tv.state, st), patch.dict(tv._remote, {'r': remote}),                 patch.object(tv, '_run', side_effect=asyncio.run), patch.object(tv, 'CONFIRM_WAIT', 0),                 patch.object(tv.threading, 'Thread') as thread:
            tv.command('off', {})
            tv.state['on'] = on_after
            thread.call_args.kwargs['target']()
        return [c.args[0] for c in remote.send_key_command.call_args_list]

    def test_tv_manda_power_se_continuar_ligada_depois_do_sleep(self):
        self.assertEqual(self._off_then_wait(True), ['SLEEP', 'POWER'])

    def test_tv_nao_manda_power_se_desligou_ou_estado_desconhecido(self):
        self.assertEqual(self._off_then_wait(False), ['SLEEP'])
        self.assertEqual(self._off_then_wait(None), ['SLEEP'])


class ShutdownRoutesTests(unittest.TestCase):
    def setUp(self):
        from flask import Flask, jsonify, request
        source = Path(__file__).resolve().parents[1] / 'gamehub/app.py'
        tree = ast.parse(source.read_text(encoding='utf-8'))
        names = {'api_shutdown_get', 'api_shutdown_start', 'api_shutdown_job', 'api_shutdown_cancel_pc'}
        app = Flask(__name__)
        self.service = Mock()
        self.service.status.return_value = {'can_start': True}
        self.service.start.return_value = {'ok': True, 'job_id': 'exemplo'}
        namespace = {'app': app, 'jsonify': jsonify, 'request': request, 'shutdown_all': self.service, 'cfg': {}}
        exec(compile(ast.Module(body=[n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name in names], type_ignores=[]), str(source), 'exec'), namespace)
        self.client = app.test_client()

    def test_get_e_confirmacoes_invalidas_nunca_iniciam_desligamento(self):
        self.assertEqual(self.client.get('/api/shutdown').status_code, 200)
        for payload in ({}, {'confirmed': False}, {'confirmed': 1}, {'confirmed': 'true'}, {'confirmed': True, 'device': 'gate'}):
            self.assertEqual(self.client.post('/api/shutdown/jobs', json=payload).status_code, 400)
        self.service.start.assert_not_called()

    def test_confirmacao_explicita_inicia_uma_operacao(self):
        result = self.client.post('/api/shutdown/jobs', json={'confirmed': True})
        self.assertTrue(result.json['ok'])
        self.service.start.assert_called_once_with({})

    def test_grupo_e_selecao_chegam_separados_ao_servico(self):
        self.assertEqual(self.client.post('/api/shutdown/jobs', json={'confirmed': True, 'scene': 'tv'}).status_code, 200)
        self.service.start.assert_called_with({}, scene='tv')
        self.assertEqual(self.client.post('/api/shutdown/jobs', json={'confirmed': True, 'targets': ['tv', 'xbox']}).status_code, 200)
        self.service.start.assert_called_with({}, targets=['tv', 'xbox'])

    def test_selecao_ausente_invalida_ou_ambigua_e_recusada(self):
        for extra in [{'targets': None}, {'targets': []}, {'targets': 'tv'}, {'targets': [False]},
                      {'scene': None}, {'scene': ''}, {'scene': []}, {'scene': 'tv', 'targets': ['tv']}]:
            self.assertEqual(self.client.post('/api/shutdown/jobs', json={'confirmed': True, **extra}).status_code, 400)
        self.service.start.assert_not_called()


if __name__ == '__main__':
    unittest.main()
