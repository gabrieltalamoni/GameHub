# GameHub — documento de continuidade

Estado em **2026-12-05**. Interface Guition **2.6.16 instalada e conferida em captura real de 640×400**: build `2026-12-03-guition-v2.6.16` em `app1`, branch `codex/guition-v2.6-sala` no commit `9ade0da`, **unificada no `master`** pelo merge `f036410` (seguido de `cd0c855`). Servidor no **Raspberry Pi** `192.168.3.107`, `gamehub` `enabled` + `active`. Ver §11 para o estado detalhado desta rodada.

**Versão instalada:** interface Guition **2.6.16**, build `2026-12-03-guition-v2.6.16`, partição ativa `app1`, conferida em capturas reais de 640×400. O mini PC foi **abandonado** por decisão do dono (§11). A 2.6.9 continua sendo o ponto de rollback conhecido com toque funcionando.

**Versão anterior preservada de 01/12/2026:** interface Guition **2.4 instalada e conferida em captura real de 1280×800**: build `2026-12-01-guition-v2.4` em `app0`, `app1` preservando a 2.3, branch `codex/guition-v2.4-92ef489` no commit `1ebf760` enviada ao `origin`. Tela cheia com `JD9365_UI_INSET 0`, Home de 14 cartões e 7 atalhos nas coordenadas de `04-layout.json`. Gravação por cabo em COM9 com hash verificado; rollback testado de verdade (`slot0 seq=6` → 2.3, `slot1 seq=7` → 2.4) e persistência conferida em três reinícios. Backend `home_charts` implantado no Pi em 01/12, com backup em `/var/backups/gamehub-before-guition-v24-api-20261201-174618.tgz`; as 12 páginas internas foram capturadas em 1280×800. Backup verificável em `C:\Users\gabri\Documents\GameHub-backups\guition-2.4-20261201`. Ver **ATUALIZACAO-GUITION-2.4-2026-12-01.md**.

**Versão anterior preservada de 30/11/2026:** interface Guition **2.3**, build `2026-11-30-guition-v2.3`, partição ativa `app1`, conferida em capturas físicas de 1280×720. O dono autorizou a gravação e informou a conexão USB; os envios pela rede não concluíram, então a instalação foi feita pelo cabo, com leitura de volta e SHA-256 verificado. `app0` conserva o firmware anterior. API `home_status` instalada com backup no Pi. Ver **ATUALIZACAO-GUITION-2.3-2026-11-30.md** para prova de instalação, capturas reais e retorno. A revisão foi registrada na branch `codex/guition-v2.3-31ff84028f89` e incorporada ao master por avanço direto, preservando a branch de segurança em `31ff840`.

**Versão anterior preservada de 29/11/2026:** projeto em **C:\Users\gabri\Desktop\novo gamehub**, retorno disponível em `31ff840`. Atualização mais recente: **ATUALIZACAO-CAMERAS-QUADRO-2026-11-29.md**. DVR Intelbras cadastrado: quadro 2×2 dos canais 1, 5, 7 e 8 no site e na Guition, com ciclo compartilhado de 30 segundos e alternativa RTSP de um quadro para o canal 7. Guition atualizada por OTA para `2026-11-29-cameras-quadro-30s`, em `app0`. OTA e relógio com clima após 15 minutos sem toque estão documentados em **ATUALIZACAO-OTA-RELOGIO-CAMERAS-2026-11-29.md**. A ordenação da aba Rede e sua confirmação estão em **ATUALIZACAO-REDE-2026-11-28.md**. Atualização anterior: **ATUALIZACAO-PI-TELAS-2026-11-28.md**: botão Reiniciar Pi somente na Guition e sete combinações de monitores físicos, com confirmação e reversão automática. O dono confirmou que a troca pela Guition permanece após tocar em Manter. A economia de consultas continua documentada em **ATUALIZACAO-ECONOMIA-TUYA-2026-11-27.md**. A revisão anterior e a recuperação das fontes Windows estão em ATUALIZACAO-REVISAO-2026-11-27.md.

Repositório privado no GitHub: **https://github.com/gabrieltalamoni/GameHub**, remoto `origin`, branch `master`. O histórico local anterior foi preservado; a versão instalada e o guia foram registrados e enviados em 28/11/2026. `AGENTS.md` é o mapa curto para começar as próximas tarefas.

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
| Guition | ESP32-P4, arduino-esp32 3.3.12, LovyanGFX | compila em 85% da partição |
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
  tests/                173 testes (unittest)
