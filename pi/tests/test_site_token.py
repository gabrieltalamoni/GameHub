"""Token do site: lógica pura de token.js (via Node) e fiação das páginas."""
import shutil, subprocess, unittest
from pathlib import Path

STATIC = Path(__file__).resolve().parents[1] / "gamehub" / "static"

SCRIPT = r"""
const assert = require("assert");
const t = require(process.argv[1]);
const mem = () => { const m = new Map(); return {
  getItem: k => m.has(k) ? m.get(k) : null,
  setItem: (k, v) => m.set(k, v), removeItem: k => m.delete(k) }; };
const s = mem();
assert.strictEqual(t.has(s), false);
assert.strictEqual(t.save("  token-ficticio  ", s), true);
assert.strictEqual(t.read(s), "token-ficticio");       // aparado ao salvar
assert.strictEqual(s.getItem("gamehub_token"), "token-ficticio");
t.remove(s);
assert.strictEqual(t.has(s), false);
assert.strictEqual(t.save("   ", s), false);           // vazio não salva
assert.strictEqual(t.has(s), false);
// POST ganha o cabeçalho, preservando os demais e o corpo/sinal.
const init = { method: "POST", headers: { "Content-Type": "application/json" },
               body: "{}", signal: "sinal" };
const out = t.withToken(init, "token-ficticio");
assert.strictEqual(out.headers.get("X-GameHub-Token"), "token-ficticio");
assert.strictEqual(out.headers.get("Content-Type"), "application/json");
assert.strictEqual(out.body, "{}");
assert.strictEqual(out.signal, "sinal");
// GET e POST sem token passam intactos (mesmo objeto).
const get = { method: "GET" };
assert.strictEqual(t.withToken(get, "token-ficticio"), get);
assert.strictEqual(t.withToken(init, ""), init);
assert.strictEqual(t.withToken(undefined, "token-ficticio"), undefined);
// Cabeçalho já presente não é sobrescrito.
const preset = { method: "post", headers: { "X-GameHub-Token": "outro" } };
assert.strictEqual(t.withToken(preset, "token-ficticio").headers.get("X-GameHub-Token"), "outro");
console.log("ok");
"""

class SiteToken(unittest.TestCase):
    def test_logica_pura(self):
        node = shutil.which("node")
        if not node:
            self.skipTest("node indisponível")
        r = subprocess.run([node, "-e", SCRIPT, str(STATIC / "token.js")],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("ok", r.stdout)

    def test_paginas_carregam_token_antes_dos_comandos(self):
        for page, first in (("index.html", "consoles.js"), ("pixel.html", "pixel.js"),
                            ("tv-preview.html", "tv-preview.js")):
            html = (STATIC / page).read_text(encoding="utf-8")
            self.assertIn("/static/token.js", html, page)
            self.assertLess(html.index("token.js"), html.index(first), page)

    def test_campo_discreto_na_aba_servidor(self):
        html = (STATIC / "index.html").read_text(encoding="utf-8")
        self.assertIn('type="password" id="server-cmdtoken-input"', html)
        self.assertIn('id="server-cmdtoken-save"', html)
        self.assertIn('id="server-cmdtoken-remove"', html)
        server = (STATIC / "server.js").read_text(encoding="utf-8")
        self.assertIn("GameHubToken.save", server)
        self.assertNotIn("GameHubToken.read", server)  # valor salvo nunca exibido

if __name__ == "__main__":
    unittest.main()
