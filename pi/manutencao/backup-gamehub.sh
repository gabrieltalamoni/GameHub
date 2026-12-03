#!/bin/bash
# GameHub - backup completo do servidor (Raspberry Pi ou mini PC), sem parar o serviço.
#
# Uso (no servidor):  sudo bash backup-gamehub.sh [pasta-de-saida]
# Gera gamehub-backup-<host>-<data>.tar.gz e um .sha256 ao lado.
#
# Conteúdo:
#   dados/        /var/lib/gamehub inteiro; bancos SQLite copiados pela API de backup
#                 (cópia consistente mesmo com o serviço gravando)
#   app/          /opt/gamehub (código instalado)
#   sistema/      serviços systemd e complementos, sudoers, modprobe/udev do GameHub,
#                 hostname, fuso, rede e config.txt do Pi (quando existe)
#   inventario/   pacotes apt, pacotes do ambiente Python, adaptadores USB e Bluetooth
#   MANIFESTO.txt lista de arquivos com SHA-256
#
# ATENÇÃO: o arquivo contém senhas e tokens (config.json, credenciais dos consoles,
# certificado da TV). Guarde fora do Git e de pastas sincronizadas públicas.
set -euo pipefail

DATA=${GAMEHUB_DATA:-/var/lib/gamehub}
APP=/opt/gamehub
VENV=/opt/gamehub-venv
OUT=${1:-/root}
STAMP=$(date +%Y%m%d-%H%M%S)
NAME="gamehub-backup-$(hostname)-$STAMP"

[ "$(id -u)" -eq 0 ] || { echo "Execute com sudo." >&2; exit 1; }
[ -d "$DATA" ] || { echo "Pasta de dados não encontrada: $DATA" >&2; exit 1; }

umask 077
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
B="$WORK/$NAME"
mkdir -p "$B/dados" "$B/app" "$B/sistema" "$B/inventario"

# 1. Dados: arquivos comuns copiados como estão; bancos pela API de backup do SQLite.
tar -C "$DATA" --exclude='*.db' --exclude='*.db-wal' --exclude='*.db-shm' -cf - . | tar -C "$B/dados" -xpf -
while IFS= read -r -d '' db; do
  rel=${db#"$DATA"/}
  mkdir -p "$B/dados/$(dirname "$rel")"
  python3 - "$db" "$B/dados/$rel" <<'PY'
import sqlite3, sys
src = sqlite3.connect(f"file:{sys.argv[1]}?mode=ro", uri=True, timeout=30)
dst = sqlite3.connect(sys.argv[2])
src.backup(dst)
ok = dst.execute("pragma integrity_check").fetchone()[0]
dst.close(); src.close()
if ok != "ok":
    sys.exit(f"integrity_check falhou em {sys.argv[1]}: {ok}")
PY
done < <(find "$DATA" -type f -name '*.db' -print0)
chown -R --reference="$DATA" "$B/dados"

# 2. Código instalado.
cp -a "$APP/." "$B/app/"
find "$B/app" -name __pycache__ -type d -prune -exec rm -rf {} +

# 3. Sistema: somente o que é do GameHub ou descreve o ambiente.
mkdir -p "$B/sistema/systemd"
cp -a /etc/systemd/system/gamehub*.service "$B/sistema/systemd/" 2>/dev/null || true
for d in /etc/systemd/system/gamehub*.service.d; do [ -d "$d" ] && cp -a "$d" "$B/sistema/systemd/"; done
for f in /etc/sudoers.d/gamehub* /usr/local/sbin/gamehub* /etc/modprobe.d/gamehub* /etc/modprobe.d/rfkill_default.conf \
         /etc/modprobe.d/blacklist-8192cu.conf /etc/udev/rules.d/*gamehub* /etc/hostname /etc/hosts /etc/timezone \
         /boot/firmware/config.txt /boot/firmware/cmdline.txt; do
  [ -e "$f" ] && { mkdir -p "$B/sistema$(dirname "$f")"; cp -a "$f" "$B/sistema$f"; }
done
ls /etc/NetworkManager/system-connections >/dev/null 2>&1 && \
  cp -a /etc/NetworkManager/system-connections "$B/sistema/NetworkManager-connections"

# 4. Inventário (texto, sem segredos).
I="$B/inventario"
{ cat /etc/os-release; uname -a; } > "$I/sistema.txt"
dpkg-query -W -f='${Package}\t${Version}\t${Architecture}\n' > "$I/apt.txt"
[ -x "$VENV/bin/pip" ] && "$VENV/bin/pip" freeze --all > "$I/pip-venv.txt" 2>/dev/null || true
systemctl list-unit-files --state=enabled --no-legend > "$I/servicos-habilitados.txt" || true
systemctl list-timers --all --no-legend > "$I/timers.txt" || true
crontab -l -u root > "$I/cron-root.txt" 2>&1 || true
lsusb > "$I/usb.txt" 2>&1 || true
ls -l /sys/class/bluetooth > "$I/bluetooth.txt" 2>&1 || true
ip -br addr > "$I/rede.txt"; ip route >> "$I/rede.txt"
python3 -c "import json,sys; c=json.load(open(sys.argv[1])); print('\n'.join(sorted(c)))" \
  "$DATA/config.json" > "$I/config-chaves.txt" 2>/dev/null || true

# 5. Manifesto e pacote final.
( cd "$B" && find . -type f ! -name MANIFESTO.txt -print0 | sort -z | xargs -0 sha256sum ) > "$B/MANIFESTO.txt"
mkdir -p "$OUT"
tar -C "$WORK" -czf "$OUT/$NAME.tar.gz" "$NAME"
( cd "$OUT" && sha256sum "$NAME.tar.gz" > "$NAME.tar.gz.sha256" )
chmod 600 "$OUT/$NAME.tar.gz" "$OUT/$NAME.tar.gz.sha256"
echo "BACKUP-OK $OUT/$NAME.tar.gz ($(du -h "$OUT/$NAME.tar.gz" | cut -f1), $(wc -l < "$B/MANIFESTO.txt") arquivos)"
