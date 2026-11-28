import ast
import copy
from pathlib import Path
from types import SimpleNamespace as NS
import sys
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'gamehub'))
import network_monitor as network
import store


class NetworkTests(unittest.TestCase):
    def setUp(self):
        self.state = copy.deepcopy(network._state)
        self.cfg = {'network_host':'192.168.3.1','network_password':'senha-privada-teste'}
        self.save = patch.object(store, 'save_config').start()
        self.client = Mock()
        self.client.get_firmware.return_value = NS(model='AX53', hardware_version='v1', firmware_version='1.0')
        self.device = NS(macaddr='00-11-22-33-44-55', ipaddr='192.168.3.10', hostname='PC',
                         type=NS(name='WIRED'), active=True, traffic_usage=0, online_time=10, ap_name='*AX53', token='segredo')
        self.client.get_status.return_value = NS(devices=[self.device], cpu_usage=0, mem_usage=.25)
        self.client.get_mesh_nodes.return_value = []
    def tearDown(self):
        patch.stopall()
        with network._lock:
            network._state.clear(); network._state.update(self.state)
        network._wake.clear()
    def test_cache_nao_faz_login(self):
        with patch.object(network, '_connect') as connect:
            for _ in range(5):network.status(self.cfg)
        connect.assert_not_called()
    def test_configuracao_e_senha_nao_sao_expostas(self):
        result = network.configure(self.cfg, {'host':'192.168.3.1','password':'nova senha de teste'})
        self.assertTrue(result['configured'])
        self.assertNotIn('nova senha de teste', str(network.status(self.cfg)))
        self.assertIn('network_password', store.SECRET_FIELDS)
        self.save.assert_called_once_with(self.cfg)
    def test_senha_vazia_mantem_espacos_e_desconectar_remove(self):
        network.configure(self.cfg, {'password':' senha de teste com espaço '})
        network.configure(self.cfg, {'password':''})
        self.assertEqual(self.cfg['network_password'],' senha de teste com espaço ')
        network.configure(self.cfg, {'disconnect':True})
        self.assertFalse(network.settings(self.cfg)['configured'])
    def test_rejeita_url_publica_loopback_e_entrada_invalida(self):
        for value in ['127.0.0.1','8.8.8.8','http://192.168.3.1/x','192.168.3.1:8080',None]:
            with self.subTest(value=value), self.assertRaises(ValueError):
                network.configure(self.cfg, {'host':value})
        self.save.assert_not_called()
    def test_nao_configurado_ou_pausado_nao_autentica(self):
        factory=Mock()
        network.poll({},factory)
        network.poll({**self.cfg,'network_paused':True},factory)
        factory.assert_not_called()
    def test_leitura_preserva_zero_e_ausencia_sem_inventar_consumo(self):
        self.device.traffic_usage=None
        self.device.down_speed=1250000
        self.device.up_speed=0
        network.poll(self.cfg,Mock(return_value=self.client))
        result=network.status(self.cfg)
        self.assertTrue(result['ok'])
        self.assertEqual(result['cpu_percent'],0)
        self.assertEqual(result['memory_percent'],25)
        self.assertIsNone(result['devices'][0]['traffic_bytes'])
        self.assertEqual(result['devices'][0]['download_bytes_per_second'],1250000)
        self.assertEqual(result['devices'][0]['upload_bytes_per_second'],0)
        self.assertNotIn('token',str(result))
        self.client.logout.assert_called_once()
    def test_aparelhos_offline_e_mac_duplicado_nao_inflam_lista(self):
        snapshot=NS(devices=[self.device,self.device,NS(macaddr='AA:BB:CC:DD:EE:FF',active=False)])
        result=network.clean(snapshot,[],NS())
        self.assertEqual(len(result['devices']),1)
        self.assertEqual(result['devices'][0]['traffic_bytes'],0)
    def test_falha_login_pausa_sem_expor_erro_e_nao_repete(self):
        factory=Mock(side_effect=Exception('senha-privada-teste TOKEN secreto'))
        network.poll(self.cfg,factory)
        network.poll(self.cfg,factory)
        self.assertEqual(factory.call_count,1)
        self.assertTrue(network.settings(self.cfg)['paused'])
        self.assertNotIn('senha-privada-teste',str(network.status(self.cfg)))
        self.save.assert_called_once()
    def test_falha_de_leitura_preserva_cache_e_fecha_sessao(self):
        network.poll(self.cfg,Mock(return_value=self.client))
        self.client.get_status.side_effect=RuntimeError('segredo')
        network.poll(self.cfg,Mock(return_value=self.client))
        result=network.status(self.cfg)
        self.assertFalse(result['ok'])
        self.assertTrue(result['stale'])
        self.assertEqual(result['devices'][0]['name'],'PC')
        self.assertEqual(self.client.logout.call_count,2)
    def test_configuracao_nova_descarta_leitura_em_andamento(self):
        def connect(*args):
            network.configure(self.cfg, {'password':'nova senha de teste'})
            return self.client
        network.poll(self.cfg,connect)
        self.assertFalse(network.status(self.cfg)['ok'])
        self.assertEqual(network.status(self.cfg)['devices'],[])
    def test_api_config_esconde_senha_e_nao_dispara_tuya(self):
        from flask import Flask,jsonify,request
        app=Flask('network-test')
        namespace={'app':app,'jsonify':jsonify,'request':request,'network_monitor':network,'cfg':self.cfg,'store':store}
        tree=ast.parse((Path(__file__).resolve().parents[1]/'gamehub/app.py').read_text(encoding='utf-8'))
        names={'api_network_get','api_network_config','api_config_get'}
        functions=[n for n in tree.body if isinstance(n,ast.FunctionDef) and n.name in names]
        exec(compile(ast.Module(body=functions,type_ignores=[]),'app.py','exec'),namespace)
        client=app.test_client()
        self.assertEqual(client.get('/api/config').json['network_password'],True)
        self.assertEqual(client.post('/api/network/config',json={'host':'8.8.8.8'}).status_code,400)
        self.assertEqual(client.post('/api/network/config',data='invalid',content_type='application/json').status_code,400)
        result=client.post('/api/network/config',json={'password':'nova senha de teste'})
        self.assertEqual(result.status_code,200)
        self.assertNotIn('nova senha de teste',result.text)
        self.assertEqual(client.get('/api/network').status_code,200)


if __name__=='__main__':unittest.main()
