"""Pacote de arte 2.6 da Guition servido pelo Pi: somente leitura, lista
fechada, manifesto/tamanhos/SHA-256 conferidos. Só arquivos temporários."""
import hashlib
import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1] / "gamehub"
sys.path.insert(0, str(ROOT))
import panel_assets  # noqa: E402
from flask import Flask  # noqa: E402


def build_package(root: Path):
    """Pacote válido com os tamanhos reais (conteúdo sintético)."""
    assets = []
    for i, (path, fmt, width, height) in enumerate(panel_assets.EXPECTED):
        size = width * height * (1 if fmt == "A8" else 2)
        data = bytes([i + 1]) * size
        full = root / path
        full.parent.mkdir(parents=True, exist_ok=True)
        full.write_bytes(data)
        assets.append({"path": path, "format": fmt, "width": width, "height": height,
                       "size_bytes": size, "sha256": hashlib.sha256(data).hexdigest()})
    manifest = {"schema_version": 1, "firmware_target": "2.6", "assets": assets}
    (root / "manifest.json").write_text(json.dumps(manifest), encoding="utf-8")
    return manifest


class PanelAssetsTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.data = Path(self.tmp.name)
        self.pkg = self.data / "panel-assets" / "2.6"
        self.pkg.mkdir(parents=True)
        self.old_data_dir = panel_assets.store.DATA_DIR
        panel_assets.store.DATA_DIR = str(self.data)
        app = Flask(__name__)
        app.register_blueprint(panel_assets.bp)
        self.client = app.test_client()

    def tearDown(self):
        panel_assets.store.DATA_DIR = self.old_data_dir
        self.tmp.cleanup()

    def test_pacote_ausente_e_404(self):
        r = self.client.get("/api/panel-assets/2.6/manifest.json")
        self.assertEqual(r.status_code, 404)
        self.assertFalse(r.get_json()["ok"])

    def test_manifesto_valido_com_package_id(self):
        build_package(self.pkg)
        r = self.client.get("/api/panel-assets/2.6/manifest.json")
        self.assertEqual(r.status_code, 200)
        body = r.get_json()
        self.assertEqual(body["firmware_target"], "2.6")
        self.assertEqual(len(body["assets"]), 6)
        self.assertEqual(len(body["package_id"]), 64)

    def test_arquivos_por_indice_da_lista_fechada(self):
        manifest = build_package(self.pkg)
        for i, entry in enumerate(manifest["assets"]):
            r = self.client.get(f"/api/panel-assets/2.6/files/{i}")
            self.assertEqual(r.status_code, 200)
            self.assertEqual(len(r.data), entry["size_bytes"])
            self.assertEqual(hashlib.sha256(r.data).hexdigest(), entry["sha256"])
            self.assertEqual(r.headers["X-GameHub-Sha256"], entry["sha256"])

    def test_indice_fora_da_lista_e_404(self):
        build_package(self.pkg)
        self.assertEqual(self.client.get("/api/panel-assets/2.6/files/6").status_code, 404)
        self.assertEqual(self.client.get("/api/panel-assets/2.6/files/-1").status_code, 404)

    def test_sem_caminho_arbitrario(self):
        build_package(self.pkg)
        for url in ("/api/panel-assets/2.6/files/..%2fmanifest.json",
                    "/api/panel-assets/2.6/room/room_base.rgb565",
                    "/api/panel-assets/2.6/manifest.json/extra"):
            self.assertIn(self.client.get(url).status_code, (404, 405))

    def test_byte_trocado_recusa_o_pacote_inteiro(self):
        build_package(self.pkg)
        target = self.pkg / "room" / "room_base.rgb565"
        data = bytearray(target.read_bytes())
        data[1000] ^= 0x55
        target.write_bytes(data)
        r = self.client.get("/api/panel-assets/2.6/manifest.json")
        self.assertEqual(r.status_code, 409)
        self.assertIn("SHA-256", r.get_json()["message"])
        self.assertEqual(self.client.get("/api/panel-assets/2.6/files/0").status_code, 409)

    def test_arquivo_truncado_recusa(self):
        build_package(self.pkg)
        target = self.pkg / "room" / "room_tv_glow.a8"
        target.write_bytes(target.read_bytes()[:-10])
        r = self.client.get("/api/panel-assets/2.6/manifest.json")
        self.assertEqual(r.status_code, 409)

    def test_manifesto_incompativel_recusa(self):
        manifest = build_package(self.pkg)
        manifest["firmware_target"] = "2.5"
        (self.pkg / "manifest.json").write_text(json.dumps(manifest), encoding="utf-8")
        self.assertEqual(
            self.client.get("/api/panel-assets/2.6/manifest.json").status_code, 409)

    def test_arquivo_extra_no_manifesto_recusa(self):
        manifest = build_package(self.pkg)
        manifest["assets"].append(dict(manifest["assets"][0], path="room/extra.a8"))
        (self.pkg / "manifest.json").write_text(json.dumps(manifest), encoding="utf-8")
        self.assertEqual(
            self.client.get("/api/panel-assets/2.6/manifest.json").status_code, 409)

    def test_somente_leitura(self):
        build_package(self.pkg)
        self.assertEqual(
            self.client.post("/api/panel-assets/2.6/manifest.json").status_code, 405)
        self.assertEqual(
            self.client.post("/api/panel-assets/2.6/files/0").status_code, 405)


if __name__ == "__main__":
    unittest.main()
