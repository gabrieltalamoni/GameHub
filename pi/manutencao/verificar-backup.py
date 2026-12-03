"""Confere um backup do GameHub sem instalar nada.

Uso:  python verificar-backup.py gamehub-backup-<host>-<data>.tar.gz [pasta-temporaria]

Verifica: SHA-256 do pacote (arquivo .sha256 ao lado), SHA-256 de cada arquivo do
MANIFESTO, abertura e integrity_check de cada banco SQLite, leitura de cada JSON e
contagem de linhas das tabelas. Imprime só nomes e contagens, nunca o conteúdo.
"""
import hashlib
import json
import sqlite3
import sys
import tarfile
import tempfile
from pathlib import Path


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def main(pkg, dest=None):
    pkg = Path(pkg)
    erros = []
    side = pkg.with_name(pkg.name + ".sha256")
    if side.exists():
        esperado = side.read_text().split()[0]
        if sha256(pkg) != esperado:
            erros.append("SHA-256 do pacote não confere")
        else:
            print("pacote: SHA-256 confere")
    else:
        print("aviso: arquivo .sha256 não encontrado; pulando conferência do pacote")

    tmp = Path(dest) if dest else Path(tempfile.mkdtemp(prefix="gh-restore-"))
    with tarfile.open(pkg) as t:
        for m in t.getmembers():   # recusa caminhos absolutos, "..", links e dispositivos
            if m.name.startswith(("/", "\\")) or ".." in Path(m.name).parts or not (m.isfile() or m.isdir()):
                raise SystemExit(f"entrada suspeita no pacote: {m.name}")
        t.extractall(tmp)
    raiz = next(p for p in tmp.iterdir() if p.is_dir())

    linhas = (raiz / "MANIFESTO.txt").read_text().splitlines()
    ruins = [l.split("  ", 1)[1] for l in linhas if sha256(raiz / l.split("  ", 1)[1]) != l.split()[0]]
    if ruins:
        erros.append(f"{len(ruins)} arquivos diferentes do manifesto: {ruins[:5]}")
    print(f"manifesto: {len(linhas) - len(ruins)}/{len(linhas)} arquivos conferem")

    for db in sorted((raiz / "dados").rglob("*.db")):
        con = sqlite3.connect(f"file:{db}?mode=ro", uri=True)
        ok = con.execute("pragma integrity_check").fetchone()[0]
        tabelas = [n for (n,) in con.execute("select name from sqlite_master where type='table'")]
        contagem = {n: con.execute(f'select count(*) from "{n}"').fetchone()[0] for n in tabelas}
        con.close()
        print(f"banco {db.relative_to(raiz)}: integrity_check={ok} {contagem}")
        if ok != "ok":
            erros.append(f"banco corrompido: {db.name}")

    for js in sorted((raiz / "dados").rglob("*.json")):
        try:
            json.loads(js.read_text(encoding="utf-8"))
        except Exception as e:
            erros.append(f"JSON inválido: {js.name} ({type(e).__name__})")
    print(f"json: {len(list((raiz / 'dados').rglob('*.json')))} arquivos lidos")

    for item in ("dados/config.json", "app/app.py", "sistema/systemd/gamehub.service"):
        if not (raiz / item).exists():
            erros.append(f"falta {item}")

    print(f"extraído em: {raiz}")
    if erros:
        print("FALHOU:")
        for e in erros:
            print("  -", e)
        return 1
    print("VERIFICACAO-OK")
    return 0


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:]))
