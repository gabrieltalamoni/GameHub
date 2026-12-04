#!/bin/sh
# Run locally on gamehub-mini: sudo sh /home/gamehub/apply_minipc_ws_csr.sh
set -eu

source_file=/home/gamehub/lights-csr.py
expected=a017d29a5915ef7d5db35221a9043d06813f131acab32145a2a35b514f8a0f5a
installed=/opt/gamehub/lights.py
config=/var/lib/gamehub/config.json
backup=/var/lib/gamehub-migration/ws-csr-$(date -u +%Y%m%dT%H%M%SZ)

[ "$(id -u)" -eq 0 ] || { echo 'Use sudo.' >&2; exit 1; }
[ "$(sha256sum "$source_file" | cut -d ' ' -f 1)" = "$expected" ] || {
    echo 'O arquivo preparado não passou na verificação.' >&2
    exit 1
}
mkdir -p "$backup"
chmod 700 "$backup"
cp -p "$installed" "$backup/lights.py"
cp -p "$config" "$backup/config.json"
chmod 600 "$backup/config.json"

rollback() {
    cp -p "$backup/lights.py" "$installed"
    cp -p "$backup/config.json" "$config"
    systemctl restart gamehub.service || true
}
complete=0
trap '[ "$complete" -eq 1 ] || rollback' EXIT

install -m 644 "$source_file" "$installed"
python3 - "$config" <<'PY'
import json
import os
import sys
from pathlib import Path

path = Path(sys.argv[1])
stat = path.stat()
data = json.loads(path.read_text(encoding='utf-8'))
data['ws_adapter_vendor'] = '0a12'
tmp = path.with_name(path.name + '.ws-csr-new')
tmp.write_text(json.dumps(data, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
os.chown(tmp, stat.st_uid, stat.st_gid)
os.chmod(tmp, stat.st_mode & 0o777)
os.replace(tmp, path)
PY

if ! systemctl restart gamehub.service; then
    exit 1
fi
sleep 3
if [ "$(systemctl is-active gamehub.service)" != active ] || \
   ! curl --fail --silent --output /dev/null http://127.0.0.1:8080/api/panel; then
    echo 'O serviço não passou na verificação; versão anterior restaurada.' >&2
    exit 1
fi
complete=1
trap - EXIT
echo 'Código e configuração da fita instalados; backend ativo.'
echo "Backup privado: $backup"
