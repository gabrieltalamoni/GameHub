import sys
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'gamehub'))
import pc_metrics
import pc


class MetricsTests(unittest.TestCase):
    def test_preserva_zero_de_uso_e_fan_parado_mas_recusa_temperatura_zero(self):
        value = pc_metrics.clean({'sampled_at':100,'cpu_load':0,'gpu_temp':51,'cpu_temp':0,'gpu_fan_rpm':0}, now=100)
        self.assertEqual(value['cpu_load'], 0)
        self.assertEqual(value['gpu_fan_rpm'], 0)
        self.assertEqual(value['gpu_temp'], 51)
        self.assertIsNone(value['cpu_temp'])

    def test_dados_antigos_offline_ou_do_futuro_nao_parecem_leitura_atual(self):
        for timestamp in [0,50,107,float('nan'),True,'100']:
            value=pc_metrics.status({'sampled_at':timestamp,'cpu_temp':65}, True, now=100)
            self.assertFalse(value['available'])
            self.assertIsNone(value['cpu_temp'])
        self.assertFalse(pc_metrics.status({'sampled_at':100,'gpu_temp':51},False,now=100)['available'])

    def test_campos_invalidos_e_nao_numericos_sao_descartados(self):
        value=pc_metrics.clean({'sampled_at':100,'cpu_load':True,'gpu_load':101,'cpu_temp':float('inf'),
                                'ram_load':'50','gpu_power':-1,'secret':'nao-publicar','cpu_name':'a\n'*150},now=100)
        for key in ['cpu_load','gpu_load','cpu_temp','ram_load','gpu_power']:
            self.assertIsNone(value[key])
        self.assertNotIn('secret', value)
        self.assertLessEqual(len(value['cpu_name']), 100)
        self.assertNotIn('\n',value['cpu_name'])

    def test_cliente_antigo_limpa_metricas_sem_mudar_entrega_de_comandos(self):
        old=dict(pc.state)
        with patch.object(pc.time,'time',return_value=100):
            try:
                pc.state.update(pending=['test'],metrics={'sampled_at':100,'cpu_temp':60})
                self.assertEqual(pc.hello({'name':'Teste'}, {}), ['test'])
                self.assertFalse(pc.status({})['metrics']['available'])
                pc.hello({'name':'Teste','metrics':{'sampled_at':100,'cpu_temp':61}}, {})
                self.assertEqual(pc.status({})['metrics']['cpu_temp'], 61)
            finally:
                pc.state.clear();pc.state.update(old)


if __name__=='__main__': unittest.main()
