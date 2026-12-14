import ast,copy,hashlib,json,sys,time,unittest
from pathlib import Path
from unittest.mock import Mock,patch
ROOT=Path(__file__).resolve().parents[1]/'gamehub'
sys.path.insert(0,str(ROOT))
import pc,pc_displays,system_control

class DisplayContractTests(unittest.TestCase):
    def setUp(self):
        self.now=time.time()
        self.ids=['a'*20,'b'*20,'c'*20]
        preset=hashlib.sha256('|'.join(self.ids).encode()).hexdigest()[:16]
        self.data={'supported':True,'at':self.now,'monitors':[
            {'id':i,'name':'Tela','active':True,'available':True,'virtual':False} for i in self.ids],
            'presets':[{'id':preset,'name':'Todas','monitors':self.ids}],'change':{}}
        self.previous=copy.deepcopy(pc.state)
        self.old_global=copy.deepcopy(pc._global_shutdown)
        pc._global_shutdown.clear();pc._monitor_pending.clear()
        pc.state.update(seen=self.now,monitors=pc_displays.clean(self.data),pending=[])
    def tearDown(self):
        pc.state.clear();pc.state.update(self.previous)
        pc._monitor_pending.clear();pc._global_shutdown.clear();pc._global_shutdown.update(self.old_global)
    def test_contrato_nao_expoe_dados_privados(self):
        self.data['backup']='privado'
        self.data['monitors'][0]['path']='caminho-privado'
        value=pc_displays.status(self.data,True)
        self.assertNotIn('privado',str(value))
        self.assertTrue(value['presets'][0]['can_apply'])
    def test_invalido_virtual_e_vencido_nao_ativam(self):
        for change in [{'at':self.now-100},{'monitors':{}},{'presets':{}},{'at':float('nan')}]:
            value={**self.data,**change}
            result=pc_displays.status(value,True)
            self.assertFalse(any(p['can_apply'] for p in result['presets']))
        self.data['monitors'][0]['virtual']=True
        self.assertEqual(pc_displays.clean(self.data)['presets'],[])
    def test_fila_expira_e_nao_entrega_ao_reconectar(self):
        pc.monitor_command({'action':'apply','preset_id':self.data['presets'][0]['id']})
        with patch.object(pc.time,'time',return_value=self.now+25):
            commands=pc.hello({'name':'teste','ip':'local'}, {})
        self.assertFalse(any(c.startswith('monitor:') for c in commands))
    def test_entrega_unica_preserva_comandos_existentes(self):
        pc.state['pending']=['test']
        pc.monitor_command({'action':'apply','preset_id':self.data['presets'][0]['id']})
        commands=pc.hello({'name':'teste','ip':'local'}, {})
        self.assertEqual(commands[0],'test')
        request=json.loads(commands[1][8:])
        self.assertEqual(request['action'],'apply')
        self.assertEqual(request['preset_id'],self.data['presets'][0]['id'])
        self.assertEqual(pc.hello({'name':'teste','ip':'local'},{}),[])
    def test_confirmacao_de_outra_troca_ou_expirada_e_rejeitada(self):
        pc.state['monitors']['change']={'id':'d'*32,'state':'preview','expires_at':self.now+20}
        with self.assertRaises(ValueError):pc.monitor_command({'action':'confirm','change_id':'e'*32})
        pc.state['monitors']['change']['expires_at']=self.now-1
        with self.assertRaises(ValueError):pc.monitor_command({'action':'confirm','change_id':'d'*32})

    def test_payloads_malformados_nao_entram_na_fila(self):
        for value in [None,[],{}, {'action':[]},{'action':{}}]:
            with self.assertRaises(ValueError):pc.monitor_command(value)
        self.assertFalse(pc._monitor_pending)
        raw={**self.data,'change':{'id':'d'*32,'state':[]}}
        self.assertEqual(pc_displays.clean(raw)['change'],{})

    def test_prazo_float_vira_inteiro_e_nao_depende_dos_relogios(self):
        for offset in [-3600,3600,-7.3]:
            raw=copy.deepcopy(self.data)
            raw['at']=self.now+offset
            raw['change']={'id':'d'*32,'state':'preview','expires_at':raw['at']+29.75}
            stored=pc_displays.clean(raw,now=self.now,from_client=True)
            self.assertIs(type(stored['change']['expires_at']),int)
            view=pc_displays.status(stored,True,now=self.now+5)
            self.assertTrue(view['ready'])
            self.assertGreater(view['remaining_seconds'],23)
            self.assertLessEqual(view['remaining_seconds'],25)
            later=pc_displays.status(stored,True,now=self.now+12)
            self.assertLess(later['remaining_seconds'],view['remaining_seconds'])

    def test_entrega_ttl_no_relogio_do_windows(self):
        pc.monitor_command({'action':'apply','preset_id':self.data['presets'][0]['id']})
        raw=copy.deepcopy(self.data);raw['at']=self.now-3600
        with patch.object(pc.time,'time',return_value=self.now+2):
            commands=pc.hello({'monitors':raw}, {})
        delivered=json.loads(next(c[8:] for c in commands if c.startswith('monitor:')))
        self.assertGreater(delivered['expires'],raw['at'])
        self.assertLessEqual(delivered['expires']-raw['at'],20)

    def test_confirmacao_repetida_nao_enfileira_duas_vezes(self):
        pc.state['monitors']['change']={'id':'d'*32,'state':'preview','expires_at':self.now+20}
        data={'action':'confirm','change_id':'d'*32}
        pc.monitor_command(data)
        identity=pc._monitor_pending['request_id']
        pc.monitor_command(data)
        self.assertEqual(pc._monitor_pending['request_id'],identity)


