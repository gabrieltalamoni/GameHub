"""Testes de limites de autorização e de comportamento, sem consoles físicos."""
import asyncio
import importlib.util
import sys
import types
import unittest
from pathlib import Path
from unittest.mock import AsyncMock, patch, Mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "gamehub"))
import consoles


class ConsolesTests(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        consoles._cfg = {"consoles": {"ps5_host": "192.168.1.10", "ps5_id": "hardware"}}
        consoles._auth_pending = None
        consoles._ps5_wake_after = 0.0

    def test_erro_nao_vaza_valores_de_excecoes(self):
        self.assertNotIn("TOKEN", consoles._friendly(ValueError("TOKEN secreto")))
        self.assertEqual(consoles._friendly(consoles.ConsoleError("Mensagem segura")), "Mensagem segura")

    def test_entrada_invalida_sem_agendar(self):
        for console, action in (({}, "wake"), ("ps5", []), ("unknown", "wake"), ("ps5", "reboot")):
            self.assertFalse(consoles.command(console, action, {})["ok"])

    async def test_troca_de_identidade_bloqueia_estado(self):
        device = types.SimpleNamespace(id="outro", type="PS5", name="Outro", status="AWAKE")
        with patch("ps5_remoteplay.get_device", AsyncMock(return_value=device)), patch.object(consoles.store, "load_json", return_value={}):
            await consoles._refresh_ps5()
        self.assertFalse(consoles.state["ps5"]["available"])
        self.assertIn("outro aparelho", consoles.state["ps5"]["err"])

    async def test_pin_invalido_nao_alcanca_rede(self):
        with patch("ps5_remoteplay.registration.register", AsyncMock()) as register:
            for pin in ("123", "abcdefgh", "１２３４５６７８"):
                with self.assertRaises(consoles.ConsoleError):
                    await consoles._pair_ps5(pin)
            register.assert_not_called()

    async def test_credencial_de_outro_ps5_nao_envia(self):
        with patch.object(consoles.store, "load_json", return_value={"host_id": "outro", "credentials": {}}), patch("ps5_remoteplay.wake", AsyncMock()) as wake:
            with self.assertRaises(consoles.ConsoleError):
                await consoles._ps5_power("wake", None)
            wake.assert_not_called()

    async def test_estado_nao_confunde_ausencia_com_desligado(self):
        with patch("ps5_remoteplay.get_device", AsyncMock(side_effect=TimeoutError())), \
                patch("ps5_remoteplay.discover", AsyncMock(return_value=[])), \
                patch.object(consoles.store, "load_json", return_value={}):
            await consoles._refresh_ps5()
        self.assertEqual(consoles.state["ps5"]["power"], "unknown")

    async def test_ps5_repouso_tem_periodo_de_estabilizacao_sem_prorrogar(self):
        device = types.SimpleNamespace(id="hardware", type="PS5", name="PS5", status="STANDBY")
        consoles.state["ps5"]["power"] = "on"
        with patch("ps5_remoteplay.get_device", AsyncMock(return_value=device)), \
                patch.object(consoles.store, "load_json", return_value={}), \
                patch.object(consoles.time, "monotonic", return_value=100):
            await consoles._refresh_ps5()
            first = consoles._ps5_wake_after
            await consoles._refresh_ps5()
        self.assertEqual(first, 130)
        self.assertEqual(consoles._ps5_wake_after, first)

    async def test_ps5_descoberta_recupera_endereco_sem_trocar_pareamento(self):
        from ps5_remoteplay.errors import DeviceNotFound
        device = types.SimpleNamespace(id="hardware", type="PS5", name="PS5", status="AWAKE", host="192.168.1.20")
        with patch("ps5_remoteplay.get_device", AsyncMock(side_effect=DeviceNotFound())), \
                patch("ps5_remoteplay.discover", AsyncMock(return_value=[device])), \
                patch.object(consoles.store, "load_json", return_value={"host_id": "hardware", "credentials": {"saved": True}}), \
                patch.object(consoles, "_save_settings") as save:
            await consoles._refresh_ps5()
        self.assertTrue(consoles.state["ps5"]["available"])
        self.assertTrue(consoles.state["ps5"]["paired"])
        self.assertEqual(consoles.state["ps5"]["host"], device.host)
        save.assert_called_once_with(ps5_host=device.host)

    async def test_ps5_descoberta_nao_substitui_aparelho_por_outro(self):
        from ps5_remoteplay.errors import DeviceNotFound
        device = types.SimpleNamespace(id="outro", type="PS5", name="Outro", status="AWAKE", host="192.168.1.20")
        with patch("ps5_remoteplay.get_device", AsyncMock(side_effect=DeviceNotFound())), \
                patch("ps5_remoteplay.discover", AsyncMock(return_value=[device])), \
                patch.object(consoles.store, "load_json", return_value={}), \
                patch.object(consoles, "_save_settings") as save:
            await consoles._refresh_ps5()
        self.assertFalse(consoles.state["ps5"]["available"])
        save.assert_not_called()

    async def test_ps5_aguarda_repouso_antes_de_enviar_um_unico_despertar(self):
        saved = {"host_id": "hardware", "credentials": {"saved": True}}
        consoles.state["ps5"]["power"] = "standby"
        consoles._ps5_wake_after = 130
        events = []
        async def pause(seconds):
            events.append(("wait", seconds))
        async def send(*args):
            events.append(("wake",))
        with patch.object(consoles.store, "load_json", return_value=saved), \
                patch("ps5_remoteplay.Credentials.from_dict"), \
                patch.object(consoles, "_refresh_ps5", AsyncMock()), \
                patch.object(consoles.time, "monotonic", return_value=100), \
                patch.object(consoles.asyncio, "sleep", AsyncMock(side_effect=pause)), \
                patch("ps5_remoteplay.wake", AsyncMock(side_effect=send)), \
                patch("ps5_remoteplay.wait_for_status", AsyncMock()):
            await consoles._ps5_power("wake", None)
        self.assertEqual(events, [("wait", 30), ("wake",)])

    async def test_ps5_sem_confirmacao_nao_anuncia_sucesso_nem_reenvia(self):
        saved = {"host_id": "hardware", "credentials": {"saved": True}}
        consoles.state["ps5"]["power"] = "standby"
        with patch.object(consoles.store, "load_json", return_value=saved), \
                patch("ps5_remoteplay.Credentials.from_dict"), \
                patch.object(consoles, "_refresh_ps5", AsyncMock()), \
                patch("ps5_remoteplay.wake", AsyncMock()) as send, \
                patch("ps5_remoteplay.wait_for_status", AsyncMock(side_effect=TimeoutError)):
            with self.assertRaises(consoles.ConsoleError):
                await consoles._ps5_power("wake", None)
        send.assert_awaited_once()

    async def test_csrf_e_expiracao(self):
        consoles.begin_auth()
        with self.assertRaises(consoles.ConsoleError):
            await consoles._finish_auth({"state": "errado", "code": "x"})
        consoles._auth_pending["expires"] = 0
        with self.assertRaises(consoles.ConsoleError):
            await consoles._finish_auth({"state": consoles._auth_pending["state"], "code": "x"})

    def test_pkce_e_segredos_fora_do_estado(self):
        auth = consoles.begin_auth()
        self.assertIn("code_challenge_method=S256", auth["url"])
        public = str(consoles.status())
        self.assertNotIn(consoles._auth_pending["verifier"], public)
        self.assertNotIn(auth["state"], public)

    async def test_reautorizacao_falha_preserva_sessao_existente(self):
        auth = consoles.begin_auth()
        previous = types.SimpleNamespace(aclose=AsyncMock())
        consoles._session = previous
        new = types.SimpleNamespace(post=AsyncMock(side_effect=ConnectionError()), aclose=AsyncMock())
        with patch("xbox.webapi.common.signed_session.SignedSession", return_value=new):
            with self.assertRaises(ConnectionError):
                await consoles._finish_auth({"state": auth["state"], "code": "codigo"})
        self.assertIs(consoles._session, previous)
        previous.aclose.assert_not_called()

    async def test_xbox_sem_permissao_nao_envia(self):
        consoles.state["xbox"].update(available=True, can_wake=False)
        with patch.object(consoles, "_refresh_xbox", AsyncMock()), patch.object(consoles, "_xbox_client", AsyncMock()) as client:
            with self.assertRaises(consoles.ConsoleError):
                await consoles._xbox_power("wake")
            client.assert_not_called()

    async def test_consulta_nao_autentica_sem_token(self):
        with patch.object(consoles.store, "load_json", return_value={}), patch.object(consoles, "_xbox_client", AsyncMock()) as client:
            await consoles._refresh_xbox()
            client.assert_not_called()

    async def test_resposta_reduzida_da_microsoft_e_aceita(self):
        consoles._cfg["consoles"]["xbox_id"] = "id"
        consoles.state["xbox"].update(available=True, can_wake=True)
        accepted = Mock()
        accepted.json.return_value = {"status": {"errorCode": "OK"}, "opId": "op"}
        completed = Mock()
        completed.json.return_value = {"opStatusList": [{"opId": "op", "operationStatus": "Succeeded", "succeeded": True}]}
        session = types.SimpleNamespace(post=AsyncMock(return_value=accepted), get=AsyncMock(return_value=completed))
        client = types.SimpleNamespace(session=session)
        with patch.object(consoles, "_refresh_xbox", AsyncMock()), patch.object(consoles, "_xbox_client", AsyncMock(return_value=client)), patch.object(asyncio, "sleep", AsyncMock()):
            result = await consoles._xbox_power("sleep")
        self.assertIn("concluída", result)
        self.assertEqual(session.post.await_count, 1)
        self.assertEqual(session.post.call_args.kwargs["json"]["command"], "TurnOff")

    async def test_xbox_sem_id_operacao_nao_reenvia(self):
        consoles.state["xbox"].update(available=True, can_wake=True)
        response = Mock()
        response.json.return_value = {"status": {"errorCode": "OK"}}
        session = types.SimpleNamespace(post=AsyncMock(return_value=response))
        with patch.object(consoles, "_refresh_xbox", AsyncMock()), patch.object(consoles, "_xbox_client", AsyncMock(return_value=types.SimpleNamespace(session=session))):
            with self.assertRaises(consoles.ConsoleError):
                await consoles._xbox_power("wake")
        self.assertEqual(session.post.await_count, 1)

    async def test_id_xbox_so_pode_vir_da_conta(self):
        consoles._locks = {"xbox": asyncio.Lock()}
        consoles.state["xbox"]["devices"] = [{"id": "conhecido"}]
        with patch.object(consoles, "_save_settings") as save:
            with self.assertRaises(consoles.ConsoleError):
                await consoles._execute("xbox", "select", {"id": "inventado"})
            save.assert_not_called()


if __name__ == "__main__":
    unittest.main()
