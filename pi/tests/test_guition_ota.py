"""OTA da Guition pelo navegador: Guition sempre simulada, placa real nunca
é contatada. Token fictício só nos testes."""
import hashlib
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "gamehub"))
import guition_ota as ota
import store

TOKEN = "token-ficticio-de-teste"
CFG = {"guition_host": "192.168.3.50"}
FIRMWARE = bytes([0xE9]) + b"\x00" * 4095


class FakeGuition:
    def __init__(self, fail=False):
        self.calls = []
        self.fail = fail

    def __call__(self, host, token, data, meta, progress):
        self.calls.append({"host": host, "token": token, "size": len(data),
                           "md5": meta["md5"]})
        progress(len(data) // 2)
        progress(len(data))
        if self.fail:
            raise ota.OtaError(502, "A Guition recusou a atualização.")
        return {"ok": True, "message": "Gravado; reiniciando."}


def service(fake=None, secret=TOKEN, max_bytes=None):
    return ota.GuitionOta(transport=fake or FakeGuition(),
                          secret_provider=lambda: (secret, "ambiente" if secret else ""),
                          max_bytes=max_bytes)


class GuitionOtaTests(unittest.TestCase):
    def test_sucesso_com_progresso_e_md5(self):
        fake = FakeGuition()
        svc = service(fake)
        job = svc.start(FIRMWARE, "Painel.bin", TOKEN, cfg=CFG, wait=True)
        self.assertEqual(job["phase"], "concluido")
        self.assertEqual(job["progress"], 100)
        self.assertEqual(job["md5"], hashlib.md5(FIRMWARE).hexdigest())
        self.assertEqual(fake.calls[0]["host"], "192.168.3.50")
        self.assertEqual(fake.calls[0]["md5"], job["md5"])
        self.assertNotIn(TOKEN, str(svc.status(CFG)))

    def test_token_errado_ou_ausente_recusa_sem_enviar(self):
        fake = FakeGuition()
        svc = service(fake)
        for given in ("errado", "", None):
            with self.assertRaises(ota.OtaError) as ctx:
                svc.start(FIRMWARE, "Painel.bin", given, cfg=CFG, wait=True)
            self.assertEqual(ctx.exception.status, 401)
        self.assertEqual(fake.calls, [])

    def test_sem_segredo_indisponivel_honesto(self):
        svc = service(secret="")
        status = svc.status(CFG)
        self.assertFalse(status["available"])
        self.assertFalse(status["secret_configured"])
        self.assertTrue(status["reasons"])
        with self.assertRaises(ota.OtaError) as ctx:
            svc.start(FIRMWARE, "Painel.bin", TOKEN, cfg=CFG, wait=True)
        self.assertEqual(ctx.exception.status, 503)

    def test_sem_endereco_da_guition_indisponivel(self):
        svc = service()
        with patch.dict(os.environ, {}, clear=False):
            os.environ.pop("GAMEHUB_GUITION_HOST", None)
            status = svc.status({})
            self.assertFalse(status["host_configured"])
            with self.assertRaises(ota.OtaError) as ctx:
                svc.start(FIRMWARE, "Painel.bin", TOKEN, cfg={}, wait=True)
            self.assertEqual(ctx.exception.status, 503)

    def test_arquivo_invalido_e_md5_divergente(self):
        svc = service()
        for data, name in ((b"nao e firmware" * 200, "Painel.bin"),
                           (FIRMWARE, "Painel.zip"),
                           (b"\xe9curto", "Painel.bin")):
            with self.assertRaises(ota.OtaError) as ctx:
                svc.start(data, name, TOKEN, cfg=CFG, wait=True)
            self.assertEqual(ctx.exception.status, 400)
        with self.assertRaises(ota.OtaError) as ctx:
            svc.start(FIRMWARE, "Painel.bin", TOKEN, cfg=CFG,
                      md5_expected="0" * 32, wait=True)
        self.assertEqual(ctx.exception.status, 400)

    def test_arquivo_grande_demais(self):
        svc = service(max_bytes=2048)
        with self.assertRaises(ota.OtaError) as ctx:
            svc.start(FIRMWARE, "Painel.bin", TOKEN, cfg=CFG, wait=True)
        self.assertEqual(ctx.exception.status, 413)

    def test_erro_da_guition_vira_estado_de_erro(self):
        svc = service(FakeGuition(fail=True))
        job = svc.start(FIRMWARE, "Painel.bin", TOKEN, cfg=CFG, wait=True)
        self.assertEqual(job["phase"], "erro")
        self.assertIn("recusou", job["error"])

    def test_host_valido_so_privado_ou_local(self):
        self.assertEqual(ota.valid_host("192.168.3.50"), "192.168.3.50")
        self.assertEqual(ota.valid_host("guition.local:8080"), "guition.local:8080")
        self.assertEqual(ota.valid_host("8.8.8.8"), "")
        self.assertEqual(ota.valid_host("http://192.168.3.50/ota"), "")
        self.assertEqual(ota.valid_host("exemplo.com"), "")

    def test_host_aprendido_da_placa(self):
        svc = service()
        self.assertTrue(svc.set_learned_host("192.168.3.77"))
        with patch.dict(os.environ, {}, clear=False):
            os.environ.pop("GAMEHUB_GUITION_HOST", None)
            host, source = svc.host({})
        self.assertEqual(host, "192.168.3.77")
        self.assertIn("aprendido", source)

    def test_segredo_em_arquivo_restrito(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "command-token"
            path.write_text(TOKEN + "\n", encoding="utf-8")
            os.chmod(path, 0o600)
            with patch.object(store, "DATA_DIR", folder), \
                    patch.dict(os.environ, {}, clear=False):
                os.environ.pop("GAMEHUB_GUITION_OTA_TOKEN", None)
                os.environ.pop("GAMEHUB_COMMAND_TOKEN", None)
                secret, source = ota._secret_from_env_or_file()
                self.assertEqual(secret, TOKEN)
                self.assertEqual(source, "arquivo restrito")
                os.chmod(path, 0o644)          # aberto demais: recusa
                secret, _ = ota._secret_from_env_or_file()
                self.assertEqual(secret, "")

    def test_contrato_publicado_sem_segredo(self):
        status = service().status(CFG)
        self.assertTrue(status["available"])
        self.assertEqual(status["contract"]["guition_endpoint"], "POST /ota/token")
        self.assertNotIn(TOKEN, str(status))


if __name__ == "__main__":
    unittest.main()