class PiRebootTests(unittest.TestCase):
    def setUp(self):
        system_control._pending=False;system_control._error=''
        self.access=patch.object(system_control.os,'access',return_value=True)
        self.access.start();self.addCleanup(self.access.stop)
        self.platform=patch.object(system_control.sys,'platform','linux')
        self.platform.start();self.addCleanup(self.platform.stop)
        self.timer=patch.object(system_control.threading,'Timer')
        self.mock_timer=self.timer.start();self.addCleanup(self.timer.stop)
    def test_exige_confirmacao_e_token_de_uso_unico(self):
        for body in [None,{}, {'confirmed':1,'token':system_control.status()['token']},{'confirmed':True,'token':'errado'}]:
            with self.assertRaises(ValueError):system_control.request_reboot(body)
        token=system_control.status()['token']
        system_control.request_reboot({'confirmed':True,'token':token})
        self.mock_timer.assert_called_once_with(2,system_control._execute)
        self.mock_timer.return_value.start.assert_called_once()
        with self.assertRaises(ValueError):system_control.request_reboot({'confirmed':True,'token':token})
    def test_nao_reinicia_durante_operacao_de_energia(self):
        with self.assertRaises(RuntimeError):
            system_control.request_reboot({'confirmed':True,'token':system_control.status()['token']},busy=True)
        self.mock_timer.assert_not_called()
    def test_executa_somente_helper_fixo(self):
        with patch.object(system_control.subprocess,'run') as run:
            system_control._execute()
            self.assertEqual(run.call_args.args[0],['/usr/bin/sudo','-n','/usr/local/sbin/gamehub-reboot'])
    def test_falha_libera_nova_tentativa(self):
        system_control._pending=True
        with patch.object(system_control.subprocess,'run',side_effect=RuntimeError()):
            system_control._execute()
        self.assertFalse(system_control._pending)
        self.assertTrue(system_control._error)

    def test_endpoint_exige_post_json_e_confirmacao(self):
        import ast,types
        from flask import Flask,jsonify,request
        path=Path(__file__).resolve().parents[1]/'gamehub/app.py'
        tree=ast.parse(path.read_text(encoding='utf-8'))
        fn=next(n for n in tree.body if isinstance(n,ast.FunctionDef) and n.name=='api_system_reboot')
        app=Flask(__name__)
        namespace={'app':app,'request':request,'jsonify':jsonify,'system_control':system_control,'cfg':{},
                   'shutdown_all':types.SimpleNamespace(status=lambda cfg:{'job':None})}
        exec(compile(ast.Module(body=[fn],type_ignores=[]),str(path),'exec'),namespace)
        client=app.test_client()
        self.assertEqual(client.get('/api/system/reboot').status_code,405)
        self.assertEqual(client.post('/api/system/reboot',json={'confirmed':False}).status_code,400)
        self.assertEqual(client.post('/api/system/reboot',data={'confirmed':'true'}).status_code,400)
        self.mock_timer.assert_not_called()
        self.assertEqual(client.post('/api/system/reboot',json={'confirmed':True,'token':system_control.status()['token']}).status_code,200)
        self.mock_timer.return_value.start.assert_called_once()

class HdmiTests(unittest.TestCase):
    def test_hdmi_control(self):
        import hdmi
        with patch.object(hdmi, "_randr") as randr:
            randr.return_value = '[{"name":"HDMI-A-1","enabled":false}]'
            self.assertFalse(hdmi.control(False))
            self.assertEqual(randr.call_args_list[0].args, ("--output", "HDMI-A-1", "--off"))
            self.assertEqual(randr.call_args_list[1].args, ("--json",))
            randr.return_value = '[]'
            with self.assertRaises(OSError):
                hdmi.control()

    def test_hdmi_api(self):
        import command_token, hdmi, os, subprocess
        from flask import Flask, jsonify, request
        path = ROOT / "app.py"
        tree = ast.parse(path.read_text(encoding="utf-8"))
        fn = next(n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == "api_system_hdmi")
        app = Flask(__name__)
        app.before_request(command_token.check)
        exec(compile(ast.Module(body=[fn], type_ignores=[]), str(path), "exec"), locals().copy())
        client = app.test_client()
        url = "/api/system/hdmi"
        with patch.object(hdmi, "control", return_value=True) as control, patch.dict(os.environ, GAMEHUB_COMMAND_TOKEN="teste"):
            self.assertTrue(client.get(url).json["on"])
            control.assert_called_once_with(None)
            self.assertEqual(client.post(url, json={"on": False}).status_code, 401)
            headers = {"X-GameHub-Token": "teste"}
            self.assertEqual(client.post(url, json={"on": "false"}, headers=headers).status_code, 400)
            control.assert_called_once_with(None)
            self.assertEqual(client.post(url, json={"on": False}, headers=headers).status_code, 409)
            control.side_effect = subprocess.TimeoutExpired("wlr-randr", 3)
            self.assertEqual(client.get(url).status_code, 503)


if __name__=='__main__':unittest.main()
