# GameHub — documento de continuidade

Estado em **2026-11-26**. O projeto agora está em **Git** (`C:\Users\gabri\Desktop\novo gamehub`, branch `master`, último commit `7c596e8`). Este documento substitui o `CONTINUIDADE.md` de 2026-11-09, que descrevia a entrega em ZIP e uma pasta sem versionamento.

> Convenção: **✅ verificado** = visto funcionando numa sessão; **⚠️ não verificado** = implementado, mas não testado na prática.

---

## 1. Objetivo e requisitos

Central de **jogos e casa** num **Raspberry Pi 3B**, controlada pelo celular (site), pelo PC (app de Windows), mostrada na TV da sala (Chromium em quiosque), na **Guition ESP32-P4** (painel de teto) e na **TCL do quarto** (navegador). O dono não programa e fala **português (Brasil)**: interface, mensagens e comentários em português.

Requisitos acumulados:
- Painel de jogos: Steam, RetroAchievements, Xbox, PlayStation, Switch 1 (Atmosphère), Switch 2 (Controle Parental), MiSTer FPGA.
- TV com poucas telas e presets escolhidos pelo celular; a tela principal é **Casa**, sem jogos.
- Tela Casa: clima, sensores, janelas, portões, escada, luzes, energia, linha do tempo.
- Unificar luzes: fita COB (Magic Home), fita WS2811 (SP110E por Bluetooth) e aparelhos Tuya; cenas; "acender ao jogar".
- Ligar/desligar o PC pelo hub; PS5 e Xbox.
- **Segurança:** portões e fechaduras Tuya são **somente leitura**, nunca recebem comando.
- Segredos só no `config.json` do Pi (0600); nunca no chat nem no código.
- O dono **não gosta de Home Assistant** — não propor HA.

## 2. Tecnologias e versões

| Parte | Tecnologia | Versão |
|---|---|---|
| Pi — SO | Raspberry Pi OS Lite 64-bit (Debian 13 trixie) | kernel 6.18.50+rpt-rpi-v8 |
| Pi — servidor | Python 3.13.5, Flask 3.1.1, requests 2.32.3, Pillow 11.1.0 | pacotes Debian |
| Pi — Bluetooth | bleak 0.22.3, dbus-fast 2.44.1 (BlueZ 5.82) | python3-bleak |
| Pi — MiSTer | websocket-client 1.8.0 | python3-websocket |
| Pi — TV da sala | cage 0.3.1 + Chromium 156 (Wayland, quiosque) | — |
| Frontend | HTML/CSS/JS puro, sem build; fontes Outfit/Inter | — |
| Windows | Python 3.11.0, PySide6-Essentials 6.8.1, openrgb-python 0.3.3, PyInstaller 6.11.1 | `windows/requirements.txt` |
| Guition | ESP32-P4, arduino-esp32 3.3.12, LovyanGFX | compila em 84% da flash |
| Banco | SQLite (`history.db`), tabelas criadas na abertura — **sem migrações** | — |

## 3. Estrutura

```
pi/
  setup.sh              instala/atualiza no Pi: /opt/gamehub + serviços gamehub e gamehub-kiosk
  config.example.json   modelo do config.json (sem segredos)
  requirements.txt      dependências (no Pi, instalar via apt)
  gamehub/
    app.py              Flask: rotas e laços de fundo (busca, Switch1, MiSTer, luzes, Tuya,
                        clima, importação de temperaturas, watchdog da TV)
    store.py            config/estado/histórico (SQLite), presets da TV, padrões
    fetchers.py         plataformas: Steam, RA, Xbox, PSN, Switch 1, Switch 2, MiSTer
    lights.py           COB Magic Home (TCP 5577) + WS2811 SP110E (BLE) + cenas + regras
    tuya.py             Tuya Cloud OpenAPI (HMAC próprio), dispositivos, energia, tela Casa
    temperature_history.py  histórico de 15 dias dos sensores, importação da nuvem
    energy_history.py   consumo diário por tomada, 90 dias guardados e 15 exibidos
    tv.py               TCL Google TV pelo protocolo do controle remoto
    weather.py          previsão Open-Meteo (sem chave)
    pc.py               Wake-on-LAN e fila de comandos para o app do Windows
    pc_metrics.py       sensores do PC
    consoles.py         PS5 e Xbox
    shutdown_all.py     desligar tudo, com exclusões e cancelamento
    static/             index.html+app.js+style.css (celular) · tv.html+tv.js+tv.css (TV)
                        casa.html+casa.js+casa.css (tela enxuta) · energy.js · temperatures.js
  tests/                118 testes (unittest)
firmware/Painel/        Guition ESP32-P4: Painel.ino, Model.h, board_hal, src/lcd, src/touch
windows/                app nativo (não copiado para este repositório)
ref/mm/                 código de terceiros (MiSTer Monitor), não usado
```

