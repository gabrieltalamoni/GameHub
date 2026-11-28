"""Testes do processo de confirmação de monitores usando apenas telas simuladas."""
import copy
from pathlib import Path
import sys,tempfile,time,unittest,uuid
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from gamehub_app import monitors

class NativeFake:
    def __init__(self):
        self.items=[{'id':c*20,'name':name,'active':True,'available':True,'virtual':False}
                    for c,name in [('a','LG'),('b','AOC'),('c','Beyond TV')]]
        self.applied=[];self.saved=0;self.restored=0
    def inventory(self):return copy.deepcopy(self.items)
    def capture(self):return {'ids':[m['id'] for m in self.items if m['active']]}
    def validate(self,selected,layout):
        assert selected and all(i in {m['id'] for m in self.items} for i in selected)
    def apply(self,selected,layout):
        self.applied.append(selected)
        for m in self.items:m['active']=m['id'] in selected
    def save(self):self.saved+=1
    def restore(self,snapshot):
        self.restored+=1
        for m in self.items:m['active']=m['id'] in snapshot['ids']

class MonitorTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.addCleanup(self.temp.cleanup)
        self.folder=Path(self.temp.name)
        self.native=NativeFake();self.spawned=[]
        self.now=1795780800.
        self.clock=patch.object(monitors.time,'time',side_effect=lambda:self.now)
        self.clock.start();self.addCleanup(self.clock.stop)
        self.controller=monitors.MonitorController(self.folder,self.native,lambda:self.spawned.append(True))
    def request(self,**fields):
        return {'request_id':uuid.uuid4().hex,'expires':self.now+20,**fields}
    def begin(self):
        status=self.controller.status()
        self.assertEqual(len(status['presets']),7)
        self.controller.command(self.request(action='apply',preset_id=status['presets'][0]['id']))
    def run_guard(self,confirm=False):
        def sleep(seconds):
            self.now+=seconds
            pending=monitors.read(self.folder/'pending.json')
            if pending.get('state')=='preview':
                if confirm:self.controller.command(self.request(action='confirm',change_id=pending['id']))
                else:self.now+=31
        monitors.guard(self.folder,self.native,sleep)
    def test_sete_combinacoes_excluem_monitor_virtual(self):
        self.native.items.append({'id':'d'*20,'name':'VDD','active':False,'available':True,'virtual':True})
        status=self.controller.status()
        self.assertEqual(len(status['presets']),7)
        self.assertFalse(any('d'*20 in p['monitors'] for p in status['presets']))
    def test_nao_altera_telas_antes_de_iniciar_guardiao(self):
        self.begin()
        self.assertEqual(self.spawned,[True])
        self.assertEqual(self.native.applied,[])
    def test_sem_confirmacao_restaura_mesmo_sem_interface_aberta(self):
        self.begin();self.run_guard()
        self.assertEqual(monitors.read(self.folder/'pending.json')['state'],'reverted')
        self.assertEqual(self.native.restored,1)
        self.assertEqual(self.native.saved,0)
        self.assertTrue(all(m['active'] for m in self.native.items))
    def test_confirmacao_salva_apenas_apos_preview(self):
        self.begin();self.run_guard(confirm=True)
        self.assertEqual(monitors.read(self.folder/'pending.json')['state'],'kept')
        self.assertEqual(self.native.saved,1)
        self.assertEqual(self.native.restored,0)
    def test_comando_expirado_nao_inicia_troca(self):
        request=self.request(action='apply',preset_id=self.controller.status()['presets'][0]['id'])
        self.now+=25
        with self.assertRaises(ValueError):self.controller.command(request)
        self.assertEqual(self.spawned,[])
    def test_pedido_repetido_nao_aplica_duas_vezes(self):
        request=self.request(action='apply',preset_id=self.controller.status()['presets'][0]['id'])
        self.controller.command(request);self.controller.command(request)
        self.assertEqual(self.spawned,[True])
    def test_tipo_de_acao_invalido_nao_altera_telas(self):
        with self.assertRaises(ValueError):self.controller.command({'action':[]})
        self.assertEqual(self.native.applied,[])
    def test_alteracao_manual_antes_da_aplicacao_nao_e_desfeita(self):
        self.begin()
        self.native.items[-1]['active']=False
        monitors.guard(self.folder,self.native,lambda seconds:None)
        self.assertEqual(self.native.restored,0)
        self.assertEqual(self.native.applied,[])
    def test_falha_parcial_na_aplicacao_restaura_backup(self):
        self.begin()
        original=self.native.apply
        def fail(*args):
            original(*args)
            raise RuntimeError('driver falhou')
        self.native.apply=fail
        monitors.guard(self.folder,self.native,lambda seconds:None)
        self.assertEqual(self.native.restored,1)
        self.assertTrue(all(m['active'] for m in self.native.items))

if __name__=='__main__':unittest.main()
