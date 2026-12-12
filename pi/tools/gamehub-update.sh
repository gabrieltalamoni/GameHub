#!/bin/sh
# Atualização do servidor com backup e rollback, por linha de comando no Pi.
# Uso: sudo sh gamehub-update.sh <pasta-com-arquivos-novos>
# Sem botão no site de propósito: rota web que instala código é superfície
# de ataque grande demais para a rede local sem autenticação forte.
set -eu
SRC=${1:?uso: gamehub-update.sh <pasta-com-arquivos-novos>}
STAMP=$(date +%Y%m%d-%H%M%S)
BACKUP=/opt/gamehub-backup-update-$STAMP.tgz
tar -czf "$BACKUP" -C /opt gamehub
echo "Backup: $BACKUP"
rollback() { echo "Falha; restaurando backup"; tar -xzf "$BACKUP" -C /opt; systemctl restart gamehub; exit 1; }
cp -a "$SRC"/. /opt/gamehub/ || rollback
find /opt/gamehub -name __pycache__ -type d -exec rm -rf {} + 2>/dev/null || true
systemctl restart gamehub || rollback
for i in 1 2 3 4 5 6 7 8 9 10; do
  if curl -fs http://127.0.0.1:8080/api/panel >/dev/null 2>&1 || curl -fs http://127.0.0.1:8080/api/system/health >/dev/null 2>&1; then
    echo "Atualizado e /api/panel respondendo. Rollback: tar -xzf $BACKUP -C /opt && systemctl restart gamehub"; exit 0
  fi; sleep 2
done
rollback