firmware/Painel/        Guition ESP32-P4: Painel.ino, Model.h, board_hal, src/lcd, src/touch
windows/                app nativo recuperado, incluindo cenas, histórico e fontes do coletor
ref/mm/                 código de terceiros (MiSTer Monitor), não usado
```

**Rotas (porta 8080):** `/`, `/tv`, `/casa`, `/api/state`, `/api/panel`, `/api/energy`, `/api/temperatures`, `/api/display` (GET/POST), `/api/lights` (GET/POST), `/api/tv` (GET/POST), `/api/pc` (GET/POST), `/api/pc/hello`, `/api/consoles` (GET/POST), `/api/consoles/jobs`, `/api/shutdown` (GET), `/api/shutdown/jobs`, `/api/shutdown/cancel-pc`, `/api/stats`, `/api/refresh`, `/api/config` (GET/POST), `/img`, `/nintendo`.

**Dados no Pi (`$GAMEHUB_DATA`, padrão `/var/lib/gamehub`):** `config.json` (0600), `state.json`, `history.db`, `energy.json`, `psn_token.json`, `ps5_credentials.json`, `sw1_games.json`, `mister_games.json`, `img/`.

## 4. Situação das funcionalidades

### Concluídas e verificadas
- ✅ **Câmeras Intelbras:** quadro 2×2 dos canais 1, 5, 7 e 8 no site e na Guition; ciclo compartilhado de 30 segundos e manutenção da última imagem válida por canal. Canal 7 usa um quadro RTSP quando o snapshot HTTP expira. Credenciais cadastradas e imagens reais verificadas; ver ATUALIZACAO-CAMERAS-QUADRO-2026-11-29.md.
- ✅ **Guition 2.3:** instalada por USB em `app1`, com interface de cinco áreas e capturas reais conferidas. `app0` conserva `2026-11-29-cameras-quadro-30s`. A OTA continua presente; os envios de rede desta instalação não concluíram. Na versão anterior, a atualização por rede havia sido verificada. Envio sem código e arquivo de outro chip foram recusados. A janela de autorização abre pelo painel por cinco minutos; não há rota HTTP para abri-la.
- ✅ **Relógio com clima:** visual conferido por captura da tela física. Temporizador fixo de 15 minutos sem toque; primeiro toque retorna à aba anterior e é consumido. O decurso completo de 15 minutos e o toque físico ainda não foram confirmados pelo dono.
- ✅ **Rede AX53 + EX511:** o dono confirmou o funcionamento. Leitura de 31 aparelhos com download/upload e tráfego acumulado em 29/11/2026. Ordenação por maior uso atual ou maior tráfego, salva no navegador. Consultas locais a cada minuto; credenciais privadas no Pi. Ver ATUALIZACAO-REDE-2026-11-28.md.
- ✅ 6 plataformas buscando dados; MiSTer só com simulador.
- ✅ TV da sala: telas Casa, Painel, Foco, Conquistas, Galeria, Semana, Relógio; presets pelo celular.
- ✅ Luzes: 5 cenas nas duas fitas; aba Luzes no celular.
- ✅ Tuya: 37 dispositivos; luzes e tomadas com liga/desliga e brilho; sensores; energia.
- ✅ Previsão Open-Meteo (Tambaú, SP).
- ✅ PC: Wake-on-LAN confirmado pelo dono; comandos chegam ao app do Windows.
- ✅ LEDs do PC via OpenRGB.
- ✅ **PS5 e Xbox Series X:** pareados; ciclos de repouso/suspensão e acionamento de rede foram confirmados pelo dono nas sessões anteriores. PS5 precisa de repouso e rede habilitada para acordar; Xbox configurado em Suspensão e Sempre ativo. Os drivers e as credenciais existentes foram preservados.
- ✅ **Cenas:** Ligar à esquerda e Desligar à direita, dez grupos, seleção individual e Desligar tudo. LED TV e mesa por RF e Led total com Power alternante continuam fora das cenas seguras.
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

- **Guition 2.6 ("Sala de jogos"):** branch `guition-v2.6-8150b15`, juntado ao master em 03/12. Instalada em 02/12 com autorização; 2.6.4 trouxe luzes legíveis, Consoles branco quente e teto branco frio (render ~180 ms); a 2.6.5 (cartão do PartyLight) foi gravada por OTA em 02/12 e é a versão em uso (a 2.5 completa saiu do aparelho, com autorização; visual 2.5 segue disponível); arte em `gamehub/assets/2.6/` no microSD (6 arquivos, SHA-256 conferido), carregada no aparelho. Falta confirmação física do dono (toques, luzes compostas, páginas antigas). Ver `ATUALIZACAO-GUITION-2.6-2026-12-02.md`.
- **TV desligar (02/12):** a TCL ignorava SLEEP. Branch `tv-desligar-power`: SLEEP/WAKEUP primeiro e POWER só se a TV ainda informar o estado oposto após 6 s (nunca com estado desconhecido). `tv.py` instalado no Pi (cópia anterior em `/opt/gamehub/tv.py.bak-20261202`); dono confirmou em 02/12 que a TV desligou pelo painel.

- **Controle Universal IR:** Led total e Led hexagonal já foram cadastrados e responderam em sessões anteriores. A anotação antiga de serviço não autorizado não representa a implementação atual; disponibilidade física do hub deve ser conferida se houver falha.
- **LED TV e mesa por RF:** integração cancelada pelo dono devido a conflito com a controladora do PC. Não reativar nem enviar testes RF.
- Comando de **desligar a TV**: o Pi responde ok, a TV continua ligada.
- Teclas da TV: funcionaram em alguns momentos (Home) e não em outros.
- **JBL PartyLight Stick (Pi, 02/12):** BLE pelo dongle CSR8510 (hci1); o Realtek hci0 fica só com a fita WS2811 (uma conexão extra nele derrubou a rede do Pi). Segue as cenas e tem cartão próprio na aba Luzes (liga/desliga, brilho, cores, fixo/animado); Ligar/Apagar tudo inclui o Stick. Acender = enviar padrão e cor (o Stick recusa o comando 0x99). Dono confirmou apagar pela cena e acender pelo cartão. Instalado a partir do branch `partylight-pi` sobre o `app.py` do Pi, que tem também os `home_charts` da Guition 2.4 ausentes no master. Cópias em `/opt/gamehub-backup-20261202-partylight*`. Guition 2.6.5 (branch `guition-v2.6-8150b15`, OTA 02/12) tem o cartão do PartyLight na tela Iluminação; o Pi envia `lights.partylight` no `/api/panel`. A conexão BLE fica aberta 3 min após o último comando: o primeiro leva ~7 s, os seguintes ~0,5 s (medido em 02/12); depois o Stick volta a aceitar o app da JBL. **Energia (02/12):** com Realtek 8821CU + CSR juntos o Pi travou e não iniciou; o Pi acusa tensão baixa (`throttled=0x50005`) mesmo sem eles, alimentado por carregador GaN com cabo micro-USB. Teste em andamento: só o CSR (hci0) para fita SP110E e Stick — a fita conectou; o Stick ainda não foi testado nessa configuração. O Wi-Fi RTL8188 (0bda:0179, dentro da case Retroflag, sem uso) foi desativado por `/etc/udev/rules.d/90-gamehub-sem-wifi-rtl8188.rules` e `/etc/modprobe.d/gamehub-sem-wifi-rtl8188.conf`; apagar os dois para reverter. Recomendação pendente: fonte oficial 5,1 V/2,5 A.

### Não iniciadas
- Integração com Alexa ou Google Home.

## 5. Problemas conhecidos

**Em 27/11/2026:** a Tuya retornou IoT Core trial quota is exhausted. As leituras atuais estão indisponíveis até liberar a cota; os históricos locais continuam acessíveis. A primeira recuperação com a paginação corrigida depende dessa liberação.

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

- Economia Tuya: estados a cada cinco minutos; catálogo IR a cada seis horas; eventos em cache por uma hora ou 15 minutos após mudanças. Temperaturas da Casa usam o banco local.
- Cota esgotada: a camada de nuvem pausa por seis horas e salva a pausa em tuya_cloud_pause.json; reiniciar não recomeça as tentativas. Atualização manual permite testar após liberar a cota.
- Energia é estimada com amostras de cinco minutos; não somar períodos offline longos. Históricos continuam mostrando lacunas como sem registro.

- Pi é o **cérebro**; celular, TV, Guition e Windows só consomem a API. Sem Home Assistant.
- Sem build de frontend. **Nada de `filter: blur` CSS** na TV da sala (quebra no GPU do Pi).
- Imagens sempre pelo proxy `/img`; novos hosts entram em `IMG_HOSTS`.
- Segredos só no `config.json` do Pi; `/api/config` devolve segredos apenas como booleanos.
- Portões e fechaduras (`SECURITY_CATS`) nunca recebem comando.
- Dias e horários sempre em `America/Sao_Paulo` (`temperature_history.TZ`), nunca no fuso do sistema.
- Importação de temperaturas em thread própria, tentativas com intervalo mínimo de 24 horas e até três páginas por sensor por passagem. Cursor e limites do intervalo ficam no SQLite; last_end avança só ao concluir todo o intervalo. Uma primeira passagem refaz a janela disponível para reparar marcadores da versão anterior.
- Purge de temperaturas uma vez por dia, com índice por data; retenção de 30 dias.
- Consumo: has_data distingue registro de 0 kWh de ausência de linha diária. Site, /casa e Guition mostram sem registro nas lacunas. Totais somam somente registros disponíveis e são estimativas da integração de potência; não representam medição contínua durante períodos offline.
- Windows recuperado com o mesmo código da última versão instalada: monitoramento atual do PC, histórico de temperaturas e cenas. O histórico de consumo novo continua no site e na Guition; não foi adicionado à interface nativa nesta revisão.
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
**173 testes passaram** no ambiente do Pi, em cópia isolada com aparelhos simulados. No Windows sem as dependências dos consoles, a suíte completa pode falhar por falta de ps5_remoteplay; isso não substitui a validação feita no Pi. Os 9 testes de monitores Windows também passaram em 28/11/2026.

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

## 9. Organização e próxima tarefa

A pasta principal é este repositório. `AGENTS.md` fornece o mapa curto para as próximas alterações; `README.md` reúne os pontos de entrada. As mudanças instaladas até 28/11/2026 estão registradas no Git como versão estável. Para as próximas melhorias, usar commits por tarefa e atualizar este documento; evitar reconstruir o contexto pela conversa inteira.

O executável iniciado pelo Windows permanece na pasta antiga, conforme a nota ATUALIZACAO-PI-TELAS-2026-11-28.md. Essa exceção de instalação não muda a pasta principal das fontes.

As correções de paginação, distinção entre ausência/zero e recuperação das fontes Windows foram concluídas nesta revisão. Candidatas para a próxima melhoria:

1. **Câmeras no cartão da Casa**, caso solicitado: reutilizar o quadro/cache de 30 segundos já instalado. Não aumentar consultas individuais ao DVR.
2. **Filtro de picos** nas leituras de temperatura (uma leitura falsa dentro de −50…100 °C vira a máxima do dia).
3. **Fallback de fuso** quando a imagem do Pi não tiver `tzdata`.
4. **Investigar o comando de desligar a TV**, que responde ok sem efeito.
5. **Alexa por emulação de Hue** (`fauxmo`/`hue-mock`), sem Home Assistant e sem nuvem.
6. **Iluminação para 7 luzes (pedido do dono em 02/12; grade implementada em 12/12/2026, não instalada):** grade 4 × 2 orientada pela lista do Pi na Guition e no site, sem depender do modelo das três luzes novas — ver seção "Guition: grade de 7 luzes" no fim deste documento. Cadastro das luzes novas (ex.: MACs em `ws_devices`) continua sendo passo do dono/Pi.

**Concluída quando:** o recurso aparece na tela ou no endpoint correspondente e foi visto funcionando, não apenas compilando.

---

## 10. Cenas de exibição (2026-12-03)

Implementação da especificação de oito layouts, sobre o código real e sem trocar a base gráfica.

**O que existe agora**

- `pi/gamehub/display_scenes.py`: documento versionado (`display_scenes.json` em `/var/lib/gamehub`), validação com IDs únicos, layouts por alvo, grade 12×4 sem sobreposição, brilho 5–100, `idle_scene` existente, cena padrão existente. Regras determinísticas: manual com validade, gatilho por evento, janela de horário (inclusive atravessando meia-noite), inatividade, prioridade e desempate por id. `revision` só cresce.
- Rotas: `GET/POST /api/display/scenes`, `POST /api/display/select`, `POST /api/display/mode`. O `/api/display` existente (presets da TV) continua igual e agora também devolve `scenes_config`.
- `/api/panel` publica `display_scenes` compacto (revisão, cena atual, padrão, modo e lista de cenas) para a Guition reconciliar.
- HDMI aceita só as apresentações que o site já tem (`store.SCREENS`); as oito telas novas são da Guition.
- Firmware: `PanelScenes26.h` com seletor de cenas, Command Deck, Gaming, Cinema, Security, Energy e Personalizado. Spatial reutiliza a Home 2.5 e Ambient reutiliza o relógio de repouso. Botão de telas no cabeçalho (1128×9) e atalho "Telas" no dock.
- Escolher cena **não** aciona luz, TV, PC nem console: só apresentação.

**Verificação**

- ✅ `python -m unittest discover -s pi/tests`: 209 testes, 10 erros — todos em `test_consoles`, por falta do módulo `ps5_remoteplay` neste Windows (pré-existentes, não relacionados).
- ✅ `test_display_scenes`: 25 testes, todos passando.
- ✅ Rotas exercitadas com o cliente de teste do Flask: `GET /api/display/scenes` 200 com 8 cenas; `select` 200 revisão 2; cena inexistente 400; `mode` 200.
- ✅ `arduino-cli compile` com o FQBN de `CONTINUIDADE.md` §7: 2.893.742 bytes (91%) de flash e 51.472 bytes (15%) de RAM.
- ⚠️ Não gravado na placa e não visto na tela: falta autorização e conferência física.

**Pendências**

- Widgets do Personalizado editáveis na placa (item 4 das melhorias, branch
  `tonim/guition-redesenho-parcial`, sem OTA nem confirmação física): o Pi
  publica a composição no bloco `display_scenes` do `/api/panel` e a Guition
  desenha os widgets da grade 12×4 (sem widgets publicados vale a tela fixa
  anterior). Botão Editar abre cópia local (`PanelCustomEdit.h`): selecionar,
  mover, redimensionar, trocar o tipo, adicionar e remover, sempre sem
  sobreposição; Cancelar descarta e só Salvar envia
  `POST /api/display/scenes/widgets` com a revisão base. Se o Pi mudou desde
  a leitura, responde 409, nada é sobrescrito e a edição fecha para
  recarregar. Validado por testes de host, testes do Pi e simulador 2.6
  (cenários `personalizado` e `personalizado-editar`); arduino-cli
  indisponível no ambiente de desenvolvimento, compilação do firmware e
  toque físico pendentes.
- Brilho de cena é configurável no documento, mas o firmware ainda não aplica backlight por cena.
- Gatilhos de evento jogar/filme (item 5 das melhorias, branch
  `tonim/guition-redesenho-parcial`, sem OTA nem confirmação física):
  `pi/gamehub/scene_events.py` detecta o evento só com sinais já coletados
  para o `/api/panel` — "jogando agora" das plataformas ou console ligado
  vira `jogar`; TV ligada com app de vídeo em primeiro plano vira `filme`
  (a TV não informa reprodução, só o app aberto). Histerese de 20 s para
  entrar e 90 s de ausência para sair; jogar vence filme. O bloco
  `display_scenes` publica a cena efetiva resolvida, `event` e `source`
  (`manual`/`evento`/`auto`); seleção manual vigente continua vencendo e o
  botão do seletor virou "Voltar ao automático" para liberar os gatilhos.
  A placa mostra selo "Evento · Jogar/Filme" no cabeçalho. Trocar de cena
  continua só apresentação. Validado por testes do Pi (detecção, histerese,
  manual, retorno ao padrão), teste de host do selo e simulador 2.6 sem
  falhas; arduino-cli indisponível, compilação e confirmação física
  pendentes.

---

## 11. Rodada de 05/12/2026 — toque, servidor e PartyLight

Branch `codex/guition-v2.6-sala`, commit `9ade0da`, **unificada no `master`** pelo merge `f036410` e pela correção `cd0c855`. Árvore limpa, tudo enviado ao `origin`.

### 11.0 Merge no master (05/12/2026)

O `master` estava 51 commits à frente da branch, então o merge teve conflitos em três arquivos, resolvidos preservando os dois lados:

- `lights.py`: `BleakClient(dev["mac"], ...)` com o `adapter` do dongle Realtek. O `master` fixava o adaptador porque o dongle da PartyLight pode virar `hci0` após reiniciar; a branch trazia o MAC por dispositivo para as várias fitas. Ficaram os dois.
- `app.py` (`/api/lights`): a versão da branch é superset — trata `dev == "partylight"` por `lights.party()` e passa `ws_dev` e `party_set` para `apply()`.
- `app.py` (`/api/panel`): usa o estado atualizado por `party_refresh()`.
- `app.js`: guarda `if (!P || !P.configured) return "";` e uma linha em branco.

**Bug encontrado depois do merge:** `lights_out()` tinha `"partylight"` **duas vezes** no mesmo dicionário — a segunda (`partylight.status()`) sobrescrevia a primeira, e o topo do `/api/lights` vinha com `configured: false` mesmo com o Stick funcionando. Corrigido em `cd0c855`.

Verificado após publicar no Pi: `/api/lights` topo `configured: true, ok: true`; `POST {"dev":"ws","on":true,"bri":60,"color":[0,180,170]}` → `ok: true, rgb: [0,180,170]`; `POST {"dev":"partylight","on":true,"bri":70}` → `on: true, bri: 70` (levou ~84 s); `/api/panel` com `lights.partylight` e `lights.ws` corretos; captura da Guition com "Mesa PC 60%" e "PartyLight 70%" na mesma tela.

### 11.1 Servidor: Pi definitivo, mini PC abandonado

O dono decidiu abandonar o mini PC. O `192.168.3.210` ficou inalcançável por completo — sem ping, **sem entrada ARP**, sem SSH; só a 8080 aberta quando acordava. Sem ARP a máquina não responde nem na camada 2, então não era o Flask caindo: era o host suspenso ou desligado. Como o dono também não acessa a interface gráfica dele, não havia como desativar a suspensão remotamente.

- `/save` com `pi=192.168.3.107` e `pi2=` vazio. `/api/status` confirma `server: 192.168.3.107`, `server_backup: ""`.
- `systemctl enable gamehub` no Pi: symlink criado em `multi-user.target.wants`, agora `enabled` + `active`.
- O código do failover continua no firmware (`cfgS.pi` primário, `cfgS.pi2` reserva, `probeServer()` sondando `/api/panel`), apenas desativado por configuração. Para reativar, basta preencher o campo de reserva.

### 11.2 Toque: regressão minha, causa e correção

A 2.6.11 tirou a leitura do I2C do `loop()` e colocou numa task no core 0. Isso deixou o painel **sem toque nenhum no vidro**. Além disso, havia um bug de memória: `mapPoint(rx, ry, (int&)e.x, (int&)e.y)` com `e.x`/`e.y` declarados `uint16_t` escrevia 4 bytes em campos de 2 e sobrescrevia `e.at` (offset 4). Reproduzido com `ctypes` sobre o layout real do struct (`x=0, y=2, at=4, down=8`): `at` virava 65536, `held` virava 4294932832 e o filtro `held <= 4000` descartava todo toque.

- **2.6.12** (`27e488d`): temporários `int tx, ty` e cast para `uint16_t`.
- **2.6.13** (`985b292`): comando serial `toque <x> <y>` injeta um par down/up de 80 ms na mesma fila (`Board.pushTouch`). Verificado: `toque 37 531` → `TOQUE_INJETADO` e a tela mudou (192.139 pixels).
- **2.6.14** (`7fc3eea`): leitura de volta no `loop()`, como na 2.6.9, mais contadores `touch_ready`, `touch_polls`, `touch_raw`, `touch_edges` no `/api/status`.
- **2.6.15** (`b2d078e`): o ícone Home abria o seletor mas não mudava a aba para `T_HOME`, então o seletor nunca era desenhado fora da Home. Corrigido; os dois ramos (voltar para a Home e abrir o seletor com cena ativa) verificados por captura.
- **2.6.9** (`02cf6da`): ponto de rollback conhecido, com toque funcionando. Regravada a pedido do dono e depois substituída pela 2.6.16.

O dono confirmou que o toque voltou na 2.6.9 e que "a maioria funcionou" na 2.6.14. Também relatou lentidão, que melhorou ao inverter e trocar o cabo USB.

### 11.3 OTA sem servidor e sem serial

Na 2.6.8, quando `!D.ok`, `render26()` desenhava só a mensagem de erro e **não registrava botão nenhum** — o painel ficava sem saída. A 2.6.10 (`2b4ff85`) passou a desenhar "Ativar atualização OTA" (ou o código e o endereço `/ota`) nesse ramo.

Sobre o serial: o **COM9 (CH340) funciona a 115200** e o comando `ota` responde `OTA_CODE=<6 dígitos>`; é preciso limpar o buffer antes, senão vem o BMP anterior. O **COM8 (CH9102) nunca respondeu**, nem o log de boot. Com a troca de cabo o COM9 desapareceu e voltou depois; quando ele falta, a janela OTA só abre pelo toque no painel, porque o firmware bloqueia de propósito qualquer rota HTTP para isso.

### 11.4 PartyLight integrado

O `partylight.py` existia no Pi mas **ninguém importava** — `state.partylight` vinha `null` e o cartão nunca aparecia.

- `lights.py` importa o módulo, tem `state["partylight"]`, `party()` e `party_refresh()`; `app.py` publica `partylight` em `/api/lights` e `/api/panel` e roteia `dev: "partylight"`.
- Dois bugs corrigidos: `party()` chamava `control_look()` (só calcula, não envia) em vez de `control_async()`; e `party_refresh()` pulava quando `busy` era true, então o `busy` otimista nunca saía. Agora o `busy` vem sempre do módulo e o laço roda a cada 3 s.
- Verificado no Stick real: ligar 70% → `ok=true, on=true, bri=70, busy=false, scene="controle"`; cor teal → `rgb=[0,180,170]`; padrão club → `pattern="club"`.
- Site: cartão "JBL PartyLight" com switch, slider, 6 swatches e Fixo/Animado; o switch ligou o Stick.
- Guition 2.6.16: linha `g6LightRow(r4, ..., "partylight", ...)` em `PanelHome26.h`, mostrando "PartyLight 70%" com a barra preenchida. Layout das luzes comprimido para 4 linhas (124/166/208/250, h=42) e separador em 296.
- Cada comando leva de 5 a 10 s: o GameHub conecta, envia e solta o Stick para o app da JBL.

### 11.5 Fitas WS2811 múltiplas

`46e6941` transformou o `ws` fixo em lista por id (`ws_list`, `_ws_devices()`, `_ws_state(id)`), com `ws_dev` no `apply()`. A primeira fita continua usando `state["ws"]` para o painel não mudar. Verificado com a fita real: `ok=true, on=true, bri=60, rgb=[0,180,170]`.

Para as outras três fitas, basta preencher `ws_devices` com os MACs; nenhum código novo é necessário.

### 11.6 Verificação desta rodada

- ✅ `python -m unittest discover -s pi/tests`: 209 testes, **10 erros** — todos em `test_consoles`, por falta do módulo `ps5_remoteplay` neste Windows (pré-existentes).
- ✅ `arduino-cli compile` 2.6.16: 2.268.034 bytes (72%) de flash e 52.312 bytes (15%) de RAM.
- ✅ Capturas reais de 640×400 em todas as telas citadas, lidas após cada gravação.
- ✅ Pi `enabled` + `active`, `/api/panel` 200, `/api/lights` publicando `partylight`.
- ⚠️ O toque físico no vidro foi confirmado pelo dono na 2.6.9 e na 2.6.14, não por medição minha.

### 11.7 Próximos passos sugeridos

1. **PR já não é necessário**: a branch foi unificada no `master` em 05/12/2026 (`f036410` + `cd0c855`). A criação de PR pelo GitHub App continua retornando 403 (`Resource not accessible by integration`); para voltar a abrir PRs, conceder **Contents** e **Pull requests** com escrita em https://github.com/apps/abacusai/installations/select_target.
2. **Lentidão da interface**: `render_ms` medido em 182–213 ms por quadro. É o próximo alvo depois do toque; medir antes de mudar.
3. **Três fitas WS2811 restantes**: preencher `ws_devices` com os MACs.
4. **Teto** segue `ok=false` ("LED do teto não respondeu na rede"), sem relação com o Bluetooth.
5. **Widgets do Personalizado** e **brilho por cena** continuam pendentes (§10).
- Gatilhos de evento (jogar/filme) implementados no Pi e na placa (item 5, §10); falta OTA e confirmação física.

## 12. PartyLight: desligamento do grupo (06/12/2026)

O dono relatou que desligar a principal deixava outras barras acesas. Um teste no Pi confirmou operação parcial: só três das quatro barras conhecidas foram encontradas. O driver agora reúne anúncios de até três buscas e confirma a identidade pelo serial GATT antes de escrever; MACs rotativos do mesmo serial não são contados duas vezes. A configuração privada do Pi passou a exigir `partylight_expected_count=4`, impedindo falso sucesso com menos barras.

A revisão passou em 28 testes simulados no Pi e foi instalada com backup em `/opt/gamehub-backup-partylight-group-20261206T152544Z`; serviço e API responderam. O dono confirmou que **TV direita e sofá esquerdo apagaram, enquanto TV esquerda e sofá direito continuaram acesas**, apesar de três respostas GATT `RGB 0,0,0`. Isso demonstrou que o estado GATT é compartilhado e não confirma iluminação física de cada barra.

Uma segunda revisão, instalada com backup em `/opt/gamehub-backup-partylight-group-20261206T181052Z`, exige a leitura do serial antes de enviar comandos e publica `reported` para a leitura GATT, mantendo `verified=null` até confirmação visual. Os 28 testes passaram novamente. Após religar as duas barras acesas, a tentativa intermediária ainda recebeu ACK de só três seriais e não encontrou o quarto.

**Correção final do apagamento:** com a TV esquerda isolada, o comando preto apagou seu serial `RT0065-KO0073960`. A barra do sofá direito, serial `RT0065-KO0064242`, continuou acesa mesmo reportando `RGB 0,0,0` e traseira desligada; o comando de brilho nativo `0` a apagou fisicamente. `look_frames()` passou a enviar modo fixo + preto + brilho zero + traseira desligada para cada barra. Após religar as quatro, um único comando pelo GameHub recebeu ACK dos **quatro seriais distintos**, sem faltantes; o dono confirmou visualmente que **as quatro apagaram**. A leitura GATT continua em `reported`; `verified` permanece nulo até a confirmação física. Os 28 testes passaram no Pi. Versão instalada com backup em `/opt/gamehub-backup-partylight-group-20261206T182223Z`.

## Estabilidade e próximos passos — 06/12/2026

O site publicado no Pi preserva os controles da TV durante a sincronização dos perfis e limita a uma consulta de estado por vez. No Edge, o mesmo botão permaneceu no DOM após uma atualização e as abas TV, Luzes, Consoles e Cenas aceitaram navegação. Backup do JavaScript no Pi em /opt/gamehub-app-pre-stability-20261206.js.

A Guition 2.6.18 tem a paleta de cores das PartyLight. O firmware 2.6.19 compilado separa a fila de comandos das consultas de estado e tolera uma consulta perdida. Falta instalar via OTA e verificar durante um comando lento. O Pi registrou 0x50005, com subtensão e limitação de desempenho ativas no momento da leitura.

Ordem sugerida: validar a alimentação do Pi e a Guition sob carga; verificar retenção e restauração dos backups; registrar falhas e alertar sobre indisponibilidade; cadastrar as luzes restantes e personalizar cenas e widgets; depois avaliar Plex, Alexa e perfis por ambiente.
Guition 2.6.20 instalada via OTA em app1, com a 2.6.18 em app0. Toque, recursos gráficos e dados do Pi responderam após o boot. Na TCL, HDMI 2 direto foi aceito pelo serviço e ignorado pela TV. O usuário confirmou que a tecla Fonte abriu o seletor nativo. Equipamentos > TV do quarto agora oferece Escolher entrada na TCL, setas e OK. Seleção física final pela Guition e estabilidade sob comando lento aguardam confirmação.

## 07/12/2026 — cenas por console e retorno dos comandos

O dono confirmou a troca de entrada da TCL usando setas e OK e que a Guition 2.6.20 continuou online durante um comando demorado. O Pi publica Jogar PS5 e Jogar Xbox para o site e a Guition. Ligar solicita TV, console escolhido e mesa dos consoles a 40%. Desligar atua nos mesmos três aparelhos. Os grupos anteriores continuam disponíveis. O controlador da mesa informa o brilho lido; uma divergência gera uma pendência.

Teclas da TCL informam envio. Comandos diretos da mesa e do teto comparam o pedido ao estado lido. As PartyLight encaminham ao resultado do grupo. Os 241 testes do servidor passaram. A API do painel publicou as duas cenas e a Guition voltou a informar suporte às cenas. Teste físico das novas cenas pendente. Backup dos módulos anteriores no Pi em /opt/gamehub-backup-cenas-t1vJcdju.

## 07/12/2026 — administração do Pi e aplicativo Windows

Site em /#servidor com diagnóstico local, sincronização de perfis de jogos e reinício do Pi mediante confirmação. Diagnóstico usa recursos locais e atualiza a cada 30 segundos enquanto a aba está visível. No Edge, foram verificados a navegação, a leitura dos dados e o cancelamento da confirmação sem enviar reinício. O Pi registrou subtensão atual. Backup anterior em /opt/gamehub-backup-servidor-gP9LglZC.

Cliente Windows compilado a partir de Desktop/novo gamehub/windows, com a integração Bluetooth existente e o atalho Ajustes > Raspberry Pi > Abrir painel do servidor. Os 28 testes do Windows passaram. Executável instalado no destino de inicialização Desktop/Gamehub/windows/dist/GameHub.exe. O cliente foi reaberto na bandeja e o Pi informou o PC online.
Prévia web para a TCL disponível em /tv-preview. Contém destaque de jogo, hora, clima, sala, cenas PS5/Xbox com confirmação, luzes da mesa dos consoles e teto e mosaico do DVR. Validada no Edge a 1280×720 com navegação por teclado, retorno ao atalho e foco mantido após atualização. Cena testada com resposta simulada e quadro real do DVR. Pendente verificação do controle físico da TCL. Backup do app.py anterior em /opt/gamehub-backup-tv-fGSPVA.
07/12/2026: /tv-preview permite escolher um canal e assistir ao vivo. RTSP H.264 para MP4 fragmentado sem recodificação, prioriza fluxo secundário e tenta principal quando necessário. Edge reproduziu canais 1, 5, 7 e 8 com avanço real; Voltar liberou o player. Botão Abrir GameHub na TCL na aba TV do site, em Cinema e em Equipamentos > TV do quarto da Guition. Build 2.6.21 instalado via OTA e confirmado em app0 com toque e recursos gráficos prontos. Abertura física na TCL pendente: a TV informava desligada no teste. Backup do Pi em /opt/gamehub-backup-live-lSEfyj.
08/12/2026: TCL ligada pelo GameHub; o Pi registrou a abertura de /tv-preview pelo navegador da própria TV e a requisição do canal 1 com HTTP 200. O dono confirmou imagem em movimento na tela física. Canais 5, 7 e 8 já validados no Edge. Durante a partida da TV também houve uma consulta a /casa logo após /tv-preview. O teste físico usou o comando do servidor; o toque no botão da Guition não foi observado.

## GameHub Pixel Display — 08/12/2026

Central em /pixel-display, cartão no Windows e disparo pelos eventos existentes. A saída inicia desativada. Procedimentos de configuração, operação BLE e retorno em [PIXEL-DISPLAY.md](PIXEL-DISPLAY.md).

A biblioteca iPixel 0.5.0 fornece as dimensões por get_device_info() após connect(). O adaptador pode sinalizar EOF ao encerrar uma sessão; preservar o resultado do envio.

Pixel Display passou a usar apagamento por quadro preto, mensagens paginadas, três panoramas animados e relógio nativo.

GIFs nativos seguem sem recodificação, com escritas BLE de 20 bytes. Ao selecionar um panorama ou relógio, avisos aguardam 30 segundos após o envio. O dongle registrou desconexões USB e o Pi mantém histórico de subtensão.

Bluetooth e site: Pixel, SP110E e JBL usam fila FIFO por adaptador. Com um rádio, os clientes liberam a conexão após o comando. A aba Luzes atualiza o status JBL sem recriar os controles; Consoles e Telas preservam botões durante consultas. A central Pixel recupera a conexão automaticamente. Testes: 250 no Pi e verificação no navegador. O kernel registrou desconexões USB e o Pi indicou subtensão 0x50005. Backup do serviço em /opt/gamehub-backup-pixel-w9tlga5f/before-shared-radio.tgz.

Modo Ambiente do Pixel Display: sete panoramas de 64 × 16. Intervalo de 1 a 60 minutos contado após o envio; padrão de 5 minutos e brilho de 20%. Desligar suspende a rotação. A fila BLE e as notificações existentes também atendem esse modo.

Pixel Display aceita GIFs do usuário em Meus GIFs, com prévia, ajuste proporcional para 64 × 16, reprodução fixa e inclusão opcional no Ambiente. Upload e seleção preservam o estado desligado.

## Guition: redesenho parcial — 12/12/2026 (não instalado)

Branch local `tonim/guition-redesenho-parcial`, sem OTA e sem confirmação física. Novo `firmware/Painel/PanelDirty.h`: assinatura FNV-1a do corpo de `/api/panel` ignorando campos voláteis (`t` da raiz, `at`, `sampled_at`, `token`). Resposta do Pi com a mesma assinatura não pede quadro novo (contador `skipped_renders` em `/api/status`); os dados e o frescor continuam atualizando. O relógio passou a pedir um quadro por minuto (antes o descanso redesenhava a tela inteira a cada segundo, mostrando só HH:MM); a contagem regressiva do OTA sem servidor continua a cada segundo. Comportamento visual e áreas de toque inalterados.

Validação automática no host: 15 testes novos em `firmware/tests/test_panel_dirty.cpp` passaram; simulador 2.6 compilado com stub local de ArduinoJson (biblioteca ausente no ambiente) gerou as 11 cenas com BMPs idênticos aos de antes da mudança e o carregador do cartão válido passou. `arduino-cli` não está disponível neste ambiente: o firmware não foi compilado para a placa nem gravado. Pendente do dono: autorizar compilação/OTA e confirmar na placa toque, relógio do descanso e `skipped_renders` crescendo com a casa parada.

## Guition: confirmação de toque e comando pendente — 12/12/2026 (não instalado)

Mesma branch local `tonim/guition-redesenho-parcial`, sem OTA e sem confirmação física. Novos `firmware/Painel/PanelFeedback.h` (estado puro) e `PanelFeedbackDraw.h` (desenho sobre o quadro atual, sem redesenhar a página). Ao tocar, borda verde-limão no botão já no "down"; some no próximo quadro completo ou 600 ms após soltar. Comando aceito ganha borda ciano e selo "enviando…" no botão tocado, com pontinhos a cada 500 ms redesenhando só o selo; encerra no retorno final do comando ou quando o estado seguinte do Pi chega após o fim dele. Timeout de 20 s (jobs de console 100 s, desligamento 185 s) com aviso para conferir o aparelho antes de repetir. Navegação continua livre, repetir comando segue barrado por `commandBusy`, confirmações de dois toques e interface 2.5 inalteradas.

Validação automática no host: 25 testes novos em `firmware/tests/test_panel_feedback.cpp` e os 15 de `test_panel_dirty.cpp` passaram; simulador 2.6 (compilado com `-fpermissive` e stub local de ArduinoJson) gerou as 11 cenas sem toque/pendência idênticas às de antes e a cena nova `home-pendente` mostrando destaque e selo. `arduino-cli` continua indisponível neste ambiente: firmware não compilado para a placa nem gravado. Pendente do dono: autorizar compilação/OTA e confirmar na placa o destaque ao tocar, o selo durante um comando BLE lento e o sumiço dele na confirmação.

## Guition: brilho por cena e no descanso — 12/12/2026 (não instalado)

Mesma branch local `tonim/guition-redesenho-parcial`, sem OTA e sem confirmação física. Novo `firmware/Painel/PanelBrightness.h` (lógica pura): o backlight segue o brilho da cena atual (piso automático de 10%; sem brilho publicado, vale o configurado), o ajuste manual das Configurações vence até a próxima troca de cena (guardado na NVS por cena, pois salvar reinicia a placa) e o descanso reduz para no máximo 20% (12% de madrugada, 0h–5h), sem clarear brilho já menor e restaurando ao sair. Transição em rampa de 50 pontos/s no laço, sem bloquear toque/render; Pi fora do ar mantém o último brilho conhecido. O Pi passou a publicar `brightness` por cena no bloco compacto de `/api/panel` (`display_scenes.panel_block`); `/api/status` da Guition ganhou `bright_current`, `bright_target` e `bright_manual`. Escolher cena continua só apresentação; interface 2.5 de retorno inalterada.

Validação automática no host: 27 testes novos em `firmware/tests/test_panel_brightness.cpp`, os 15 de `test_panel_dirty.cpp`, os 25 de `test_panel_feedback.cpp` e os 25 de `pi/tests/test_display_scenes.py` passaram; simulador 2.6 (stub local de ArduinoJson e `-fpermissive`) renderizou as 11 cenas e o carregador do cartão, sem mudança visual além de relógio/rótulo da simulação. `arduino-cli` continua indisponível neste ambiente: firmware não compilado para a placa nem gravado. Pendente do dono: autorizar compilação/OTA, publicar o Pi com o `brightness` no `/api/panel` e confirmar na placa a rampa ao trocar de cena (ex.: Ambient 35%), a redução no descanso e o manual vencendo até trocar de cena.

## Guition: grade de 7 luzes — 12/12/2026 (não instalado)

Mesma branch local `tonim/guition-redesenho-parcial`, sem OTA, sem acesso ao Pi/placa e sem confirmação física. O Pi publica a lista unificada das luzes do setup (`lights.panel_list()`, em `/api/lights` como `lights_list` e em `/api/panel` como `lights.list`), com nome, estado e capacidades por tipo, sem MAC nem endereço; luz nova cadastrada (ex.: fita em `ws_devices`) entra sozinha. Guition: tela Iluminação vira grade 4 × 2 de blocos compactos (`PanelLightGrid.h` lógica pura, `PanelLights26.h` desenho) — interruptor liga/desliga em um toque, tocar no restante abre o detalhe daquela luz (brilho sempre; cores só onde há cor; efeitos só no PartyLight, que abre a página completa existente). Estado desconhecido mostra "?" e não comanda nada. Com menos de 8 luzes os espaços livres ficam como "Nova luz · aguardando cadastro"; com mais de 8, a grade pagina (Anterior/Próxima). Site: aba Luzes com a mesma grade lógica responsiva e detalhe recolhível por cartão, mesmos comandos de `/api/lights` (fita WS por `dev=ws` + `ws_id`). Luzes Tuya continuam na seção própria, fora da grade; cenas, Ligar/Apagar tudo, rodapé PC/Tuya e interface 2.5 preservados. Os modelos das três luzes novas ainda são desconhecidos: o cadastro delas no Pi (ex.: MACs em `ws_devices`) é passo do dono, não desta mudança.

Validação automática no host, só com mocks: 21 testes novos em `firmware/tests/test_panel_light_grid.cpp`, 4 em `pi/tests/test_lights_list.py` e os de `test_panel_api.py`/`test_ceiling.py` passaram; simulador 2.6 renderizou os cenários existentes e o novo `iluminacao-7` (7 luzes simuladas, interruptor, detalhe e luz desconhecida sem comando) sem falhas de geometria. `arduino-cli` continua indisponível neste ambiente: firmware não compilado para a placa nem gravado. Pendente do dono: cadastrar as luzes novas no Pi, autorizar compilação/OTA e confirmar na placa e no site a grade com as luzes reais.

## Guition: modo offline gracioso — 12/12/2026 (não instalado)

Mesma branch local `tonim/guition-redesenho-parcial`, sem OTA, sem acesso ao Pi/placa e sem confirmação física. Novos `firmware/Painel/PanelOffline.h` (lógica pura) e `PanelOfflineDraw.h` (selo). Sem Pi, o painel mantém a última tela válida em cache (o `PanelData` nunca era limpo) com pílula discreta no rodapé — "Sem conexão com o Pi há X min · dados em cache" ou "Sem Wi-Fi há X min · dados em cache" — contando desde a última resposta válida e atualizando só quando o minuto vira, junto do quadro do relógio. Limiar anti-piscada: offline só após 2 falhas seguidas de `/api/panel` ou 10 s seguidos sem Wi-Fi; falha isolada não declara nada. Relógio local continua (hora do Pi + relógio da placa, ou NTP) e o clima em cache vale por 1 h do carimbo, indicado como cache na Home e pelo "Atualizado há X" no descanso. Comandos de dispositivo ficam indisponíveis e visivelmente desconhecidos (interruptores "?", grade de luzes sem leitura fresca) e não são guardados para depois; navegação, Configurações, brilho e ativação de OTA pela tela continuam acessíveis — inclusive se o painel nunca conectou desde o boot, quando Configurações agora abre mesmo sem dados (antes só a tela de erro com o botão de OTA). Ao reconectar, o selo some na primeira resposta válida e os dados frescos assumem. Portões/fechaduras seguem somente leitura, janela OTA continua só pelo painel e a interface 2.5 de retorno ganhou o mesmo selo. A recuperação existente de reiniciar a placa após 5 min sem Wi-Fi foi preservada.

Validação automática no host, só com mocks: 29 testes novos em `firmware/tests/test_panel_offline.cpp` (limiar, causa Wi-Fi/Pi, formatação do tempo, reconexão, nunca-conectou, overflow de `millis()`) e os de dirty/feedback/brightness/custom_edit/scene_event/light_grid passaram; simulador 2.6 renderizou os cenários existentes e o novo `home-offline-selo` (Pi fora há 7 min: selo, clima em cache, interruptores desconhecidos, navegação presente, comando barrado) sem falhas de geometria. As PNGs existentes foram restauradas para não gerar churn de fonte do rótulo/arte regenerada neste ambiente. `arduino-cli` continua indisponível neste ambiente: firmware não compilado para a placa nem gravado. Pendente do dono: autorizar compilação/OTA e confirmar na placa desligando o Pi (selo após ~10–20 s, tempo subindo de minuto em minuto, comandos barrados, Configurações/OTA acessíveis) e religando (selo some sem salto), e o mesmo tirando o Wi-Fi.

## Guition: telemetria de saúde do painel — 12/12/2026 (não instalado)

Mesma branch local `tonim/guition-redesenho-parcial`, sem OTA, sem acesso ao Pi/placa e sem confirmação física. Novo `firmware/Painel/PanelHealth.h` (lógica pura): contadores e agregados em RAM desde o boot — quadros desenhados/pulados, render médio e máximo em janela móvel de 32 quadros (e máximo desde o boot), envio à tela médio/máximo, toques recebidos/com botão/sem botão/ignorados, quedas e reconexões de Wi-Fi com tempo offline acumulado e atual, mínimos observados de heap/PSRAM (livre e maior bloco, amostrados a cada 5 s) e anel de 60 amostras recentes (uma a cada 30 s, ~30 min: uptime, render médio, heap/PSRAM livres, Wi-Fi, falhas seguidas ao Pi). Uptime acumulado por deltas, sem virada de `millis()`. Nada grava em flash a cada evento; a única escrita nova é o contador de boots na NVS, uma vez por inicialização, acompanhado do motivo do último boot (`esp_reset_reason`). Buscas ao Pi são contadas na tarefa de rede em variáveis voláteis (sucessos, falhas, idade da última resposta válida). Sem SSID, senha, token ou MAC na telemetria.

O `/api/status` da placa ganhou o objeto `health` com esses campos (`uptime_s`, `boot_count`, `reset_reason`, `frames_drawn/skipped`, `render_ms_avg/max_window/max`, `present_ms_avg/max`, `touches*`, `wifi_drops/reconnects/offline_ms/offline_now_ms`, `panel_fetch_ok/fail/consecutive_fails`, `panel_last_ok_age_ms`, `heap_free/min`, `heap_block_min`, `psram_free_min`, `psram_block_min`, `samples` como lista de `[uptime_s, render_medio_ms, heap_livre, psram_livre, wifi, falhas_pi]`); os campos antigos (`render_ms`, `skipped_renders`, `psram_free`, `touch_*`, `bright_*`) continuam iguais. As Configurações ganharam um resumo de diagnóstico em pt-BR no cartão do Pi (ligado há, boots, render médio/máx., quadros/pulados, toques sem botão, quedas de Wi-Fi, falhas ao Pi), sem botão novo e sem mudar áreas de toque; interface 2.5 de retorno mostra o mesmo resumo. Custo no laço: observação de Wi-Fi por volta (subtração/soma), memória a cada 5 s e amostra a cada 30 s — sem redesenho extra.

Validação automática no host, só com mocks: 39 testes novos em `firmware/tests/test_panel_health.cpp` (janela móvel, contadores, anel de amostras, quedas/reconexões, mínimos de memória, uptime e overflow de `millis()`) e os de dirty/feedback/brightness/custom_edit/scene_event/light_grid/offline passaram; simulador 2.6 renderizou os cenários existentes e o novo `configuracoes-diagnostico` sem falhas de geometria, com os PNGs existentes restaurados. `arduino-cli` continua indisponível neste ambiente: firmware não compilado para a placa nem gravado. Pendente do dono: autorizar compilação/OTA e confirmar na placa o resumo nas Configurações e o objeto `health` no `/api/status` após algumas horas de uso (render médio, quedas de Wi-Fi e mínimos de memória plausíveis).

## Guition: arte do microSD pela rede em duas fases — 12/12/2026 (não instalado)

Mesma branch local `tonim/guition-redesenho-parcial`, sem OTA, sem acesso ao Pi/placa/cartão e sem confirmação física. O cartão continua sendo montado só no início, antes do Wi-Fi (o rádio ESP-Hosted usa o mesmo controlador SDMMC); nada escreve nele com o Wi-Fi ativo. Fase rede: em Configurações, com dois toques, a placa baixa o pacote do Pi (`GET /api/panel-assets/2.6/manifest.json` e `.../files/<índice>`, somente leitura, lista fechada de 6 arquivos, sem caminho do cliente; pacote em `$GAMEHUB_DATA/panel-assets/2.6`, conferido no Pi contra manifesto/tamanhos/SHA-256 antes de servir), valida manifesto/caminhos seguros/duplicatas/formato/dimensões/tamanhos/SHA-256 (`PanelAssetUpdate.h`, lógica pura) e guarda os 2.458.428 bytes validados na área de espera — partição `ffat` do esquema `app3M_fat9M_16MB` (9,88 MiB, sem uso pelo firmware; container de ~2,52 MB com manifesto e alinhamento), escrita crua com o cabeçalho (magic+CRC) gravado por último e conferido de volta da flash. Fase boot: antes de `g26LoadAssets()` e do Wi-Fi, o pacote pendente é aplicado em `2.6.nova`, cada arquivo é conferido de volta do cartão e só então as pastas trocam, com a arte anterior preservada em `2.6.anterior`; a área de espera é limpa. Falha em qualquer fase mantém a arte atual e registra o motivo na tela, no objeto `assets_update` do `/api/status` e na NVS; sem cartão ou falha de gravação mantém o pendente para o próximo boot, pacote guardado incoerente é descartado. Disparo somente pelo painel, sem rota HTTP nova na placa; OTA e comandos ficam barrados durante o download e vice-versa. Interface 2.5 de retorno mostra a mesma seção nas Configurações.

Validação automática no host, só com mocks/temporários: 46 testes novos em `firmware/tests/test_panel_asset_update.cpp` (lista fechada, caminhos, manifesto completo/exato, máquina de estados, container/cabeçalho) e 10 em `pi/tests/test_panel_assets.py` (pacote válido, índice fechado, sem caminho arbitrário, byte trocado/truncado recusando o pacote inteiro, somente leitura), além dos testes de host anteriores e `test_panel_api`/`test_display_scenes`; simulador 2.6 renderizou os cenários existentes e o novo `configuracoes-arte` (arte pronta aguardando reinício) sem falhas de geometria. `arduino-cli` continua indisponível: firmware não compilado para a placa nem gravado, e a escrita crua na `ffat`/troca de pastas no cartão não foram exercitadas em hardware. Pendente do dono: colocar o pacote em `$GAMEHUB_DATA/panel-assets/2.6` no Pi, autorizar compilação/OTA e confirmar na placa o download com progresso, o reinício aplicando a arte, o retorno em `2.6.anterior` e uma falha simulada (ex.: pacote ausente no Pi) mantendo a arte atual.

## Guition: atalhos do descanso e indicador de portão/janela — 12/12/2026 (não instalado)

Mesma branch local `tonim/guition-redesenho-parcial`, sem OTA, sem acesso ao Pi/placa e sem confirmação física. Novo `firmware/Painel/PanelIdleAlert.h` (lógica pura). Descanso: o toque simples continua só acordando para o painel e é consumido (agora ao soltar); toque longo de 900 ms sobre um dos dois cartões discretos desenhados no descanso ("Segure: Iluminação" / "Segure: Câmeras", interfaces 2.6 e 2.5) abre direto a tela, só navegando, sem comandar dispositivo; arrastar mais de 60 px cancela e volta a ser toque simples, e a soltura após o atalho não toca na tela de destino. Indicador no cabeçalho, somente leitura a partir de `D.doors` já publicado pelo Pi (nenhuma mudança no Pi): pílula âmbar na 2.6 ("Portão aberto", "2 janelas abertas", "Portão + 1 janela abertos") e ponto âmbar com contagem na 2.5, tocável para Casa · sensores com os nomes; sem nada aberto, não desenha. Anti-oscilação somada ao debounce de 30 s do Pi: abrir aparece na hora, fechar/trocar contagem só após 15 s estável. Sem dado fresco (offline ou `home_status` velho), congela o último estado em cinza com sufixo "· cache", junto do selo offline; sem leitura prévia, não inventa estado. Portões/fechaduras seguem somente leitura e a interface 2.5 de retorno ganhou os dois recursos sem redesenhar o layout.

Validação automática no host, só com mocks: 33 testes novos em `firmware/tests/test_panel_idle_alert.cpp` (gesto, zonas, cancelamento por arrasto, virada do `millis()`, contagem, abrir/fechar com estabilidade, oscilação, cache offline e reconexão) e os demais testes de host do firmware passaram; simulador 2.6 renderizou os cenários existentes e os novos `cabecalho-aberto` (pílula abre Casa sem gerar comando) e `cabecalho-cache` (indicador cinza "· cache" com o selo offline), com o descanso mostrando os cartões de atalho e sem registrar botões. O teste antigo `test_panel_home_v2.cpp` continua não compilando neste ambiente por incompatibilidades pré-existentes do mock, sem relação com esta mudança. `arduino-cli` continua indisponível: firmware não compilado para a placa nem gravado. Pendente do dono: autorizar compilação/OTA e confirmar na placa o toque longo nos dois cartões, o toque simples acordando, a pílula com portão/janela abertos de verdade e o comportamento em cache desligando o Pi.

## Guition: modularização do Painel.ino e regressão visual — 12/12/2026 (não instalado)

Mesma branch local `tonim/guition-redesenho-parcial`, sem OTA, sem acesso ao Pi/placa e sem confirmação física. Refatoração sem mudança de comportamento: cinco blocos do `Painel.ino` (2839 → 1161 linhas) viraram headers incluídos no mesmo ponto em que o código vivia, padrão que o projeto já usava (`PanelHome26.h`, `PanelAssetUpdateIo.h`): `PanelSettings.h` (configuração/NVS e importação do microSD), `PanelParse.h` (leitura do `/api/panel`), `PanelNet.h` (fila de comandos, HTTP e tarefas de rede), `PanelPages.h` (páginas internas Casa/Luzes/PC/Consoles/Desligamento/LEDs/TV/Jogos) e `PanelWeb.h` (Wi-Fi e servidor HTTP da placa). No `Painel.ino` ficam aparência/helpers, globais de dados, quadro/toque, capas, peças de desenho, montagem do quadro (render 2.5/2.6, histórico, monitores) e `setup()`/`loop()`, com o mapa de módulos comentado no topo. Reinserindo os headers nos pontos de include, o resultado é idêntico ao arquivo anterior (salvo linhas em branco nas fronteiras e o comentário de mapa); nenhuma função ou global extraído era usado antes do seu bloco. Próximo passo possível, com o mesmo método: extrair a montagem do quadro e as peças de desenho quando houver compilação para a placa para conferir.

Regressão visual automática: `python firmware/tests/regressao_visual.py` renderiza os 19 cenários do simulador 2.6 numa pasta temporária e compara com as prévias versionadas em `firmware/tests/preview-2.6/`, falhando com cena, pixels diferentes e caixa da diferença (a faixa da etiqueta "SIMULAÇÃO" fica fora, porque a fonte varia por sistema). `--atualizar` regrava as referências, só para mudança visual intencional revisada. As referências estavam defasadas (home desde a 2.6.4, antes dos itens 1–10) e foram regravadas uma vez como base; depois disso as 22 imagens conferem idênticas, inclusive após a modularização. Testes de host dos headers puros passando (10 de 11; `test_panel_home_v2.cpp` segue sem compilar neste Linux por incompatibilidade pré-existente do mock). `arduino-cli` continua indisponível: firmware não compilado para a placa nem gravado. Pendente do dono: autorizar compilação/OTA e a confirmação física acumulada dos itens 1–11.

## Guition: compilação validada no Linux — 12/12/2026 (não instalado)

A branch `tonim/guition-redesenho-parcial` compilou para a placa em ambiente Linux com arduino-cli 1.6.0, core esp32:esp32 3.3.12, ArduinoJson 7.4.3 e M5GFX 0.3.1, usando o FQBN da seção 7. Resultado: 2.356.782 bytes (74%) da partição de 3 MB e 80.560 bytes (24%) de RAM global; só avisos de `volatile` depreciado e um do próprio core. O binário ficou fora do Git, sem OTA e sem confirmação física. Pendente do dono: publicar as partes do Pi/site, autorizar a OTA com código preservando o slot de retorno e confirmar os itens 1–11 na placa.

## Guition: telas de descanso Grade, Noite e Fusão — 12/12/2026 (não instalado)

Mesma branch local `tonim/guition-redesenho-parcial`, sem push, sem OTA e sem confirmação física. Reescrita do descanso 2.6 a partir dos protótipos aprovados pelo dono, que pediu as duas telas para escolher qual fica ativa: entraram as três — Grade modular assimétrica, Noite em gradiente (céu azul-tinta/violeta, estrelas determinísticas, lua crescente e horizonte) e Fusão (grade translúcida sobre o céu, sem lua atrás dos módulos). Lógica pura em `PanelIdleStyle.h`, desenho em `PanelIdle26.h`. A escolha é do dono nas Configurações, em blocos grandes touch-first ("Descanso: Grade/Noite/Fusão" + "Ver descanso"), persistida na NVS (`idleStyle`, padrão Grade) e aplicada na próxima entrada em descanso. Sem logo, cartão de clima antigo, faixa de blocos antiga nem atalhos de "segure" na 2.6: a tela inteira acorda com um toque consumido, por causa do toque impreciso da placa. A interface 2.5 de retorno continua intacta, inclusive o descanso antigo com atalhos.

Informação completa só com campos já publicados pelo Pi em `/api/panel`: relógio/data/saudação, sala com umidade, clima da cidade com mín./máx. e idade da atualização, sensor exterior, luzes acesas de `lights.list` (com retorno às três clássicas em Pi antigo), consumo agora e kWh/custo do dia, janelas/portão e equipamentos (PC/TV/consoles). Portão/janela aberto é o único alerta, em âmbar contido e somente leitura; desconhecido e cache nunca viram afirmação ("Sem leitura", "Dados em cache", selo offline existente). O descanso segue redesenhando no máximo 1 quadro por minuto; o céu é gradiente em faixas de 2 px, ~110 estrelas fixas e dois círculos de lua, custo desprezível por quadro.

Validação automática no host: 21 testes novos em `firmware/tests/test_panel_idle_style.cpp` e os demais testes de host do firmware passaram (`test_panel_home_v2.cpp` segue sem compilar neste Linux por incompatibilidade pré-existente do mock). Simulador 2.6 com cenários novos `descanso` (Grade), `descanso-noite`, `descanso-fusao`, `descanso-aberto` (alerta âmbar) e `descanso-offline` (cache/selo), seletor das Configurações exercitado (troca para Noite e "Ver descanso" entra no descanso), sem botões nem comandos no descanso; referências de regressão visual atualizadas só nas cenas afetadas e conferência com 26 imagens idênticas. Compilação real com arduino-cli/core esp32:esp32 3.3.12 e o FQBN da seção 7: 2.365.934 bytes (75%) da partição de 3 MB e 80.560 bytes (24%) de RAM global, sem avisos novos; binário fora do Git. Pendente do dono: autorizar a OTA com código da tela preservando o slot de retorno e confirmar fisicamente as três telas, o seletor, o toque que acorda e a legibilidade do sofá à noite.

## Servidor: rodada de melhorias do Pi — 12/12/2026

Aprovada pelo dono ("siga"; fonte nova já comprada, a caminho). Lotes: (1) saúde do Pi em `/api/system/health` com tensão/subtensão decodificada, temperatura, carga, memória, disco, integrações com erro, estado do backup e alertas contidos, visíveis na aba Servidor do site; (2) backup automático diário (`backup.py` + timer systemd 03:30) em `/var/backups/gamehub`, fora do diretório de dados, retenção de 14, SHA-256, permissões restritas e restauração testada em diretório temporário — destino externo fica para o dono apontar via `GAMEHUB_BACKUP_DIR` ou sincronização da pasta, sem serviço novo; (3) desgaste do cartão: retenções já existentes confirmadas (energia 90 dias/intradiário 7, temperatura 30) e limite de taxa de log no drop-in systemd; nenhum histórico apagado; (4) recuperação: drop-in com Restart=on-failure e StartLimitBurst=5/300s, sem laço infinito; (5) atualização com rollback por linha de comando (`pi/tools/gamehub-update.sh`), sem botão no site por segurança; (6) relatório da casa em `/api/report` e na aba Servidor, só dos históricos existentes; (7) fatiamento parcial e seguro do `app.py`: saúde, backup, relatório, eventos e token viraram módulos próprios, sem mudar contratos — fatiar rotas antigas fica para rodada futura; (8) eventos SSE em `/api/events` no servidor, `/api/panel` intacto e Guition sem mudança até validação no simulador e OTA aprovada; (9) token de comando opcional (`GAMEHUB_COMMAND_TOKEN`), desligado por padrão para não travar placa/app/site, ativação documentada no módulo; (10) CI em `.github/workflows/ci.yml`, ativa só após push aprovado. Validação automática: 92 testes do Pi passando (novos e existentes pertinentes). Publicação no Pi e confirmação física registradas no relatório da rodada; sem push.

## Guition: descanso com fundo liso, sem nada atrás — 12/12/2026 (correção, não instalado)

Após a OTA das telas de descanso, o dono fotografou a placa: grandes áreas que deveriam ser azul-tinta/violeta profundo saíram em amarelo vivo (folgas entre módulos na Grade, faixa do relógio na Noite) com listras horizontais multicoloridas onde havia o gradiente do céu; texto, layout, dados, módulos e lua estavam certos. Ou seja, o defeito estava no caminho de preenchimento do fundo/gradiente, não na conversão das cores dos módulos e do texto, que usam a composição g26 (`g26Round`/`g26FillC` com `g26C`). O simulador não pegou porque o canvas do host não é o sprite girado da placa e o `fillScreen` do mock converte a cor corretamente.

Decisão do dono: "quero sem nada atrás". As três telas (Grade, Noite e Fusão) agora têm fundo sólido, liso e escuro, uma cor só, desenhado por `g26Round` — o mesmo caminho dos módulos — sem gradiente, faixas, estrelas, horizonte, lua, brilhos ambientes nem translucidez; módulos com preenchimento sólido e borda fina. A diferença entre os estilos é só layout e acento (Fusão = grade com acento cobalto no módulo do relógio). Informação completa, alerta âmbar contido, tela inteira acordando e seletor nas Configurações mantidos. `g26C` virou `constexpr` e `PanelIdle26.h` ganhou `static_assert` travando as cores-chave do descanso no RGB565 que vai para a tela, valendo na compilação do firmware e do simulador.

Validação automática: 11 testes de host do firmware passando (`test_panel_home_v2.cpp` segue fora neste Linux por incompatibilidade pré-existente do mock), simulador e regressão visual com referências atualizadas só nas cenas de descanso afetadas (`descanso-noite`, `descanso-fusao`, `descanso-offline`; Grade e aberto inalterados no simulador) e conferência com 26 imagens idênticas. Compilação e hash do binário registrados no relatório da correção. Sem push e sem nova OTA nesta etapa. Pendente do dono: autorizar a OTA de correção com código da tela, preservando o slot de retorno, e confirmar fisicamente as três telas com fundo liso.

## Token nos clientes e eventos na Guition — 12/12/2026 (pronto, NÃO ativado)

Dono aprovou token e eventos; nesta etapa nada foi ativado no Pi, nenhum
token real foi gerado, sem OTA e sem push. Mecanismo entregue e testado só
com token fictício em testes locais.

**Token por cliente** (servidor já tinha `command_token.py`: opcional via
`GAMEHUB_COMMAND_TOKEN`, cabeçalho `X-GameHub-Token`, leituras livres,
`/api/pc/hello` isento):

- **Site:** `static/token.js`, carregado antes dos demais scripts nas
  páginas que comandam (principal, Pixel Display, prévia da TV), acrescenta
  o cabeçalho a todo POST quando há token em `localStorage`
  (`gamehub_token`); sem token salvo o `fetch` passa intacto e GET nunca
  leva o cabeçalho. Aba Servidor ganhou cartão discreto para salvar/remover
  neste navegador, sem exibir o valor salvo.
- **Windows:** `Api.post` envia o cabeçalho quando há token; fonte, nesta
  ordem: variável de ambiente `GAMEHUB_COMMAND_TOKEN` do PC, senão o salvo
  nos Ajustes (QSettings `command_token`, caminho já usado pelo app).
  Campo de senha nos Ajustes salva/remove sem exibir o valor. Sem token,
  comportamento atual; `/api/pc/hello` nem recebe o cabeçalho.
- **Guition:** POST de comando leva o cabeçalho só com token provisionado
  em `firmware/Painel/PanelSecrets.h` (no `.gitignore`, nunca versionado;
  `PanelSecrets.example.h` é o modelo). Sem o arquivo ou com valor vazio,
  o firmware se comporta como hoje. Provisionamento exato antes da
  compilação final: copiar o exemplo para `PanelSecrets.h`, pôr o token
  entre as aspas, compilar com o FQBN do §7 e conferir no `git status` que
  o arquivo não aparece.

**Eventos na Guition — long-polling, não SSE.** No ESP32 uma conexão SSE
infinita é frágil (meia-aberta difícil de detectar, socket preso durante
OTA); o pedido curto é limitado e reconecta naturalmente. Servidor ganhou
`GET /api/events/wait?since=N&timeout=S` (teto de 25 s) reaproveitando a
versão do SSE, agora com `Condition` (vários esperadores sem corrida);
SSE e `/api/panel` intactos. A versão avança na busca de perfis e em POST
de comando aceito (`/api/pc/hello` não avisa); mudanças só percebidas por
ciclos de leitura continuam cobertas pela reserva. Firmware: tarefa
`eventsTask` espera com `timeout=10`; versão nova dispara `fetchNow`
(busca `/api/panel` já, como após comando) e a consulta periódica vira
reserva de 45 s. Se o canal falhar (Pi antigo sem o endpoint, rede fora),
recuo crescente de 1 s a 30 s e a reserva volta aos 5 s de hoje — nunca
pior que o atual. A resposta "sem mudança" renova o frescor para comandar
(o cache é o estado atual; timeout de 10 s abaixo do limiar de 15 s do
modo offline, sem janela de bloqueio); mudança anunciada não renova antes
da leitura nova. A espera aborta se comando ou OTA começar — fila de
comandos e OTA têm prioridade e nunca esperam o canal. Selo offline/cache,
descanso de 1 quadro/min, interface 2.5 e portões/fechaduras somente
leitura preservados. Lógica pura em `PanelEvents.h`.

**Validação automática** (confirmação física pendente, ver ordem abaixo):
testes novos do Pi (espera/timeout/bump acordando/parâmetros/SSE/token
exigido e isento/bump seletivo), do site via Node e do Windows com sessão
falsa, todos com token fictício; suíte do Pi com 306 testes e só os 11
erros pré-existentes de dependências opcionais ausentes neste ambiente
(`ps5_remoteplay`/`bleak`/`xbox`); 12 testes de host do firmware passando
(`test_panel_home_v2.cpp` segue fora, pré-existente), incluindo o novo
`test_panel_events.cpp` simulando evento que dispara busca, reconexão com
recuo, reserva periódica, prioridade e frescor; regressão visual com 26
imagens idênticas. Compilação arduino-cli 1.6.0/core esp32:esp32 3.3.12,
FQBN do §7, sem token: 2.366.484 bytes (75%) da partição de 3 MB e 80.568 bytes (24%) de RAM global; binário fora do Git em
`~/workspace/gamehub/build-guition-eventos/Painel.ino.bin`, SHA-256
`5298e6ca1f30ea0be5fb3e3175a618c602479577c92480e7dd69d635414cbb6c`, MD5 `71e73d87f63d839916d0c35acd884f12`. Nada publicado no Pi nesta etapa: o endpoint
novo vai junto na publicação do servidor, com backup/rollback.

**Ordem exata de ativação** (só depois desta etapa, com o dono):

1. Publicar o servidor no Pi (com backup/rollback, ex.:
   `pi/tools/gamehub-update.sh`), ainda **sem** `GAMEHUB_COMMAND_TOKEN` no
   ambiente — token continua desligado; conferir `/api/events/wait` e o
   site novo respondendo.
2. Provisionar o token (gerar o valor e guardá-lo fora do Git): salvar no
   site (aba Servidor, em cada navegador usado), no app Windows (Ajustes
   ou ambiente) e em `firmware/Painel/PanelSecrets.h`. Ainda não exigir
   nada no Pi.
3. Compilar o firmware com o token provisionado (FQBN do §7; conferir que
   `PanelSecrets.h` não entra no Git) e anotar SHA-256/MD5 do binário.
4. OTA na Guition com o código da tela, preservando o slot de retorno.
5. Confirmar comandos de verdade nos três clientes (Guition, site,
   Windows) e o canal de eventos na placa (mudança reflete sem esperar a
   reserva; desligar/religar o Pi mostra selo e reconecta).
6. Só então exigir o token no Pi: drop-in
   `/etc/systemd/system/gamehub.service.d/command-token.conf` (0600, root)
   com `Environment=GAMEHUB_COMMAND_TOKEN=<valor>`, `daemon-reload` e
   reinício do serviço; conferir comando sem token recusado (401), com
   token aceito e os três clientes comandando.
7. Reversão em um comando, se algo travar:
   `sudo rm -f /etc/systemd/system/gamehub.service.d/command-token.conf && sudo systemctl daemon-reload && sudo systemctl restart gamehub`
   — volta ao comportamento atual (token desligado) sem tocar nos
   clientes.

**Oscilação online/offline após a OTA de eventos — causa e correção.**
O dono relatou a tela alternando offline/online com o servidor saudável:
long-polling a cada ~10 s com 200, `/api/panel` só na reserva de 45 s,
sem quedas de Wi-Fi nem falhas de busca. Causa confirmada no código:
`g2Fresh()` e os demais limiares de frescor olhavam só a idade de
`/api/panel` (<15 s); a renovação de frescor dos eventos (`aliveAt`) só
alimentava o caminho de comando, não o indicador nem as telas. Correção:
conceitos separados em `PanelOffline.h` — servidor vivo (painel OU
eventos responderam há pouco, `eventsLastOkAt` inclui mudança anunciada)
e dado atual (painel recente OU eventos provando "sem mudança",
`eventsAliveAt`). Indicador Online/Pi OK usa servidor vivo; estado
conhecido e comando usam dado atual; servidor vivo com dado velho mostra
cache discreto ("Online · cache"), nunca "offline". Offline declarado só
com Wi-Fi fora pela histerese existente ou os dois canais falhando;
recuperação por qualquer canal limpa uma vez, sem piscar. Reserva de
45 s, recuo em falha, descanso de 1 quadro/min, interface 2.5 (só a
lógica de frescor, sem redesenho) e token provisionado fora do Git
preservados. A exigência do token no Pi continua suspensa até esta
correção ser validada na placa.

Validação automática: `test_panel_events.cpp` ganhou a simulação do
defeito (eventos a cada 10 s + painel a cada 45 s por 3 min nunca
offline nem dado velho; mudança anunciada = vivo com cache; dois canais
falhando declaram após o limiar; recuperação sem piscar) e os 12 testes
de host do firmware passam (`test_panel_home_v2.cpp` segue fora neste
Linux, pré-existente). Simulador ganhou os cenários `home-eventos` e
`descanso-eventos` (painel de 40 s atrás, eventos saudáveis: online e
dado atual na Home e no descanso); regressão visual com 28 imagens
idênticas. Compilação arduino-cli/core esp32:esp32 3.3.12, FQBN do §7,
com token provisionado: 2.367.030 bytes (75%) da partição de 3 MB e
80.576 bytes (24%) de RAM global; binário fora do Git em
`~/workspace/gamehub/build-guition-eventos-v2/Painel.ino.bin`, SHA-256
`0536b6435a0e169c99f2c6be5267005a51d8cf36b212a4fb9dc340b11ef265d8`, MD5
`a6f49f508353eb6fc0fc5f9014a38687`. Pendente do dono: OTA de correção com
código da tela preservando o slot de retorno, confirmar que o indicador
fica estável em Online e só então ativar a exigência do token no Pi
(passo 6 da ordem acima).

**Estilo Persona selecionável — implementado localmente, sem OTA.**
Antes da mudança, backup completo do estado aprovado foi guardado fora do
Git (`~/workspace/gamehub/backup-2026-12-12-antes-persona/`, zip sem
segredos em `~/workspace/your_files/` e na pasta "GameHub — backups" do
Drive do dono): firmware eventos v2 (app1) e descanso fundo liso (app0),
bundle Git da branch e da master, e cópia do Pi sem segredos nomeados.

O Persona entra como estilo selecionável ao lado do visual atual, com o
visual atual como padrão após a OTA — o dono ativa em Configurações >
"Estilo Persona" e volta em Configurações > Estilo da tela > "Atual", sem
OTA nova; a escolha persiste na NVS (`uiStyle`, `personaNight`). Lateral
esquerda de navegação completa com nomes enxuta (12 destinos a um toque:
Início, Casa, Luzes, LEDs, PC, TV, Jogos, Consoles, Câmeras, Histórico,
Desligar, Configurações), coluna diagonal vermelha, só o ativo em branco.
Home com leitura calma, cenas em faixa única, luzes 2x2 grandes com - e +
sem slider, equipamentos em fileira, alerta âmbar de janela/portão e
Desligar tudo com dois toques. Intensidade: ao tocar - ou +, o bloco da
luz preenche na proporção da porcentagem com a porcentagem grande, segura
0,6 s após o último toque e some em 0,8 s voltando ao vazado; toque novo
reabre na hora e nada se arrasta. Luzes com grade e detalhe (cores em
blocos grandes), Casa e Jogos próprios no estilo, descanso Persona como
quarta opção sem remover Grade/Noite/Fusão, vermelho Dia/Noite contida
nas Configurações e offline/cache com comandos bloqueados. LEDs, PC, TV,
Consoles, Câmeras, Histórico e Desligamento continuam acessíveis pela
lateral com a página atual emoldurada e reduzida na área de conteúdo —
redesenho próprio dessas páginas fica para rodada seguinte. Portões e
fechaduras somente leitura, interface 2.5 intacta, eventos/long-polling,
offline gracioso, descanso de 1 quadro/min, comando pendente e token
provisionado fora do Git preservados; a exigência do token no Pi continua
suspensa aguardando confirmação física. Fundo liso sem nada atrás, cores
pelo caminho g26 dos módulos e cores-chave travadas por static_assert;
vermelho e toque da lateral (216x54) pedem confirmação física.

Validação automática: novo `test_panel_persona.cpp` (seleção/persistência,
lateral de 12 destinos, proporção e tempos do fade) e os demais testes de
host do firmware passando (`test_panel_home_v2.cpp` segue fora neste
Linux, pré-existente). Simulador ganhou 10 cenários Persona (Home,
intensidade, Luzes, detalhe, Casa, Câmeras, Jogos, Configurações,
descanso e offline) sem sobreposição de botões, com checagens de lateral,
dois toques, intensidade e offline sem comando; regressão visual com 38
imagens idênticas, referências novas só das cenas Persona e do seletor de
descanso com quatro estilos. Compilação e hash do binário registrados no
relatório da rodada; OTA de validação depende de código da tela do dono.

## Servidor: comando de luz rápido e último estado conhecido — 12/12/2026 (pronto, NÃO publicado no Pi)

Após o relato de "enviando" longo e "sem leitura dessa luz", o lado servidor
(`pi/gamehub/lights.py` + rota em `app.py`) mudou sem tocar firmware:
falha passageira mantém o último estado lido com `ok=True` e campos novos
`stale`/`fails`/`pending`/`at` (também em `lights_list`); só vira sem
leitura após 3 falhas seguidas ou cache de 10 min; nunca leu continua
`ok=False`. BLE WS2811: 2 tentativas (antes 3), timeout de conexão 8 s
(4 s com leitura recente; antes 20 s), reply 2 s, teto síncrono 30 s
(antes 40 s). `POST /api/lights` para `ws`/`all`/cena responde na hora
`accepted=true`/`confirmed=false` com estado otimista `pending/stale` até
confirmar ou reverter; `cob`/`ceiling` diretos mantêm confirmação síncrona
(`stale` não conta como confirmado); cena desconhecida retorna `ok=false`.
Rajadas para a mesma luz coalescem em 350 ms (só o último valor vai ao
dispositivo). Poll de 60 s cede 20 s após comando e não enfileira atrás de
comando. Telemetria agregada de duração/resultado em
`/api/system/health` (`lights_telemetry`) e log com duração do comando.
Validação: novo `pi/tests/test_lights_fast.py` (17 testes com mocks);
suíte do Pi local 292 testes, 26 erros pré-existentes de dependência
ausente neste ambiente (flask/ps5/xbox), igual à base. Publicação no Pi
pendente de integração, com backup/rollback dos dois arquivos.

## Luz rápida: otimista, coalescência, cache e power Persona — 12/12/2026

Após a OTA Persona, o dono relatou "enviando" com retorno longo e luz
caindo para "sem leitura". Causa: BLE/rede das luzes com timeouts
anteriores ao Persona (LED do teto timed out, WS2811 não encontrado na
tentativa 1, PartyLight sem anúncio; Pi com subtensão e fonte nova a
caminho) somados a software que bloqueava a rota no BLE (até 40 s),
recusava comando com outro em andamento, só mudava o bloco na
confirmação e derrubava `ok=false` para sem leitura na primeira falha.

Servidor publicado no Pi em 12/12/2026 (backup
`/opt/gamehub-backup-luz-rapida-20261212-161952`, rollback restaurando
`lights.py`/`app.py` e reiniciando o serviço; `/api/panel` e saúde
conferidos, telemetria `lights_telemetry` presente, token continua
desligado): último estado conhecido com `stale`/`fails`/`pending`,
sem leitura só após 3 falhas ou cache de 10 min, aceite rápido
`accepted`/`confirmed`, coalescência de 350 ms por luz, BLE com
2 tentativas e timeouts menores, poll cedendo ao comando.

Firmware pronto, aguardando OTA com código da tela: retorno otimista
honesto por luz com reversão e toast em falha, coalescência de
+/− em 400 ms, fila por luz sem travar outras, selo enviando que vira
aguardando aos 4 s, cache recente comandável marcado `· cache` e sem
leitura de verdade bloqueando. Pedidos do dono nesta rodada:
preenchimento de intensidade e porcentagem grande por cerca de
4 segundos (3–5 s pedidos) antes de voltar ao vazado, e símbolo de
power minimalista só on/off em todos os blocos de luz Persona
(Home, grade de 7/futuras e detalhe), esmaecido e sem ação sem
leitura. Binário fora do Git em
`~/workspace/gamehub/build-guition-luz-rapida/Painel.ino.bin`,
SHA-256 `c61d367fc9ee324a52c5842040c4b4203b587d2aeeaacd9d042ce3fcead76f16`,
MD5 `13978abbc10cbe1b6e0ece2291b9deb0`, 76% da partição.
Validação automática: 17 testes novos do servidor com mocks e suíte
do Pi sem falha nova; 14/14 testes de host do firmware; simulador com
cenários de luz lenta/aguardando/falha/cache e regressão visual com
42 imagens idênticas. Confirmação física pendente: aprovar prévias do
power, OTA preservando slot de retorno, toque rápido virando um
comando, luz lenta sem travar outra, falha revertendo, cache
comandando. Só depois, exigência do token no Pi. A fonte nova segue
importante para a causa física dos timeouts.

## Persona: tipografia condensada itálica — 12/12/2026 (pronto, sem OTA)

Tratamento tipográfico 3 aprovado pelo dono, só no estilo Persona:
condensada itálica verdadeira onde é identidade, Roboto no corpo. Fonte
Noto Sans Display Condensed ExtraBold Italic (Google, SIL OFL 1.1;
pacote do sistema `fonts-noto-extra`, licença conferida em
`/usr/share/doc/fonts-noto-extra/copyright` e nos metadados da fonte).
Novo gerador complementar reproduzível
`firmware/tools/gerar_fontes_persona.py` (não toca a regeneração Roboto
de `gerar_recursos_26.py`) gerando `assets/GH26PersonaFonts.h` no mesmo
formato A4/Glyph/Font, em três cortes: p25 lateral/cenas (27.231 B),
p34 títulos (47.207 B) e p52 números grandes/intensidade (105.557 B) —
179.995 B de flash no total, 197 glifos por corte (ASCII, Latin-1 e
•…–—€; acentos do português e ° · % − + … presentes). A Noto não tem
U+2212 nem setas: o menos reaproveita o hífen com o avanço do + e as
setas ficam de fora (firmware mostra "·"). Dígitos com avanço fixo
(tabular) imposto no gerador: relógio e porcentagem não dançam.
`assets/LICENCA-NOTO.txt` criada e `assets/LICENCA-ROBOTO.txt` também
(a citada pelo gerador Roboto não existia no repo), ambas com o texto
OFL 1.1 padrão.

Aplicação (`F26_P25/P34/P52` no caminho g26, cores travadas intactas):
GAMEHUB e os 12 nomes da lateral em caixa alta com tracking 1
(CONFIGURAÇÕES 177 px no limite de 184, HISTÓRICO 116 px; "LEDs"
preserva a grafia; rótulos como literais porque o `toUpperCase` do
Arduino só cobre ASCII), cenas em caixa alta com tracking, títulos de
tela/seção, relógio da Home, temperatura/umidade e watts, nomes de
luz/equipamento/sensor/porta, valores da Casa, kicker e título de
Jogos, opções das Configurações, botão Desligar tudo, sinais −/+,
porcentagem de intensidade, data e valores do descanso Persona e
título/código OTA da tela offline. Corpo e status (clima, online,
status das luzes/equipamentos/portas, alertas, notas) continuam na
Roboto; o relógio gigante do descanso segue na Roboto 190 (um corte
condensado desse tamanho custaria flash demais para 12 glifos).
Alvos de toque, layout, fundo liso, intensidade ~4 s voltando ao
vazado, power minimalista, retorno otimista/coalescência, eventos,
offline/cache, descansos Grade/Noite/Fusão/Persona, seletor reversível,
portões somente leitura, visual atual e 2.5 preservados; token fora do
Git e exigência no Pi continua desligada (nada foi tocado no Pi/placa).

Validação automática: novo `firmware/tests/test_persona_fonts.cpp`
(presença de glifos, dígitos tabulares, menos alinhado com +, largura
da lateral/cenas/relógio/100%) e os demais testes de host passando
(15/15 arquivos; `test_panel_home_v2.cpp` segue fora neste Linux,
pré-existente). Simulador 2.6: mudaram só as 14 cenas Persona;
referências regravadas só nelas e regressão visual final com 42
imagens idênticas (as 28 do visual atual/descansos não mudaram).
Compilação arduino-cli 1.6.0/core esp32:esp32 3.3.12, FQBN do §7:
2.586.274 bytes (82%) da partição de 3 MB e 80.760 bytes (24%) de RAM
global, sem avisos novos. Binário fora do Git em
`~/workspace/gamehub/build-guition-persona-tipografia/Painel.ino.bin`
(2.586.544 bytes), SHA-256
`b98bedf3c93031d846f0cdded53fc26dc49437e84e40b44d0a36d6349c9c1812`,
MD5 `c0dac2de8804affc184b129f9ecf4543`. Sem push e sem OTA. Pendente
do dono: aprovar as prévias, OTA com código da tela preservando o slot
de retorno e confirmar fisicamente lateral (CONFIGURAÇÕES), relógio,
porcentagem de intensidade e legibilidade; só depois, exigência do
token no Pi.

### CI corrigida (12/12/2026)

Primeira execução da CI no PR 9 falhou: o workflow instalava só
`flask` e `pillow` (pytest nem estava instalado, caía no unittest) e
16 testes quebravam no import — `requests` (6 módulos), `ps5_remoteplay`
(9 testes de consoles) e `xbox` (1). Correção só no workflow: instalar
as dependências reais `pi/requirements.txt`,
`pi/requirements-consoles.txt` e `pi/requirements-pixel.txt`, rodar
`unittest discover` direto, compilar e executar os testes de host do
firmware (exceto `test_panel_home_v2.cpp`, incompatibilidade
pré-existente documentada) e rodar a regressão visual sem fallback que
esconda falha. Validação em venv limpo Python 3.12 com exatamente esses
comandos: 323 testes do Pi OK, 15 testes de host OK e regressão visual
com 42 imagens idênticas. Sem push nesta etapa; o dono importa o bundle
e faz o push da correção.

### CI, segunda falha: ArduinoJson no simulador (12/12/2026)

Com as dependências do Pi corrigidas, testes do Pi e de host passaram no
PR 9, mas a regressão visual falhou ao compilar o simulador:
`preview_2_6.py` procurava `ArduinoJson.h` só em
`~/Documents/Arduino/libraries/ArduinoJson/src`, caminho que não existe no
runner. Correção: o simulador aceita `ARDUINOJSON_SRC` apontando para a
pasta `src/` da biblioteca, com fallback para os caminhos usuais do Arduino
IDE localmente e erro claro se não achar; o workflow baixa o ArduinoJson
7.4.3 (mesma versão da placa) do índice oficial
`downloads.arduino.cc/libraries`, confere o SHA-256 do zip e exporta
`ARDUINOJSON_SRC`. Conferidos os demais caminhos fixos no caminho da CI:
geração de arte, pacote do cartão e etiqueta não dependem de fonte/ferramenta
local (etiqueta já tinha fallback e fica fora da comparação) e nenhum outro
header externo entra no simulador além do ArduinoJson. Validação simulando o
runner, com `HOME` vazio e só o zip verificado extraído: regressão visual
com 42 imagens idênticas. Sem push nesta etapa; o dono importa o bundle e
faz o push da correção.

### CI, terceira falha: faixa de 1 px na regressão visual (12/12/2026)

Com ArduinoJson presente, tudo passou até a comparação de telas: só
`persona-cameras.png` mudou, 936 pixels na caixa (300, 83, 1236, 84) —
a faixa superior da página legada escalada na moldura Persona. Causa:
o topo dessa página cai matematicamente em y=84 (e a esquerda em
x=300), mas o mock `pushRotateZoom` do simulador truncava o float; com
FMA/contração de ponto flutuante o cálculo vira 83,99999 conforme o
compilador e a página inteira sobe 1 px só no runner. Reproduzido
localmente compilando com `-march=native -ffp-contract=fast`: mesma
caixa e mesmos 936 pixels. Correção determinística no simulador:
epsilon de 0,001 antes do truncamento (muito menor que o passo da
escala 0,776 e que a menor fração legítima 1/67), sem tolerância na
comparação e sem regravar referência. Validação: regressão visual com
42 imagens idênticas no compilador local e também com FMA forçado.
Sem push nesta etapa; o dono importa o bundle e faz o push da correção.

## Bluetooth Manager 2.0 — branch de desenvolvimento em 09/12/2026

Base f1b03aa. Coordenação por identidade física, fila com notificação entre loops, três modos, métricas e diagnóstico em Servidor. Configuração, comparativo simulado, limitações elétricas, procedimento de instalação e retorno em [BLUETOOTH-MANAGER.md](BLUETOOTH-MANAGER.md). Publicação na branch feature/bluetooth-manager-v2. A instalação e os testes com equipamentos aguardam autorização e verificação da alimentação.

## 12/12/2026 — Persona 2.7.0 e Bluetooth Manager reintegrado

A master recebeu o Bluetooth Manager 2.0 em 737f1e7 sobre o Persona do PR 9. O Raspberry em 192.168.3.107 executa o servidor 2.7.0 com a fila de luzes assíncrona e um adaptador em compatibilidade. Diagnóstico e saúde verificados, subtensão 0x50005 presente. Evitar atribuir estabilidade elétrica à mudança de software. Testes isolados do servidor na integração BLE, 332 executados com um ignorado. Backups de código no Pi em /var/backups/gamehub-persona-20261212-195715.tgz (antes do BLE) e /var/backups/gamehub-persona-20261212-200541.tgz (antes do site 2.7). Para voltar, parar gamehub, restaurar os arquivos correspondentes de /opt/gamehub do arquivo escolhido e iniciar gamehub. Dados privados em /var/lib/gamehub.

Site Persona validado na aba Servidor em 390 e 1366 px. App Windows substituído em Desktop/Gamehub/windows/dist/GameHub.exe e reaberto na bandeja, PC online e 34 testes aprovados. Backup GameHub-anterior-persona-20261212.exe na pasta work deste chat. Para reverter, sair pelo ícone de bandeja, restaurar a cópia no mesmo destino e executar com --tray.

Guition 9bdbd84 compilada como 2.7.0, SHA-256 d1a1786a84506eb1ecc639d97b7409c9f0214bdc3a14246d1182c26baba722d2, 2569840 bytes. Câmeras 992×558 sem redução, paginação de luzes e componentes Persona para as páginas internas ainda escaladas. Comparação de 42 imagens aprovada após revisão das duas referências alteradas. OTA realizada em 12/12, binário de 2570112 bytes com hash conferido. Guition iniciou em app1 com Persona 2.7.0, app0 preservada. Janela fechada, toque inicializado, recursos carregados e leituras do servidor confirmadas. Captura inicial com Mesa PC e LED do teto sem resposta. Teste físico dos comandos pendente.
### Persona: interruptores Tuya de volta na página Luzes (12/12/2026)

Regressão relatada pelo dono: no estilo Persona ele não achava os
Botões 1 a 4 nem o led mesa videogame. Causa: o Pi publica os
interruptores Tuya em `/api/panel` normalmente e o visual atual os
mostra no rodapé "Casa (Tuya)" da página Luzes, mas a página Luzes
própria do Persona não incluía esse rodapé. Correção só no Persona:
faixa "CASA (TUYA)" abaixo da grade, blocos grandes com nome, estado e
power minimalista, ligado em branco com texto vermelho e desligado
vazado, comando igual ao visual atual (`/api/lights` com
tuya/id/code/on), retorno otimista com selo "enviando…" até o painel
confirmar (prazo de 15 s volta ao estado real) e bloqueio sem dado
atual. Item que o Pi não publica como luz (ex.: Garagem) aparece
somente leitura, sem botão de comando — portões/fechaduras seguem
somente leitura. Layout: com 1-2 fileiras de luzes a grade mantém o
bloco cheio; com 7-8 luzes a grade usa bloco compacto (power e −/+
sem sobreposição) para a faixa caber inteira acima da barra da base;
até 8 itens Tuya (3 colunas, 4 quando passam de 6). Auditoria das
demais páginas Persona: sem outra perda de comando do mesmo tipo —
LEDs do PC, PC, TV, Consoles, Câmeras, Histórico e Desligamento
continuam acessíveis pela lateral nas páginas atuais emolduradas;
perdas restantes são de informação/atalho já conhecidas (Casa sem
energia/tomadas, movimento e previsão; Home sem cena "acesas"/ligar
tudo; Configurações sem brilho/arte/diagnóstico, que seguem no visual
atual). Validação: testes de host 15/15 arquivos (novas checagens de
layout, somente-leitura e otimista em `test_panel_persona.cpp`),
simulador com cenário `persona-luzes` semeando os 6 itens Tuya e
checando comando do Botão 2 e ausência de botão na Garagem, regressão
visual com 42 imagens idênticas (só `persona-luzes.png` regravada) e
compilação arduino-cli/core esp32:esp32 3.3.12: 2.590.246 bytes
(82%) da partição e 80.760 bytes (24%) de RAM global. Binário fora do
Git em `build-guition-persona-tuya/Painel.ino.bin`. Sem push e sem
OTA nesta etapa; aguarda aprovação da prévia e código da tela.

### Persona: contorno de toque segue a diagonal (12/12/2026)

Relato do dono: ao clicar num bloco Persona, o contorno de confirmação
de toque ainda era retangular reto, sem seguir o itálico/diagonal.
Causa: o destaque compartilhado (`PanelFeedbackDraw.h`) desenhava sempre
retângulo arredondado e o botão registrado não guardava a inclinação do
bloco. Correção: `Button` e `panelfeedback::Rect` ganharam `skew`
(0 = reto, visual atual e 2.5 intactos); cada bloco Persona registra a
diagonal dele (lateral 10, blocos 14, subáreas da luz proporcional à
altura) e destaque, contorno pendente e selo "enviando…" desenham o
paralelogramo com a mesma diagonal. Páginas legadas emolduradas no
Persona continuam retas, como o conteúdo delas. Alvos, layout e cores
inalterados. Validação: testes de host 15/15 arquivos (novas checagens
de skew/cantos em `test_panel_feedback.cpp`), simulador com cenário novo
`persona-toque` (destaque numa cena e selo num bloco de luz, checando
que todo botão Persona tem diagonal e o legado não), regressão visual
com 43 imagens idênticas (só `persona-toque.png` nova) e compilação
arduino-cli/core esp32:esp32 3.3.12: 2.590.846 bytes (82%) da partição
e 80.776 bytes (24%) de RAM global. Binário fora do Git em
`build-guition-persona-toque/Painel.ino.bin`, incluindo a faixa Tuya.
Sem push e sem OTA nesta etapa; aguarda aprovação da prévia e código
da tela.

### Football Hub (13/12/2026, local, sem publicar)

Módulo novo de futebol, preservando o existente. Servidor:
`pi/gamehub/football.py` (blueprint próprio, cache
`football_cache.json` e favoritos `football_favorites.json` no
diretório de dados, loop adaptativo com backoff, `events.bump()` só
quando o dado visível muda, bloco compacto `football` no
`/api/panel`, POSTs sob o token de comando). Fontes gratuitas:
football-data.org v4 como primária licenciada (BSA/PL/PD/BL1/SA/FL1/
CL, calendário/resultados/classificação/artilharia), token só pela
variável `GAMEHUB_FOOTBALL_DATA_TOKEN` no ambiente do serviço, nunca
no Git; sem token, fallback TheSportsDB (chave pública, só
Brasileirão e Premier League verificados) e openfootball CC0 (só
Premier League verificada), demais ligas indisponíveis honestas.
Placar ao vivo só via ESPN não oficial, DESLIGADO por padrão
(`GAMEHUB_FOOTBALL_LIVE_ESPN=1` liga, rotulado "fonte não oficial";
termos da Disney proíbem automatizar — decisão do dono). Notícias
RSS DW Brasil filtrada + Guardian, só manchete/resumo/fonte/link.
Favoritos locais e notificações de início/gol/fim deduplicadas e
desligáveis. Repositórios avaliados e fora do runtime: hudl/open-data
(StatsBomb, histórico, licença própria com atribuição), soccerdata
(scraper pesado, Apache-2.0 no código, dados sob termos de cada
site) e mplsoccer (visualização MIT, sem dado próprio).
Site: aba Futebol (`static/futebol.js`, busca própria, pt-BR).
Guition Persona: lateral de 12 intacta; bloco FUTEBOL grande na
página Jogos abrindo subpágina própria (destaque, próximos, recentes,
classificação resumida, aviso, fonte/idade, voltar), lógica pura em
`PanelFootball.h`; parse do bloco `football` defensivo e correção do
parse de `playing`/`recent`, que nunca era preenchido.
Validação automática local: suíte do Pi com 341 testes OK (17 novos
de futebol, HTTP simulado), testes de host do firmware verdes
(novo `test_panel_football.cpp`, 33 checagens), regressão visual com
44 imagens idênticas (nova `persona-futebol`, `persona-jogos`
regravada pelo bloco de entrada) e compilação arduino-cli/core
esp32:esp32 3.3.12 com 2.607.920 bytes (82%) da partição e 81.000
bytes (24%) de RAM global; binário fora do Git em
`build-guition-football/Painel.ino.bin`. Sem push, sem publicar no Pi
e sem OTA. Pendente do dono: criar a conta gratuita no
football-data.org e definir o token no Pi, decidir o live ESPN,
aprovar as prévias, publicar o servidor, OTA com código da tela
preservando o slot de retorno, favoritar os times e confirmar
fisicamente.

### Persona Neutro grafite selecionável (13/12/2026, local, sem OTA)

Pedido do dono após ver as variantes neutras: cor de identidade do
Persona selecionável nas Configurações, linha "Cor do Persona" com
Vermelho (padrão de quem já usa), Vermelho noite e Neutro grafite,
persistida na NVS (`personaColor`, padrão 0; valor inválido volta ao
vermelho) e trocável sem OTA nos dois sentidos. Paleta pura em
`PanelPersonaStyle.h` (`palette()`): grafite 0x3A3D42 na lateral,
cunha do descanso e preenchimentos, texto grafite escuro sobre o bloco
ativo branco, cinza claro 0x9AA3AF como identidade legível sobre o
fundo escuro e borda 0x565E68; cores-chave travadas por `static_assert`
no RGB565. Vale para lateral, cenas, faixa Tuya, Futebol, Jogos,
Configurações e descanso Persona; contorno de toque e selo pendente
inclinados em cinza claro no neutro (verde-limão/ciano continuam no
visual atual e no Persona vermelho). Visual atual e interface 2.5
intactos. Validação automática local: testes de host verdes (34
checagens em `test_panel_persona.cpp`, 9 novas de paleta/contraste;
`test_panel_home_v2.cpp` segue fora neste Linux por incompatibilidade
pré-existente), simulador com 3 cenas novas (`persona-neutro-home`,
`persona-neutro-luzes`, `persona-neutro-configuracoes`), regressão
visual com 47 imagens (só `persona-configuracoes` regravada pela linha
da cor, mais as 3 novas) e compilação arduino-cli/core esp32:esp32
3.3.12 com 2.608.932 bytes (82%) da partição e 81.008 bytes (24%) de
RAM global; binário fora do Git em
`build-guition-persona-neutro/Painel.ino.bin`, incluindo faixa Tuya,
contorno inclinado e Football Hub locais. Sem push, sem publicar no
Pi e sem OTA. Pendente: aprovação das prévias, OTA com código da tela
preservando o slot de retorno e confirmação física da troca nas
Configurações.

### Football Hub: só Champions League e Palmeiras (13/12/2026)

Pedido do dono após a instalação: aparecer somente UEFA Champions
League e jogos do Palmeiras, seja Brasileirão, Paulista ou qualquer
outra competição. Servidor e site ajustados; firmware não precisou
mudar, porque o bloco do painel já vem filtrado do servidor.
Verificação de fontes em 13/12/2026: TheSportsDB Champions League
l=4480 com rodadas completas da temporada, mas tabela vazia sem
token; Palmeiras por time id=134465, próximo jogo do Campeonato
Paulista e último da Copa Intercontinental, truncado a um próximo e
um último no gratuito. Com token football-data.org, Champions pela
competição CL e Palmeiras descoberto por /teams?name=Palmeiras e
/teams/{id}/matches, sempre filtrando o escopo. Notícias RSS e
notificações filtradas para Palmeiras/Champions; favorito inicial
Palmeiras sem escolha manual. Classificação/artilharia só da
Champions; sem token, indisponível honesta. Suíte do Pi com 341
testes OK. Publicado no Pi mesclando e preservando as mudanças
v2.7/Bluetooth e o site Persona que já estavam lá, com backup
datado de /opt/gamehub. Sem OTA nova. Pendente do dono: token
football-data.org, decisão do live ESPN e confirmação física.

### Fase 1 da expansão: energia estimada, luz adaptativa e OTA pelo navegador (13/12/2026)

Expansão aprovada pelo dono (fases em `GAMEHUB_ROADMAP.md`, referências
e licenças em `GAMEHUB_INTEGRATIONS.md`, memória em
`GAMEHUB_MEMORY_REPORT.md`, histórico em `GAMEHUB_CHANGELOG.md`):
reimplementação própria inspirada em Powercalc e Adaptive Lighting,
sem Home Assistant, sem copiar código, sem dado fictício como real.
Checkpoint prévio fora do Git em
`~/workspace/gamehub/checkpoints/fase1-2026-12-13/` (manifesto com
restauração; segredos fora de propósito).

Servidor/site (commits `74538fa`, `5e1c35a`, `6e07a3f`, `7b7b59c` sobre
`ba8ca88`, suíte do Pi com 381 testes OK): energia estimada separada da
medida (`energy_estimate.py`, perfis "a calibrar", aba Consumo), luz
adaptativa por curva do dia **desligada e em observação por padrão**
(`adaptive_lights.py`, aba Luzes; manual e cenas Jogar/Filme/Noite
pausam) e OTA da Guition pelo navegador só com token
(`guition_ota.py`, aba Servidor; token sempre exigido neste caminho,
segredo fora do Git/log/API). Publicado no Pi em 13/12/2026 à noite:
antes, os arquivos do Pi conferiam com `ba8ca88` (diferença só de CRLF
em `energy_history.py`/`store.py`); backup datado
`/opt/gamehub-backup-fase1-20261213-2219` e do `config.json`; só os 12
arquivos alterados instalados, `guition_host` provisionado no config
privado (0600), um único reinício. Conferido depois: `/api/panel` com
os blocos `energy_estimate`/`adaptive_lights`, `/api/energy/estimate`
(medido e estimado separados), `/api/lights/adaptive` desligado/
observação, `/api/system/guition-ota` disponível (segredo e endereço
configurados, sem expor valor), `/api/system/bluetooth` respondendo,
Football Hub só Champions + Palmeiras e site servindo os arquivos
novos. Nenhum dispositivo acionado; exigência global de token segue
desligada. Subtensão ativa (`throttled=0x50005`) durante tudo.

Firmware (pronto, **não instalado** — falta código OTA da tela e
confirmação física): `POST /ota/token` com `.bin` cru e
`X-GameHub-Token`/`X-Firmware-MD5`/`X-Firmware-Size`, sem confirmação
física neste caminho (decisão do dono), código da tela mantido como
retorno. Token compilado de `PanelSecrets.h` (fora do Git); vazio =
503. Comparação em tempo constante, recuo por falhas (30 s dobrando
até 15 min), um job por vez, tamanho/magic/chip ESP32-P4/MD5
conferidos, partição inativa (atual fica como retorno), JSON
`{ok,message}` antes de reiniciar, log sem token; lógica pura em
`PanelOtaToken.h` (38 checagens de host). A placa envia
`X-GameHub-Panel: guition` nas consultas ao Pi para ele aprender o IP,
sem mudar eventos/comandos/token. Faixa somente leitura na Casa do
Persona com energia estimada (rotulada) e estado do adaptativo
(`PanelPhase1.h`, 7 checagens; sem bloco = "sem leitura"); lateral,
faixa Tuya, Futebol e contorno intactos — regressão visual com 47
imagens, só `persona-casa` regravada. Compilação ESP32-P4 com o FQBN
do §7 e token provisionado: 2.616.780 bytes (83%) da partição de 3 MiB e 81.184 bytes (24%) de RAM global; binário fora do Git
em `build-guition-fase1/Painel.ino.bin` (SHA-256 `c1c59841726489445fa471b7268a50ac0cc86dc8677d24a22a90c64de205d04f`).
Pendente do dono: OTA com código da tela preservando o slot de
retorno, confirmar faixa da Casa e um envio pelo navegador, calibrar
perfis de potência e decidir ligar o adaptativo (antes em observação).

## 14/12/2026 — Merge do PR 10 (master 2.7 + Neutro/Football/Fase 1)

Conflitos resolvidos preservando os dois lados: Bluetooth Manager 2.0/Persona 2.7 da master e Persona Neutro, Football Hub (só Champions + Palmeiras), faixa Tuya, contorno inclinado e Fase 1 da branch. Na página Luzes, a paginação da master foi combinada com a faixa CASA (TUYA): 8 luzes por página quando há Tuya (9 sem), faixa presente em todas as páginas e controles Anterior/Próxima grandes no cabeçalho quando há mais de uma página. A OTA da Fase 1 já foi instalada na Guition em app1 (anterior preservada) e confirmada fisicamente pelo dono em 14/12/2026; o registro acima de firmware "não instalado" é histórico anterior a essa instalação. Luz adaptativa segue desligada/em observação, exigência global de token segue desligada e portões/fechaduras seguem somente leitura. Push deste merge é pelo PC do dono via bundle.

## 14/12/2026 — HDMI do monitor do Raspberry pelo site

Servidor > Monitor do Raspberry Pi lê e comanda /api/system/hdmi (GET e POST JSON com on booleano, sujeito ao token de comandos). Usa wlr-randr na sessão Wayland do usuário gamehub, saída HDMI-A-1. Estado de sessão, o quiosque volta ligado no boot. tv_casa continua desativado para a TCL. No Pi, pacote Debian wlr-randr instalado e backup anterior em /var/backups/gamehub-hdmi-20261214-102541.tgz. Para ligar manualmente pelo SSH como gamehub: XDG_RUNTIME_DIR=/run/user/$(id -u) WAYLAND_DISPLAY=wayland-0 wlr-randr --output HDMI-A-1 --on
Validação em 390 e 1366 px, ciclo real pelo site encerrado com HDMI ligado e 392 testes no Pi (um ignorado).
