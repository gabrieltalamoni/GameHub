import ast
import tempfile
import unittest
from datetime import datetime,timezone
from pathlib import Path
from unittest.mock import Mock,patch
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'gamehub'))
import energy_history as energy
import store

def ts(text): return datetime.fromisoformat(text).replace(tzinfo=timezone.utc).timestamp()

class EnergyHistoryTests(unittest.TestCase):
    def setUp(self):
        self.folder=tempfile.TemporaryDirectory()
        self.dbpatch=patch.object(store,'DB_PATH',str(Path(self.folder.name)/'history.db'))
        self.dbpatch.start();energy._last_write=0.0;energy._last_day=""
        self.now=ts('2026-11-25T16:00:00')
        self.plugs=[{'id':'a','name':'Tomada da TV','meter':{'w':100},'online':True},
                    {'id':'b','name':'Tomada do PC','meter':{'w':300},'online':True}]
    def tearDown(self):
        self.dbpatch.stop();self.folder.cleanup()
    def data(self,devices=None,tarifa=0): return energy.history(devices if devices is not None else self.plugs,tarifa,now=self.now)

    def test_dias_sao_de_sao_paulo_e_quinze_dias(self):
        self.assertEqual(energy.day_at(ts('2026-11-25T02:59:00')),'2026-11-24')
        self.assertEqual(energy.day_at(ts('2026-11-25T03:01:00')),'2026-11-25')
        days=self.data()['devices'][0]['days']
        self.assertEqual(len(days),15)
        self.assertEqual(days[0]['date'],'2026-11-11')
        self.assertEqual(days[-1]['date'],'2026-11-25')

    def test_total_do_dia_por_tomada_e_custo_pela_tarifa(self):
        energy.record_totals('2026-11-25',{'a':1.5,'b':0.25},self.plugs,now=self.now,force=True)
        energy.record_totals('2026-11-24',{'a':2.0,'b':0.5},self.plugs,now=self.now,force=True)
        data=self.data(tarifa=0.9)
        self.assertEqual([d['name'] for d in data['devices']],['Tomada da TV','Tomada do PC'])
        self.assertEqual(data['devices'][0]['today'],1.5)
        self.assertEqual(data['devices'][0]['total'],3.5)
        self.assertEqual(data['devices'][0]['cost'],3.15)
        self.assertEqual(data['total_kwh'],4.25)
        self.assertEqual(data['today_kwh'],1.75)
        self.assertEqual(data['today_cost'],1.57)

    def test_gravacao_e_limitada_a_cada_cinco_minutos(self):
        energy.record_totals('2026-11-25',{'a':1.0},self.plugs,now=self.now,force=True)
        energy.record_totals('2026-11-25',{'a':9.0},self.plugs,now=self.now+60)
        self.assertEqual(self.data()['devices'][0]['today'],1.0)
        energy.record_totals('2026-11-25',{'a':2.0},self.plugs,now=self.now+energy.WRITE_EVERY)
        self.assertEqual(self.data()['devices'][0]['today'],2.0)

    def test_retencao_apaga_dias_antigos(self):
        energy.record_totals('2026-08-01',{'a':5.0},self.plugs,now=self.now,force=True)
        energy.record_totals('2026-11-25',{'a':1.0},self.plugs,now=self.now,force=True)
        with energy.database() as con:
            self.assertEqual(con.execute("SELECT COUNT(*) FROM energy_daily WHERE day='2026-08-01'").fetchone()[0],0)

    def test_tomada_removida_continua_no_historico(self):
        energy.record_totals('2026-11-25',{'a':1.0,'b':2.0},self.plugs,now=self.now,force=True)
        data=self.data([self.plugs[0]])
        self.assertEqual([d['id'] for d in data['devices']],['a','b'])
        self.assertFalse(data['devices'][1]['present'])
        self.assertFalse(data['devices'][1]['online'])
        self.assertEqual(data['devices'][1]['name'],'Tomada do PC')
        self.assertEqual(data['devices'][1]['today'],2.0)

    def test_sem_tomadas_nao_quebra(self):
        data=self.data([])
        self.assertEqual(data['devices'],[])
        self.assertEqual(data['total_kwh'],0)
        self.assertIn('Nenhuma tomada',data['message'])

    def test_zero_medido_e_dia_sem_registro_sao_diferentes(self):
        energy.record_totals('2026-11-25',{'a':0.0},[self.plugs[0]],now=self.now,force=True)
        data=self.data()
        a,b=data['devices']
        self.assertTrue(a['days'][-1]['has_data'])
        self.assertEqual(a['days'][-1]['kwh'],0.0)
        self.assertFalse(a['days'][-2]['has_data'])
        self.assertFalse(b['days'][-1]['has_data'])
        self.assertTrue(data['has_data'])
        self.assertTrue(data['today_has_data'])
        self.assertFalse(b['has_data'])

    def test_sem_amostras_nao_afirma_consumo_zero(self):
        energy.record_totals('2026-11-25',{},self.plugs,now=self.now,force=True)
        data=self.data()
        self.assertFalse(data['has_data'])
        self.assertFalse(data['today_has_data'])
        self.assertTrue(all(not day['has_data'] for device in data['devices'] for day in device['days']))

    def test_rota_consulta_consumo_sem_comandos(self):
        from flask import Flask,jsonify
        path=Path(__file__).resolve().parents[1]/'gamehub/app.py'
        tree=ast.parse(path.read_text(encoding='utf-8'))
        fn=next(n for n in tree.body if isinstance(n,ast.FunctionDef) and n.name=='api_energy')
        app=Flask(__name__)
        service=Mock();service.history.return_value={'days':15,'devices':[]}
        import types
        namespace={'app':app,'jsonify':jsonify,'energy_history':service,'cfg':{'tarifa':0.9},
            'tuya':types.SimpleNamespace(state={'devices':[{'id':'a'}]})}
        exec(compile(ast.Module(body=[fn],type_ignores=[]),str(path),'exec'),namespace)
        self.assertEqual(app.test_client().get('/api/energy').json['days'],15)
        self.assertEqual(app.test_client().post('/api/energy',json={}).status_code,405)
        service.history.assert_called_once_with([{'id':'a'}],0.9)

if __name__=='__main__':unittest.main()
