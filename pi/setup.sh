#!/bin/bash
# GameHub (Raspberry Pi) - instala o servidor e o painel em tela cheia na TV.
# Roda no Pi com sudo, a partir da pasta que contém "gamehub/".
set -euo pipefail

APP=/opt/gamehub
DATA=/var/lib/gamehub
USER_NAME=gamehub

# Pacotes do Debian usados pelo servidor e pela tela (mesmos nomes no Pi e no mini PC x86-64).
DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends   python3 python3-venv python3-pip python3-flask python3-requests python3-pil python3-cryptography   python3-bleak python3-dbus-fast python3-websocket python3-protobuf python3-aiofiles   bluez rfkill cage chromium grim seatd curl ca-certificates fonts-noto-core fonts-noto-color-emoji

# O ambiente conserva acesso aos pacotes Debian e isola as bibliotecas dos consoles.
python3 -c "import venv, cryptography" 2>/dev/null || DEBIAN_FRONTEND=noninteractive apt-get install -y python3-venv python3-cryptography
if ! test -x /opt/gamehub-venv/bin/python; then
  python3 -m venv --system-site-packages /opt/gamehub-venv || {
    DEBIAN_FRONTEND=noninteractive apt-get install -y python3-venv
    python3 -m venv --system-site-packages /opt/gamehub-venv
  }
fi
/opt/gamehub-venv/bin/python -m pip install -r requirements-consoles.lock
/opt/gamehub-venv/bin/python -m pip install -r requirements-network.txt
/opt/gamehub-venv/bin/python -m pip install --no-user --only-binary=:all: -r requirements-camera.txt

install -d -o "$USER_NAME" -g "$USER_NAME" "$DATA"
chmod 700 "$DATA"
rm -rf "$APP"
cp -r gamehub "$APP"
chown -R root:root "$APP"

# O serviço pode solicitar apenas este comando fixo, sem argumentos.
install -o root -g root -m 755 gamehub-reboot /usr/local/sbin/gamehub-reboot
printf '%s\n' "$USER_NAME ALL=(root) NOPASSWD: /usr/local/sbin/gamehub-reboot \"\"" > /etc/sudoers.d/gamehub-reboot
chmod 440 /etc/sudoers.d/gamehub-reboot
visudo -cf /etc/sudoers.d/gamehub-reboot

# Servidor: busca os dados e serve o painel na porta 8080.
cat > /etc/systemd/system/gamehub.service <<EOF
[Unit]
Description=GameHub - servidor de dados
After=network-online.target
Wants=network-online.target

[Service]
User=$USER_NAME
Environment=GAMEHUB_DATA=$DATA
WorkingDirectory=$APP
ExecStart=/opt/gamehub-venv/bin/python $APP/app.py
Restart=always
RestartSec=5

[Install]
WantedBy=multi-user.target
EOF

# Tela: o Chromium em tela cheia dentro do "cage" (um gerenciador de janela
# mínimo), direto no HDMI, sem área de trabalho.
cat > /etc/systemd/system/gamehub-kiosk.service <<EOF
[Unit]
Description=GameHub - painel na TV
After=gamehub.service systemd-user-sessions.service
Wants=gamehub.service
Conflicts=getty@tty1.service

[Service]
User=$USER_NAME
PAMName=login
TTYPath=/dev/tty1
StandardInput=tty
StandardOutput=journal
Environment=XDG_RUNTIME_DIR=/run/user/1000
Environment=WLR_LIBINPUT_NO_DEVICES=1
ExecStartPre=/bin/sh -c 'for i in \$(seq 30); do curl -fs http://localhost:8080/ >/dev/null && exit 0; sleep 2; done'
ExecStart=/usr/bin/cage -s -- /usr/bin/chromium --kiosk --noerrdialogs --disable-infobars \
  --no-first-run --disable-translate --disable-features=Translate,TranslateUI --password-store=basic \
  --check-for-update-interval=31536000 --disk-cache-dir=/tmp/gh-cache \
  --enable-features=OverlayScrollbar --ozone-platform=wayland http://localhost:8080/tv
Restart=always
RestartSec=5

[Install]
WantedBy=graphical.target
EOF

# Luzes: a fita do PC é Bluetooth. O Bluetooth de dentro deste Pi está com
# defeito, então fica desligado e quem fala com a fita é um dongle USB.
python3 -c "import bleak" 2>/dev/null || DEBIAN_FRONTEND=noninteractive apt-get install -y python3-bleak
# MiSTer: o Zaparoo Core fala por WebSocket
python3 -c "import websocket" 2>/dev/null || DEBIAN_FRONTEND=noninteractive apt-get install -y python3-websocket
# TV Google TV (vendor/androidtvremote2) usa protobuf e aiofiles
python3 -c "import google.protobuf, aiofiles" 2>/dev/null || DEBIAN_FRONTEND=noninteractive apt-get install -y python3-protobuf python3-aiofiles
# Só no Raspberry Pi: o Bluetooth interno com defeito fica desligado.
if [ -f /boot/firmware/config.txt ]; then
  grep -q "^dtoverlay=disable-bt" /boot/firmware/config.txt || echo "dtoverlay=disable-bt" >> /boot/firmware/config.txt
fi
echo "options rfkill default_state=1" > /etc/modprobe.d/rfkill_default.conf
rfkill unblock bluetooth || true
usermod -aG bluetooth "$USER_NAME"

usermod -aG video,render,input "$USER_NAME"
systemctl enable --now seatd 2>/dev/null || true
usermod -aG _seatd "$USER_NAME" 2>/dev/null || true
loginctl enable-linger "$USER_NAME"
# Servidor 24 h: nunca suspender nem hibernar.
systemctl mask sleep.target suspend.target hibernate.target hybrid-sleep.target >/dev/null
systemctl set-default graphical.target
systemctl disable getty@tty1.service || true
systemctl daemon-reload
systemctl enable gamehub.service gamehub-kiosk.service
systemctl restart gamehub.service
systemctl restart gamehub-kiosk.service
echo SETUP-OK
