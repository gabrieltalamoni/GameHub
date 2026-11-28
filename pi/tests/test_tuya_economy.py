"""Regressões de economia de consultas Tuya, sem rede nem aparelhos reais."""
import copy
import importlib.util
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock,patch
ROOT=Path(__file__).resolve().parents[1]/'gamehub'
sys.path.insert(0,str(ROOT))
import store
import temperature_history
spec=importlib.util.spec_from_file_location('tuya_economy_test',ROOT/'tuya.py')
tuya=importlib.util.module_from_spec(spec);spec.loader.exec_module(tuya)

class EconomyTests(unittest.TestCase):
    def setUp(self):
        self.now=1795780800
        self.cfg={'tuya_id':'exemplo','tuya_secret':'teste'}
        self.folder=tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        self.db=patch.object(store,'DB_PATH',str(Path(self.folder.name)/'history.db'))
        self.db.start();self.addCleanup(self.db.stop)
        self.clock=patch.object(tuya.time,'time',return_value=self.now)
        self.timer=self.clock.start();self.addCleanup(self.clock.stop)
        self.save=patch.object(tuya.store,'save_json')
        self.saved=self.save.start();self.addCleanup(self.save.stop)
        self.http=patch.object(tuya.http,'request')
        self.request=self.http.start();self.addCleanup(self.http.stop)
        self.request.return_value.json.return_value={'success':True,'result':{'devices':[]}}
        tuya._cloud_pause.clear()
        tuya._refresh_attempt=0;tuya._refresh_config=''
        cid,secret,base=tuya._creds(self.cfg)
        tuya._tok.update(key=cid+secret+base,value='teste',exp=self.now+86400)
        tuya.state.update(ok=True,configured=True,devices=[],home=[],events=[],at=self.now,err='')
        tuya._hist.clear();temperature_history._cache.clear()

    def test_lista_de_aparelhos_so_busca_de_novo_apos_cinco_minutos(self):
        tuya.refresh(self.cfg)
        self.assertTrue(tuya.state['ok'])
        for delta in [30,60,120,240,299]:
            self.timer.return_value=self.now+delta
            tuya.refresh(self.cfg)
        self.assertEqual(self.request.call_count,1)
        self.timer.return_value=self.now+300
        tuya.refresh(self.cfg)
        self.assertEqual(self.request.call_count,2)

    def test_cota_esgotada_pausa_inclusive_apos_recarregar_estado(self):
        self.request.return_value.json.return_value={'success':False,'code':28841004,'msg':'IoT Core trial quota is exhausted'}
        with self.assertRaises(RuntimeError):tuya._call(self.cfg,'GET','/teste')
        persisted=copy.deepcopy(self.saved.call_args.args[1])
        self.assertEqual(persisted['until'],self.now+21600)
        tuya._cloud_pause.clear();tuya._cloud_pause.update(persisted)
        with self.assertRaises(RuntimeError):tuya._call(self.cfg,'GET','/teste')
        self.assertEqual(self.request.call_count,1)
        self.timer.return_value=self.now+21601
        self.request.return_value.json.return_value={'success':True,'result':True}
        self.assertTrue(tuya._call(self.cfg,'GET','/teste'))

    def test_atualizacao_manual_permite_tentar_apos_liberar_cota(self):
        tuya._pause_cloud(self.cfg)
        tuya.refresh(self.cfg,force=True)
        self.assertTrue(tuya.state['ok'])
        self.assertEqual(self.request.call_count,1)
        self.assertEqual(tuya.cloud_retry_at(self.cfg),0)

    def test_comandos_nao_esperam_intervalo_da_coleta(self):
        self.request.return_value.json.return_value={'success':True,'result':True}
        for on in [True,False]:
            self.assertTrue(tuya._call(self.cfg,'POST','/devices/teste/commands',body={'on':on}))
        self.assertEqual(self.request.call_count,2)

    def test_temperatura_da_casa_usa_sqlite_sem_consultar_logs(self):
        device={'id':'a','name':'Cima fora','online':True,'sensors':{'temp':30},'temp_code':'temp'}
        temperature_history.record_samples('a','Cima fora',[(25,self.now-3600)],now=self.now)
        tuya.state['devices']=[device]
        value=tuya.home(self.cfg,['a'])[0]
        self.assertEqual((value['min'],value['max']),(25,30))
        self.request.assert_not_called()

    def test_eventos_aguardam_cache_mesmo_quando_estado_muda(self):
        device={'id':'a','name':'Janela','online':True,'cat':'mcs','sensors':{'door':'Aberto'}}
        tuya.state['devices']=[device]
        self.request.return_value.json.return_value={'success':True,'result':{'logs':[
            {'value':'true','event_time':self.now*1000}],'has_more':False}}
        tuya.home(self.cfg,['a'])
        self.timer.return_value=self.now+300
        device['sensors']['door']='Fechado'
        self.assertFalse(tuya.home(self.cfg,['a'])[0]['open'])
        self.assertEqual(self.request.call_count,1)
        self.timer.return_value=self.now+900
        tuya.home(self.cfg,['a'])
        self.assertEqual(self.request.call_count,2)

    def test_consumo_integra_cinco_minutos_e_limita_intervalos_offline(self):
        device={'id':'a','name':'PC','online':True,'on':True,'meter':{'w':100}}
        with patch.object(tuya.energy_history,'record_totals'):
            for gap,expected in [(300,0.008),(86400,0.010)]:
                tuya._energy={'day':tuya.energy_history.day_at(self.now),'kwh':{},'last':{'a':self.now-gap}}
                tuya._energy_step([device])
                self.assertEqual(device['meter']['kwh'],expected)

if __name__=='__main__':unittest.main()