**Rotas (porta 8080):** `/`, `/tv`, `/casa`, `/api/state`, `/api/panel`, `/api/energy`, `/api/temperatures`, `/api/display` (GET/POST), `/api/lights` (GET/POST), `/api/tv` (GET/POST), `/api/pc` (GET/POST), `/api/pc/hello`, `/api/consoles` (GET/POST), `/api/consoles/jobs`, `/api/shutdown` (GET), `/api/shutdown/jobs`, `/api/shutdown/cancel-pc`, `/api/stats`, `/api/refresh`, `/api/config` (GET/POST), `/img`, `/nintendo`.

**Dados no Pi (`$GAMEHUB_DATA`, padrão `/var/lib/gamehub`):** `config.json` (0600), `state.json`, `history.db`, `energy.json`, `psn_token.json`, `ps5_credentials.json`, `sw1_games.json`, `mister_games.json`, `img/`.

## 4. Situação das funcionalidades

### Concluídas e verificadas
- ✅ 6 plataformas buscando dados; MiSTer só com simulador.
- ✅ TV da sala: telas Casa, Painel, Foco, Conquistas, Galeria, Semana, Relógio; presets pelo celular.
- ✅ Luzes: 5 cenas nas duas fitas; aba Luzes no celular.
- ✅ Tuya: 37 dispositivos; luzes e tomadas com liga/desliga e brilho; sensores; energia.
- ✅ Previsão Open-Meteo (Tambaú, SP).
- ✅ PC: Wake-on-LAN confirmado pelo dono; comandos chegam ao app do Windows.
- ✅ LEDs do PC via OpenRGB.
- ✅ **Histórico de temperaturas**: 15 dias, mínima/máxima com horário, em dias de São Paulo. No site, na Guition e no Windows. Retenção de 30 dias.
- ✅ **Histórico de consumo**: total diário por tomada em `energy_daily`, 90 dias guardados e 15 exibidos, custo pela `tarifa` (1,15). Em `/api/energy`, `/api/state`, `/api/panel`, no site (aba Histórico → Consumo) e na Guition.
- ✅ **Tela enxuta `/casa`**: clima, temperatura da casa, energia de hoje, luzes acesas, janelas e portões. Escala por `--u = min(1vw, 1.7778vh)`, medida em 1920x1080, 3840x2160 e 3840x1600 sem overflow.
- ✅ **TCL do quarto**: TV Bro instalado; `POST /api/tv {"action":"casa"}` abre a página; o Pi reabre sozinha depois de reiniciar (`tv_casa_loop`).
- ✅ **Guition**: aba Histórico com alternância Temperaturas/Consumo, gráfico e seleção de dia; firmware gravado e conferido por captura.

### Implementadas, ⚠️ não verificadas na prática
- MiSTer FPGA real (só simulador Zaparoo).
- Desligar/suspender/reiniciar o PC de verdade (só o comando "test").
- "Acender ao jogar" e "apagar no descanso" numa sessão real.
- Avisos do Windows e atalhos pressionados de verdade.
- kWh do dia comparado com o app Tuya.
- Toque real nos chips e barras da Guition (verificado só por renderização).

### Incompletas
- **Controle RF/IR Tuya** (hub "Controle Universal"): hub fora do ar e serviço IR Control Hub não autorizado.
- Comando de **desligar a TV**: o Pi responde ok, a TV continua ligada.
- Teclas da TV: funcionaram em alguns momentos (Home) e não em outros.

### Não iniciadas
- Câmera / DVR Intelbras.
- Xbox Series X (exige app no Azure).
- Integração com Alexa ou Google Home.

## 5. Problemas conhecidos

1. **`gamehub.local` resolve para IPv6 link-local no Windows** → ~2 s por requisição. Usar o IP.
2. **IP do Pi por DHCP:** hoje **192.168.3.107** (cabo). Achar por `arp -a` e o MAC `b8-27-eb` (Raspberry Pi Foundation). Sugestão: reserva de DHCP.
3. **Sensor do Portão Eletrônico oscila** (119 eventos/h). Mitigado com debounce de 30 s.
4. **Bluetooth:** interno do Pi morto (`dtoverlay=disable-bt`); dongle Realtek RTL8821CU.
5. **SP110E some após reiniciar o serviço** → `lights._bluez_prepare` desconecta via D-Bus.
6. **Magic Home responde com estado antigo** → `_cob_status` drena o socket.
7. **Tuya grátis:** relatório diário de energia retorna 28841101 → energia integrada pelo Pi.
8. **`pkill -f`/`pgrep -f` com texto no próprio comando SSH** derruba a sessão. Não usar.
9. **`arduino-cli upload` não aceita `--libraries`** (só `compile` aceita).
10. **Abrir a porta serial da Guition reseta a placa** → esperar ~6 s antes de enviar comando.
11. **`market://launch?id=` é rejeitado pela TCL**; enviar `market://details?id=` funciona.
12. **O TV Bro continua consultando `/api/state` em segundo plano** mesmo na tela inicial — não usar o poll como sinal de visibilidade.
13. **`.exe` sem assinatura** → SmartScreen avisa.

## 6. Decisões técnicas e restrições

