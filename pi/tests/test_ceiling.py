"""Testa o novo controlador de teto sem rede e preserva o protocolo da mesa."""
import copy
import importlib.util
import socket
import sys
import unittest
from pathlib import Path
from unittest.mock import Mock, patch

ROOT = Path(__file__).resolve().parents[1] / "gamehub"
spec = importlib.util.spec_from_file_location("ceiling_lights", ROOT / "lights.py")
lights = importlib.util.module_from_spec(spec)
spec.loader.exec_module(lights)


class CeilingTests(unittest.TestCase):
    def setUp(self):
        lights._cfg.clear()
        lights._good.clear()
        lights._prev.clear()
        lights._cfg.update(cob_ip="192.168.3.200", ceiling_ip="192.168.3.253")
        for key in ("cob", "ceiling"):
            lights.state[key].update(ok=False, on=False, bri=0, err="", at=0)
        self.connection = Mock()
        self.connection.__enter__ = Mock(return_value=self.connection)
        self.connection.__exit__ = Mock(return_value=False)

    def test_teto_sem_configuracao_nao_conecta(self):
        lights._cfg.pop("ceiling_ip")
        lights.state["ceiling"].update(ok=True, on=True, bri=100, err="antigo")
        with patch.object(lights.socket, "create_connection") as create:
            result = lights.ceiling(on=True, bri=35)
        create.assert_not_called()
        self.assertFalse(result["configured"])
        self.assertEqual(result["err"], "")
        self.assertFalse(result["on"])

    def test_endereco_duplicado_nao_controla_mesa(self):
        lights._cfg["ceiling_ip"] = lights._cfg["cob_ip"]
        with patch.object(lights.socket, "create_connection") as create:
            result = lights.ceiling(on=True)
        create.assert_not_called()
        self.assertIn("endereço", result["err"])

    def test_comandos_leitura_real_e_isolamento(self):
        old = copy.deepcopy(lights.state["cob"])
        with patch.object(lights.socket, "create_connection", return_value=self.connection) as create, \
             patch.object(lights, "_cob_status", side_effect=[{"on": False, "bri": 70}, {"on": True, "bri": 35}]) as status, \
             patch.object(lights.time, "sleep"):
            result = lights.ceiling(on=True, bri=35)
        create.assert_called_once_with(("192.168.3.253", 5577), 3)
        packets = [call.args[0] for call in self.connection.sendall.call_args_list]
        self.assertEqual(packets[0], bytes([0x31, 89, 0, 0, 0, 0, 0x0F, 0x99]))
        self.assertEqual(packets[1], bytes([0x71, 0x23, 0x0F, 0xA3]))
        self.assertEqual(status.call_args_list[0].kwargs, {"expected_model": 0x41})
        self.assertTrue(result["ok"])
        self.assertTrue(result["on"])
        self.assertEqual(result["bri"], 35)
        self.assertEqual(lights.state["cob"], old)

    def test_modelo_incorreto_impede_escrita(self):
        with patch.object(lights.socket, "create_connection", return_value=self.connection), \
             patch.object(lights, "_cob_status", side_effect=OSError("modelo diferente")):
            result = lights.ceiling(on=False, bri=5)
        self.connection.sendall.assert_not_called()
        self.assertFalse(result["ok"])

    def test_desligar_e_branco_sem_comandos_rgb(self):
        with patch.object(lights.socket, "create_connection", return_value=self.connection), \
             patch.object(lights, "_cob_status", side_effect=[{"on": True, "bri": 35}, {"on": False, "bri": 35}]), \
             patch.object(lights.time, "sleep"):
            lights.ceiling(on=False)
        self.connection.sendall.assert_called_once_with(bytes([0x71, 0x24, 0x0F, 0xA4]))

    def test_cob_mantem_protocolo_e_endereco(self):
        with patch.object(lights.socket, "create_connection", return_value=self.connection) as create, \
             patch.object(lights, "_cob_status", return_value={"on": True, "bri": 70}), \
             patch.object(lights.time, "sleep"):
            lights.cob(on=True, bri=70)
        create.assert_called_once_with(("192.168.3.200", 5577), 3)
        self.assertEqual(self.connection.sendall.call_args_list[0].args[0][1], 178)

    def test_apply_aceita_chamada_antiga_e_terceiro_controlador(self):
        with patch.object(lights, "cob") as cob, patch.object(lights, "ws") as ws, patch.object(lights, "ceiling") as ceiling:
            lights.apply({"on": True}, {"bri": 40})
            ceiling.assert_not_called()
            cob.assert_called_once_with(on=True)
            ws.assert_called_once_with(bri=40)
            lights.apply(None, None, {"on": False})
            ceiling.assert_called_once_with(on=False)

    def test_cenas_incluem_niveis_definidos(self):
        expected = {"jogar": 35, "filme": 8, "noite": 3, "acesas": 100}
        for scene, bri in expected.items():
            with patch.object(lights, "apply") as apply:
                lights.scene(scene)
                self.assertEqual(apply.call_args.args[2], {"on": True, "bri": bri})
        with patch.object(lights, "apply") as apply:
            lights.scene("apagar")
            self.assertEqual(apply.call_args.args[2], {"on": False})

    def test_parser_rejeita_modelo_e_usa_ultimo_quadro(self):
        def frame(model, level):
            data = bytes([0x81, model, 0x23, 0x61, 1, 5, level, 0, 0, 0, 3, 0, 0])
            return data + bytes([sum(data) & 255])
        sock = Mock()
        sock.recv.side_effect = [socket.timeout(), frame(0x41, 25) + frame(0x41, 255)]
        result = lights._cob_status(sock, expected_model=0x41)
        self.assertEqual(result["bri"], 100)
        sock.recv.side_effect = [socket.timeout(), frame(0x25, 255)]
        with self.assertRaises(OSError):
            lights._cob_status(sock, expected_model=0x41)

    def test_sondagem_de_fundo_inclui_teto(self):
        with patch.object(lights.threading, "Thread"), patch.object(lights, "cob") as cob, \
             patch.object(lights, "ceiling") as ceiling, patch.object(lights, "ws") as ws, \
             patch.object(lights.time, "sleep", side_effect=InterruptedError):
            with self.assertRaises(InterruptedError):
                lights.loop(lambda: lights._cfg, lambda: False, lambda: None)
        cob.assert_called_once()
        ceiling.assert_called_once()
        ws.assert_called_once()


if __name__ == "__main__":
    unittest.main()
