import ast
import tempfile
import unittest
from datetime import datetime,timezone
from pathlib import Path
from unittest.mock import Mock,patch
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'gamehub'))
import temperature_history as history
import store

def ts(text): return datetime.fromisoformat(text).replace(tzinfo=timezone.utc).timestamp()

class TemperatureHistoryTests(unittest.TestCase):
    def setUp(self):
        self.folder=tempfile.TemporaryDirectory()
        self.dbpatch=patch.object(store,'DB_PATH',str(Path(self.folder.name)/'history.db'))
        self.dbpatch.start();history._cache.clear();history._retry.clear()
        self.now=ts('2026-11-22T16:00:00')
    def tearDown(self):
        self.dbpatch.stop();self.folder.cleanup()
    def data(self): return history.history(['a','b'],now=self.now)

    def test_dias_sao_de_sao_paulo_e_empates_guardam_primeiro_horario(self):
        history.record_samples('a','Cima fora',[(24,ts('2026-11-22T02:59:00')),(30,ts('2026-11-22T03:01:00')),
            (20,ts('2026-11-22T08:00:00')),(20,ts('2026-11-22T10:00:00'))],now=self.now)
        days=self.data()['sensors'][0]['days']
        self.assertEqual(len(days),15)
        self.assertEqual(days[0]['date'],'2026-11-08')
        self.assertEqual(days[-2]['max'],24)
        self.assertEqual(days[-1]['min'],20)
        self.assertEqual(days[-1]['min_time'],'05:00')
        self.assertEqual(days[-1]['max_time'],'00:01')
        self.assertFalse(days[0]['has_data'])

    def test_dados_deduplicados_persistem_e_sensores_nao_se_misturam(self):
        point=(0,self.now-60)
        history.record_samples('a','Cima fora',[point,point,(-2,self.now-120)],now=self.now)
        history.record_samples('b','Sala de jogos',[(32,self.now-60)],now=self.now)
        history._cache.clear()
        sensors=self.data()['sensors']
        self.assertEqual(sensors[0]['days'][-1]['samples'],2)
        self.assertEqual(sensors[0]['days'][-1]['min'],-2)
        self.assertEqual(sensors[1]['days'][-1]['min'],32)
        self.assertEqual(history.history(['b'],now=self.now)['sensors'][0]['name'],'Sala de jogos')

    def test_offline_e_campos_invalidos_nao_viram_amostras(self):
        history.observe([{'id':'a','name':'Cima','kind':'temp','online':False,'temp':30},
            {'id':'pc','name':'PC','kind':'pc','online':True,'temp':90}],now=self.now)
        history.record_samples('a','Cima',[(True,self.now),(float('nan'),self.now),(999,self.now),(20,self.now+60)],now=self.now)
        self.assertEqual(self.data()['sensors'],[])
        history.observe([{'id':'a','name':'Cima','kind':'temp','online':True,'temp':25}],now=self.now)
        self.assertEqual(self.data()['sensors'][0]['days'][-1]['max'],25)

    def test_importacao_paginada_apenas_leitura_e_sem_repetir_na_mesma_hora(self):
        query=Mock(side_effect=[
            {'logs':[{'value':'310','event_time':int((self.now-86400)*1000)}],'has_more':True,'last_row_key':'proxima'},
            {'logs':[{'value':'270','event_time':int((self.now-86500)*1000)}],'has_more':False}])
        cfg={'tv_home':['a']}
        device={'id':'a','name':'Cima','temp_code':'va_temperature','temp_div':10}
        history.import_if_due(cfg,[device],query,now=self.now)
        history.import_if_due(cfg,[device],query,now=self.now)
        self.assertEqual(query.call_count,2)
        self.assertTrue(all(call.args[1]=='GET' for call in query.call_args_list))
        self.assertEqual(query.call_args_list[1].args[3]['last_row_key'],'proxima')
        day=self.data()['sensors'][0]['days'][-2]
        self.assertEqual((day['min'],day['max']),(27,31))

    def test_paginas_esgotadas_gravam_progresso_e_retomam(self):
        pages=[{'logs':[{'value':'250','event_time':int((self.now-3600-i)*1000)}],
                'has_more':True,'last_row_key':f'k{i}'} for i in range(50)]
        query=Mock(side_effect=pages)
        cfg={'tv_home':['a']}
        device={'id':'a','name':'Cima','temp_code':'va_temperature','temp_div':10}
        history.import_if_due(cfg,[device],query,now=self.now)
        self.assertEqual(query.call_count,50)
        with history.database() as con:
            saved=con.execute("SELECT last_end FROM home_temperature_imports WHERE id='a'").fetchone()[0]
        self.assertEqual(saved,int(self.now-3600))
        query2=Mock(return_value={'logs':[],'has_more':False})
        history.import_if_due(cfg,[device],query2,now=self.now+3600)
        self.assertEqual(query2.call_count,1)
        with history.database() as con:
            self.assertEqual(con.execute("SELECT last_end FROM home_temperature_imports WHERE id='a'").fetchone()[0],int(self.now+3600))

    def test_falha_da_nuvem_preserva_registros_locais(self):
        history.record_samples('a','Cima',[(25,self.now)],now=self.now)
        history.import_if_due({'tv_home':['a']},[{'id':'a','name':'Cima','temp_code':'t'}],Mock(side_effect=RuntimeError('SEGREDO')),now=self.now)
        self.assertNotIn('SEGREDO',str(self.data()))
        self.assertEqual(self.data()['sensors'][0]['days'][-1]['min'],25)

    def test_rota_consulta_historia_sem_comandos(self):
        from flask import Flask,jsonify
        path=Path(__file__).resolve().parents[1]/'gamehub/app.py'
        tree=ast.parse(path.read_text(encoding='utf-8'))
        fn=next(n for n in tree.body if isinstance(n,ast.FunctionDef) and n.name=='api_temperatures')
        app=Flask(__name__)
        service=Mock();service.history.return_value={'days':15,'sensors':[]}
        import types
        namespace={'app':app,'jsonify':jsonify,'temperature_history':service,'cfg':{'tv_home':['a']},
            'tuya':types.SimpleNamespace(state={'devices':[]})}
        exec(compile(ast.Module(body=[fn],type_ignores=[]),str(path),'exec'),namespace)
        self.assertEqual(app.test_client().get('/api/temperatures').json['days'],15)
        self.assertEqual(app.test_client().post('/api/temperatures',json={}).status_code,405)
        service.history.assert_called_once_with(['a'],[])

if __name__=='__main__':unittest.main()

