#!/bin/bash
# GameHub - restaura os dados de um backup (backup-gamehub.sh) neste servidor.
#
# Uso:  sudo bash restaurar-gamehub.sh gamehub-backup-<host>-<data>.tar.gz
#
# Pré-requisito: GameHub instalado com setup.sh (usuário gamehub, /opt/gamehub,
# serviços). Restaura /var/lib/gamehub inteiro e os complementos de serviço
# (ex.: proporção da tela). Não mexe em rede, hostname nem Bluetooth do sistema.
#
# Segurança: os dados atuais são guardados antes em /var/lib/gamehub.antes-<data>.
# O serviço fica PARADO ao final; inicie com:  sudo systemctl start gamehub gamehub-kiosk
set -euo pipefail

PKG=${1:?Informe o arquivo .tar.gz do backup}
DATA=${GAMEHUB_DATA:-/var/lib/gamehub}
USER_NAME=gamehub
[ "$(id -u)" -eq 0 ] || { echo "Execute com sudo." >&2; exit 1; }
id "$USER_NAME" >/dev/null || { echo "Usuário $USER_NAME não existe: rode setup.sh antes." >&2; exit 1; }

if [ -f "$PKG.sha256" ]; then
  ( cd "$(dirname "$PKG")" && sha256sum -c "$(basename "$PKG").sha256" ) || { echo "Pacote corrompido." >&2; exit 1; }
fi

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
tar -C "$WORK" -xzf "$PKG"
B=$(find "$WORK" -mindepth 1 -maxdepth 1 -type d | head -1)
( cd "$B" && sha256sum --quiet -c MANIFESTO.txt ) || { echo "Manifesto não confere." >&2; exit 1; }

systemctl stop gamehub-kiosk.service gamehub.service 2>/dev/null || true

STAMP=$(date +%Y%m%d-%H%M%S)
if [ -d "$DATA" ] && [ -n "$(ls -A "$DATA" 2>/dev/null)" ]; then
  mv "$DATA" "$DATA.antes-$STAMP"
  echo "Dados anteriores guardados em $DATA.antes-$STAMP"
fi
install -d -m 700 -o "$USER_NAME" -g "$USER_NAME" "$DATA"
cp -a "$B/dados/." "$DATA/"
chown -R "$USER_NAME:$USER_NAME" "$DATA"
chmod 700 "$DATA"
for f in config.json psn_token.json ps5_credentials.json xbox_oauth.json tuya_cloud_pause.json tv_key.pem; do
  [ -f "$DATA/$f" ] && chmod 600 "$DATA/$f"
done

# Complementos de serviço (proporção da tela, ambiente dos consoles).
for d in "$B"/sistema/systemd/gamehub*.service.d; do
  [ -d "$d" ] && { mkdir -p "/etc/systemd/system/$(basename "$d")"; cp -a "$d/." "/etc/systemd/system/$(basename "$d")/"; }
done
systemctl daemon-reload

python3 - "$DATA" <<'PY'
import sqlite3, sys, pathlib
for db in pathlib.Path(sys.argv[1]).rglob("*.db"):
    ok = sqlite3.connect(f"file:{db}?mode=ro", uri=True).execute("pragma integrity_check").fetchone()[0]
    print(f"{db.name}: {ok}")
    if ok != "ok":
        sys.exit(1)
PY
echo "RESTAURACAO-OK (serviço parado; inicie quando for a hora)"
