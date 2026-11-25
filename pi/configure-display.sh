#!/bin/bash
# Calibra somente o painel do quiosque; não muda resolução nem boot do Pi.
set -euo pipefail
aspect="${1:-}"
case "$aspect" in
  3:2|16:10|16:9|auto) ;;
  *) echo 'Uso: sudo bash configure-display.sh {3:2|16:10|16:9|auto}' >&2; exit 2 ;;
esac
if [ "$(id -u)" -ne 0 ]; then
  echo 'Execute com sudo.' >&2
  exit 1
fi
systemctl cat gamehub-kiosk.service >/dev/null
profile=/etc/systemd/system/gamehub-kiosk.service.d/30-display-aspect.conf
if [ "$aspect" = auto ]; then
  rm -f -- "$profile"
else
  mkdir -p -- "$(dirname "$profile")"
  cat > "$profile" <<EOF
# GameHub: proporção física do monitor quando ele estica a entrada HDMI.
# Remova apenas este arquivo para voltar ao comportamento original.
[Service]
ExecStart=
ExecStart=/usr/bin/cage -s -- /usr/bin/chromium --kiosk --noerrdialogs --disable-infobars --no-first-run --disable-translate --disable-features=Translate,TranslateUI --password-store=basic --check-for-update-interval=31536000 --disk-cache-dir=/tmp/gh-cache --enable-features=OverlayScrollbar --ozone-platform=wayland http://localhost:8080/tv?aspect=$aspect
EOF
fi
systemctl daemon-reload
systemctl restart gamehub-kiosk.service
echo "GameHub: proporção $aspect aplicada somente ao quiosque."
