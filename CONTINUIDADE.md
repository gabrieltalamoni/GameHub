# GameHub — documento de continuidade

Estado em **2026-12-01**. Interface Guition **2.4 instalada e conferida em captura real de 1280×800**: build `2026-12-01-guition-v2.4` em `app0`, `app1` preservando a 2.3, branch `codex/guition-v2.4-92ef489` no commit `1ebf760` enviada ao `origin`. Tela cheia com `JD9365_UI_INSET 0`, Home de 14 cartões e 7 atalhos nas coordenadas de `04-layout.json`. Gravação por cabo em COM9 com hash verificado; rollback testado de verdade (`slot0 seq=6` → 2.3, `slot1 seq=7` → 2.4) e persistência conferida em três reinícios. Backend `home_charts` implantado no Pi em 01/12, com backup em `/var/backups/gamehub-before-guition-v24-api-20261201-174618.tgz`; as 12 páginas internas foram capturadas em 1280×800. Backup verificável em `C:\Users\gabri\Documents\GameHub-backups\guition-2.4-20261201`. Ver **ATUALIZACAO-GUITION-2.4-2026-12-01.md**.

**Versão instalada:** interface Guition **2.3**, build `2026-11-30-guition-v2.3`, partição ativa `app1`, conferida em capturas físicas de 1280×720. O dono autorizou a gravação e informou a conexão USB; os envios pela rede não concluíram, então a instalação foi feita pelo cabo, com leitura de volta e SHA-256 verificado. `app0` conserva o firmware anterior. API `home_status` instalada com backup no Pi. Ver **ATUALIZACAO-GUITION-2.3-2026-11-30.md** para prova de instalação, capturas reais e retorno. A revisão foi registrada na branch `codex/guition-v2.3-31ff84028f89` e incorporada ao master por avanço direto, preservando a branch de segurança em `31ff840`.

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
6. **Iluminação para 7 luzes (pedido do dono em 02/12, ainda não iniciado):** o dono vai instalar mais três luzes. Redistribuir a tela Iluminação da Guition (hoje 4 cartões lado a lado) e a aba Luzes do site para caberem as sete. Proposta: grade de blocos compactos (4 × 2) com nome, estado e liga/desliga em um toque; tocar no restante do bloco abre um painel com brilho, cores e efeitos daquela luz. Aguardar os modelos das luzes novas antes de desenhar.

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

- Widgets do Personalizado ainda não são editáveis na placa; a composição vem do Pi.
- Brilho de cena é configurável no documento, mas o firmware ainda não aplica backlight por cena.
- Gatilhos de evento (jogar/filme) existem no Pi; o firmware ainda não envia o evento.

---

## 11. Migração para o mini PC (2026-12-04)

- Destino: BMAX B1 Plus com Debian 13 x86_64, SSD de 256 GB e Wi-Fi; IP observado `192.168.3.211`. Código instalado do commit `3f0c255`; serviços `gamehub` e `gamehub-kiosk` ativos e habilitados. O Pi anterior (`192.168.3.107`) teve os serviços parados na troca.
- Backup final privado restaurado: `20261204T144011Z.tar.gz` no diretório privado de migração do Windows, SHA-256 `ef375f03470a38565a57d265e2a0ca6572ba1fbc7bbe7730e7b656c929827daa`. Não publicar dados de execução, tokens ou o backup.
- Site e `/api/panel` responderam HTTP 200; o painel HDMI foi visto em 2560×1440. Guition aponta para o novo servidor e foi vista online; o aplicativo Windows também aponta para `192.168.3.211`. A Guition não foi regravada durante a migração.
- A fita SP110E da mesa respondeu ao comando da Guition, confirmado pelo dono. O JBL PartyLight mudou para índigo por comando do GameHub, confirmado pelo dono, depois que o adaptador CSR USB `0a12:0001` foi conectado. O Realtek interno não conseguiu conectar ao JBL.
- `lights.py` agora permite selecionar o adaptador da fita pelo fabricante USB (`ws_adapter_vendor`) sem depender da ordem `hci0`/`hci1`, com retorno ao Realtek se o solicitado faltar. **Esta mudança ainda não foi instalada no mini PC**: arquivo e instalador com backup estão preparados em `/home/gamehub/`. A conexão direta da fita no CSR funcionou depois de liberar a conexão antiga no Realtek. Falta verificar controle real da fita e JBL simultaneamente após instalar o patch.
- Há perdas intermitentes de pacotes no Wi-Fi do BMAX durante os testes Bluetooth. Confirmar estabilidade depois da troca; reservar `192.168.3.211` no DHCP do AX53 para evitar mudança do servidor. O botão da Guition ainda diz “Reiniciar Pi”; atualizar o texto em uma futura versão do firmware.