- Pi é o **cérebro**; celular, TV, Guition e Windows só consomem a API. Sem Home Assistant.
- Sem build de frontend. **Nada de `filter: blur` CSS** na TV da sala (quebra no GPU do Pi).
- Imagens sempre pelo proxy `/img`; novos hosts entram em `IMG_HOSTS`.
- Segredos só no `config.json` do Pi; `/api/config` devolve segredos apenas como booleanos.
- Portões e fechaduras (`SECURITY_CATS`) nunca recebem comando.
- Dias e horários sempre em `America/Sao_Paulo` (`temperature_history.TZ`), nunca no fuso do sistema.
- Retenção e importação rodam fora do laço crítico da Tuya (thread própria, purge diário).
- Acesso SSH só por chave (`~/.ssh/gamehub_pi`), usuário `gamehub`.

## 7. Comandos

### Atualizar o Pi a partir deste repositório
```bash
scp -i ~/.ssh/gamehub_pi pi/gamehub/app.py gamehub@192.168.3.107:/tmp/gamehub-new/
ssh -i ~/.ssh/gamehub_pi gamehub@192.168.3.107 "sudo -n install -o root -g root -m 644 /tmp/gamehub-new/app.py /opt/gamehub/ && sudo -n rm -rf /opt/gamehub/__pycache__ && sudo -n systemctl restart gamehub"
```
Logs: `sudo journalctl -u gamehub -f`. Backup feito em 25/11: `/opt/gamehub-backup-20261125-165700`.

### Testes
```bash
cd pi && python -m unittest discover -s tests -q
```
118 testes, 108 ok. Os 10 erros são de `test_consoles` por falta do módulo `ps5_remoteplay` no Windows — limitação do ambiente, não do código.

### Guition
```bash
ARDUINO="C:/Users/gabri/AppData/Local/Programs/Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe"
FQBN="esp32:esp32:esp32p4:ChipVariant=prev3,PSRAM=enabled,FlashMode=qio,FlashFreq=80,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,UploadSpeed=115200"
"$ARDUINO" compile --fqbn "$FQBN" --libraries "C:/Users/gabri/Documents/Arduino/libraries" firmware/Painel
"$ARDUINO" upload -p COM9 --fqbn "$FQBN" firmware/Painel
```
Placa em **COM9** (ESP32-P4, MAC 80:f1:b2:d3:5d:97), IP **192.168.3.108**. Conferir sem tocar na tela: `curl http://192.168.3.108/tela.bmp?s=2` (BMP 640x360) e comandos seriais `aba N`, `consumo 0|1`, `tela`.

### TCL do quarto
```bash
curl -X POST -H "Content-Type: application/json" -d '{"action":"casa"}' http://192.168.3.107:8080/api/tv
curl http://192.168.3.107:8080/api/tv      # app, on, connected
```
TV em **192.168.3.172**, `TCL Smart TV Pro`, pareada.

## 8. Serviços externos (nomes, sem valores)

| Serviço | Onde configurar | Campos |
|---|---|---|
| Steam Web API | steamcommunity.com/dev/apikey | `steam_key` 🔒, `steam_id` |
| RetroAchievements | retroachievements.org/settings | `ra_user`, `ra_key` 🔒 |
| OpenXBL (Xbox) | xbl.io | `xbl_key` 🔒 |
| PlayStation (PSN) | cookie npsso | `psn_npsso` 🔒 |
| Nintendo Parental Controls | `/nintendo` no site | `nx_session` 🔒 |
| Switch 1 | IP do console | `sw1_ip` |
| MiSTer (Zaparoo, WS 7497) | IP do MiSTer | `mister_ip` |
| Tuya Cloud (Western America) | platform.tuya.com | `tuya_id`, `tuya_secret` 🔒, `tuya_region` |
| Open-Meteo | Config → Cidade | `city` |
| Magic Home / SP110E | — | `lights.cob_ip`, `lights.ws_mac` |
| PC (WoL) | aprendido do app do Windows | `pc_mac` |
| TCL | Config → TV | `tv_host`, `tv_paired`, `tv_casa` |
| OpenRGB SDK | 127.0.0.1:6742 | — |

🔒 = segredo (`SECRET_FIELDS` em `store.py`).

## 9. Próxima tarefa

Nenhuma pendente por decisão do dono. Candidatas, em ordem sugerida:

1. **Snapshot do DVR Intelbras** no cartão da casa (`/api/camera/<canal>.jpg` + `<img>` trocando a cada 1–2 s). Precisa do IP e do usuário do DVR; a senha vai pela página Config.
2. **Filtro de picos** nas leituras de temperatura (uma leitura falsa dentro de −50…100 °C vira a máxima do dia).
3. **Fallback de fuso** quando a imagem do Pi não tiver `tzdata`.
4. **Investigar o comando de desligar a TV**, que responde ok sem efeito.
5. **Alexa por emulação de Hue** (`fauxmo`/`hue-mock`), sem Home Assistant e sem nuvem.

**Concluída quando:** o recurso aparece na tela ou no endpoint correspondente e foi visto funcionando, não apenas compilando.
