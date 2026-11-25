import ast
import unittest
from pathlib import Path
from unittest.mock import Mock

APP = Path(__file__).resolve().parents[1] / "gamehub/app.py"


class Stop(Exception):
    pass


def load_loop(namespace):
    tree = ast.parse(APP.read_text(encoding="utf-8"))
    fn = next(n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == "tv_casa_loop")
    namespace.setdefault("time", Mock(sleep=Mock(side_effect=Stop)))
    exec(compile(ast.Module(body=[fn], type_ignores=[]), str(APP), "exec"), namespace)
    try:
        namespace["tv_casa_loop"]()
    except Stop:
        pass


class TvCasaTests(unittest.TestCase):
    def run_loop(self, *, on=True, connected=True, app="", seen_ago=999, last_on=None, enabled=True):
        tv = Mock()
        tv.state = {"on": on, "connected": connected, "app": app}
        tv.command = Mock(return_value="Abrindo a tela da casa na TV")
        namespace = {
            "cfg": {"tv_casa": enabled, "tv_host": "192.168.3.172"},
            "tv": tv,
            "tv_casa": {"seen": 1000.0 - seen_ago, "last_on": last_on},
            "log": Mock(),
            "_local_ip": lambda host: "192.168.3.107",
            "time": Mock(time=Mock(return_value=1000.0), sleep=Mock(side_effect=Stop)),
        }
        load_loop(namespace)
        return tv, namespace

    def test_reabre_quando_a_tv_acaba_de_ligar(self):
        tv, ns = self.run_loop(on=True, last_on=False, app="com.google.android.apps.tv.launcherx")
        tv.command.assert_called_once_with("casa", {"url": "http://192.168.3.107:8080/casa"})
        self.assertIs(ns["tv_casa"]["last_on"], True)

    def test_reabre_quando_o_navegador_parou_de_consultar(self):
        tv, _ = self.run_loop(on=True, last_on=True, app="com.phlox.tvwebbrowser", seen_ago=120)
        tv.command.assert_called_once()

    def test_nao_reabre_com_a_pagina_viva(self):
        tv, _ = self.run_loop(on=True, last_on=True, app="com.phlox.tvwebbrowser", seen_ago=5)
        tv.command.assert_not_called()

    def test_reabre_quando_a_tv_volta_para_a_tela_inicial(self):
        tv, _ = self.run_loop(on=True, last_on=True, app="com.google.android.apps.tv.launcherx", seen_ago=999)
        tv.command.assert_called_once()

    def test_reabre_na_tela_inicial_mesmo_com_poll_em_segundo_plano(self):
        tv, _ = self.run_loop(on=True, last_on=True, app="com.google.android.apps.tv.launcherx", seen_ago=2)
        tv.command.assert_called_once()

    def test_nao_briga_com_outro_app_aberto(self):
        tv, _ = self.run_loop(on=True, last_on=True, app="com.netflix.ninja", seen_ago=999)
        tv.command.assert_not_called()

    def test_nao_age_com_a_tv_desligada_ou_sem_conexao(self):
        for kwargs in ({"on": False}, {"connected": False}):
            tv, _ = self.run_loop(last_on=False, **kwargs)
            tv.command.assert_not_called()

    def test_respeita_o_interruptor_da_configuracao(self):
        tv, _ = self.run_loop(on=True, last_on=False, enabled=False)
        tv.command.assert_not_called()

    def test_falha_do_comando_nao_derruba_o_laco(self):
        tv = Mock()
        tv.state = {"on": True, "connected": True, "app": ""}
        tv.command = Mock(side_effect=RuntimeError("TV sumiu"))
        namespace = {
            "cfg": {"tv_casa": True, "tv_host": "192.168.3.172"},
            "tv": tv,
            "tv_casa": {"seen": 0.0, "last_on": False},
            "log": Mock(),
            "_local_ip": lambda host: "192.168.3.107",
            "time": Mock(time=Mock(return_value=1000.0), sleep=Mock(side_effect=Stop)),
        }
        load_loop(namespace)
        namespace["log"].warning.assert_called_once()


if __name__ == "__main__":
    unittest.main()
