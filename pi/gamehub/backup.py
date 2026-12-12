"""Backup automático local do GameHub: datado, compactado, com retenção e verificação.

O arquivo contém config e credenciais: permissões 0600, nunca vai para o Git.
Destino padrão /var/backups/gamehub (fora do diretório de dados); para cópia
externa, aponte GAMEHUB_BACKUP_DIR para um disco/NAS montado ou sincronize
essa pasta com a ferramenta que o dono já usa — nenhum serviço novo é acionado.
Restauração: pare o serviço, extraia o .tar.gz sobre /var/lib/gamehub
preservando dono/permissões, confira com `python3 backup.py verify <arquivo>`
antes, e suba o serviço. Teste em diretório temporário: `restore-test`.
"""
import hashlib, json, os, sys, tarfile, time
from pathlib import Path

DATA_DIR = Path(os.environ.get("GAMEHUB_DATA", "/var/lib/gamehub"))
BACKUP_DIR = Path(os.environ.get("GAMEHUB_BACKUP_DIR", "/var/backups/gamehub"))
KEEP = int(os.environ.get("GAMEHUB_BACKUP_KEEP", "14"))
INCLUDE_SUFFIXES = {".json", ".db", ".pem"}
SKIP_DIRS = {"img", "__pycache__"}

def _files(data_dir):
    return sorted(p for p in data_dir.rglob("*") if p.is_file()
                  and p.suffix in INCLUDE_SUFFIXES
                  and not (set(p.relative_to(data_dir).parts) & SKIP_DIRS))

def create(data_dir=DATA_DIR, backup_dir=BACKUP_DIR, keep=KEEP, now=None):
    now = time.time() if now is None else now
    backup_dir.mkdir(parents=True, exist_ok=True)
    try: os.chmod(backup_dir, 0o700)
    except OSError: pass
    name = "gamehub-backup-" + time.strftime("%Y%m%d-%H%M%S", time.localtime(now)) + ".tar.gz"
    dest = backup_dir / name
    tmp = backup_dir / (name + ".tmp")
    files = _files(Path(data_dir))
    with tarfile.open(tmp, "w:gz") as tar:
        for p in files: tar.add(p, arcname=str(p.relative_to(data_dir)))
    os.chmod(tmp, 0o600); os.replace(tmp, dest)
    digest = hashlib.sha256(dest.read_bytes()).hexdigest()
    (backup_dir / (name + ".sha256")).write_text(digest + "  " + name + "\n")
    status = {"known": True, "at": int(now), "file": name, "files": len(files),
              "bytes": dest.stat().st_size, "sha256": digest}
    (backup_dir / "status.json").write_text(json.dumps(status))
    for old in sorted(backup_dir.glob("gamehub-backup-*.tar.gz"))[:-keep] if keep > 0 else []:
        old.unlink(missing_ok=True)
        Path(str(old) + ".sha256").unlink(missing_ok=True)
    return status

def verify(path):
    path = Path(path)
    digest = hashlib.sha256(path.read_bytes()).hexdigest()
    sidecar = Path(str(path) + ".sha256")
    expected = sidecar.read_text().split()[0] if sidecar.exists() else None
    with tarfile.open(path, "r:gz") as tar: names = tar.getnames()
    return {"ok": expected is None or expected == digest, "sha256": digest, "files": names}

def restore_test(path, dest):
    dest = Path(dest); dest.mkdir(parents=True, exist_ok=True)
    with tarfile.open(path, "r:gz") as tar:
        for m in tar.getmembers():
            if m.name.startswith("/") or ".." in Path(m.name).parts: raise ValueError("caminho inseguro no backup")
        tar.extractall(dest)
    return sorted(str(p.relative_to(dest)) for p in dest.rglob("*") if p.is_file())

def status(backup_dir=BACKUP_DIR, now=None):
    try:
        s = json.loads((Path(backup_dir) / "status.json").read_text())
        s["known"] = True
        s["age_hours"] = round(((time.time() if now is None else now) - s["at"]) / 3600, 1)
        return s
    except (OSError, ValueError, KeyError):
        return {"known": False}

if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else "create"
    if cmd == "create": print(json.dumps(create()))
    elif cmd == "verify": print(json.dumps(verify(sys.argv[2])))
    elif cmd == "restore-test": print(json.dumps(restore_test(sys.argv[2], sys.argv[3])))
    elif cmd == "status": print(json.dumps(status()))
    else: raise SystemExit("uso: backup.py create|verify <arq>|restore-test <arq> <dest>|status")
