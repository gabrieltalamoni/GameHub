import asyncio
import sys
import unittest
from pathlib import Path
from unittest.mock import Mock, patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'gamehub'))
import shutdown_all as shutdown
import tv
import test_shutdown_all as fixtures

class ScenePowerTests(unittest.TestCase):
    def setUp(self): fixtures.ShutdownTests.setUp(self)
    def completed(self,identity): return fixtures.ShutdownTests.completed(self,identity)
    @staticmethod
    def item(identity): return fixtures.ShutdownTests.item(identity)

    def test_jogar_usa_so_a_mesa_e_o_console_escolhido(self):
        base = [(self.item(key), Mock()) for key in ('tv', 'ps5', 'xbox', 'cob', 'pc')]
        groups = {g['id']: g for g in shutdown._groups([item for item, _ in base])}
        for console in ('ps5', 'xbox'):
            scene = 'jogar-' + console
            self.assertEqual(set(groups[scene]['targets']), {'tv', console, 'cob'})
            with patch.object(shutdown.lights, 'cob', return_value={'ok': True, 'on': True, 'bri': 40}) as cob:
                actions = {item['id']: action for item, action in shutdown._build_on(self.cfg, '', base, scene)}
                self.assertEqual(actions['cob']()[0], 'done')
                cob.assert_called_once_with(on=True, bri=40)
                cob.return_value['bri'] = 10
                with self.assertRaises(shutdown.StepError):
                    actions['cob']()

    def test_ligar_selecao_nunca_desliga_nem_expande_o_grupo(self):
        off={key:Mock() for key in ['tv','ps5','xbox','pc']}
        on={key:Mock(return_value=('sent','ligar')) for key in off}
        base=[(self.item(key),action) for key,action in off.items()]
        activated=[(self.item(key),action) for key,action in on.items()]
        with patch.object(shutdown,'_build',return_value=base), patch.object(shutdown,'_build_on',return_value=activated):
            result=self.completed(shutdown.start(self.cfg,targets=['tv','ps5'],intent='on')['job_id'])
            self.assertEqual(result['intent'],'on')
            self.assertFalse(shutdown.status(self.cfg)['job']['can_cancel_pc'])
            self.assertFalse(shutdown.start(self.cfg,targets=['tv'],intent='on')['ok'])
        on['tv'].assert_called_once();on['ps5'].assert_called_once()
        on['xbox'].assert_not_called();on['pc'].assert_not_called()
        for action in off.values(): action.assert_not_called()

    def test_desligar_e_ligar_tem_bloqueios_separados(self):
        off=Mock(return_value=('sent','desligar'))
        on=Mock(return_value=('sent','ligar'))
        with patch.object(shutdown,'_build',return_value=[(self.item('tv'),off)]), patch.object(shutdown,'_build_on',return_value=[(self.item('tv'),on)]):
            self.completed(shutdown.start(self.cfg,scene='tv')['job_id'])
            self.assertTrue(shutdown.status(self.cfg)['groups'][4]['can_on'])
            self.completed(shutdown.start(self.cfg,scene='tv',intent='on')['job_id'])
            self.assertFalse(shutdown.start(self.cfg,scene='tv',intent='on')['ok'])
        off.assert_called_once();on.assert_called_once()

    def test_ligar_tudo_sem_escopo_ou_intencao_invalida_e_recusado(self):
        with patch.object(shutdown,'_build',return_value=[]):
            for intent in [None,True,'toggle',[],{}]:
                self.assertFalse(shutdown.start(self.cfg,scene='tv',intent=intent)['ok'])
            self.assertFalse(shutdown.start(self.cfg,intent='on')['ok'])
        self.assertIsNone(shutdown._job)

    def test_tv_ligar_usa_wakeup_e_nao_power(self):
        remote=Mock()
        with patch.dict(tv.state,{'connected':True,'on':False}),patch.dict(tv._remote,{'r':remote}),patch.object(tv,'_run',side_effect=asyncio.run):
            tv.command('on',{})
        remote.send_key_command.assert_called_once_with('WAKEUP')
        remote.reset_mock()
        with patch.dict(tv.state,{'connected':True,'on':True}),patch.dict(tv._remote,{'r':remote}):
            tv.command('on',{})
        remote.send_key_command.assert_not_called()

    def test_pc_ligado_so_recebe_rgb_on_e_nao_desligamento(self):
        with patch.object(shutdown.pc,'online',return_value=True),patch.object(shutdown.pc,'queue') as queue,patch.object(shutdown.pc,'rgb_cmd',return_value='rgb:00ff00') as rgb,patch.object(shutdown.pc,'wake') as wake:
            phase,message=shutdown._pc_on(self.cfg)
        queue.assert_called_once_with('rgb:00ff00');rgb.assert_called_once_with(on=True);wake.assert_not_called()

    def test_cancelar_pc_nao_e_valido_para_uma_ativacao(self):
        shutdown._job={'job_id':'on','intent':'on','steps':[self.item('pc')]}
        with patch.object(shutdown.pc,'cancel_global_shutdown') as cancel:
            self.assertFalse(shutdown.cancel_pc(self.cfg,'on')['ok'])
        cancel.assert_not_called()

    def test_ir_de_ligar_e_diferente_de_desligar_e_rf_permanece_fora(self):
        remote={'name':'Led hexagonal','hub_id':'hub','id':'hex','online':True,'keys':[{'id':'on','name':'Ligar'},{'id':'off','name':'Desligar'}]}
        with patch.object(shutdown.tuya,'remotes_status',return_value={'ok':True,'devices':[remote]}),patch.object(shutdown.tuya,'remote_command',return_value={'ok':True}) as send:
            steps=shutdown._build_on(self.cfg,'x',[(self.item('hexagonal'),Mock())])
            steps[0][1]()
        send.assert_called_once_with(self.cfg,{'hub_id':'hub','id':'hex','key':'on'})

class ScenePowerRoutes(unittest.TestCase):
    def setUp(self): fixtures.ShutdownRoutesTests.setUp(self)
    def test_intencao_explicita_chega_ao_servico(self):
        result=self.client.post('/api/shutdown/jobs',json={'confirmed':True,'scene':'tv-ps5','intent':'on'})
        self.assertEqual(result.status_code,200)
        self.service.start.assert_called_once_with({},scene='tv-ps5',intent='on')
    def test_intencoes_invalidas_e_ligar_sem_cena_nao_executam(self):
        for intent in [None,True,[],'toggle']:
            self.assertEqual(self.client.post('/api/shutdown/jobs',json={'confirmed':True,'scene':'tv','intent':intent}).status_code,400)
        self.assertEqual(self.client.post('/api/shutdown/jobs',json={'confirmed':True,'intent':'on'}).status_code,400)
        self.service.start.assert_not_called()

if __name__=='__main__': unittest.main()

