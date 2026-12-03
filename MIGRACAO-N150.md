# Migração do GameHub: Raspberry Pi 3B → mini PC BMAX B1 Plus

Documento vivo da migração. Começou em **03/12/2026**. Estado atual na seção 9.

**Equipamento de destino (etiqueta conferida em 03/12):** BMAX **B1 Plus**, PN **G1C1**, 6 GB de RAM, eMMC de 64 GB, fonte 12 V 2 A. O pedido inicial citava um Intel N150 com 16 GB e NVMe de 512 GB; o dono confirmou que o aparelho é este. Segundo o guia do AstLinux (não é documentação da BMAX): Celeron N3350, Ethernet gigabit Realtek RTL8111/8168, entrada **M.2 2280 SATA** para SSD, BIOS por Esc/Del. Instalação prevista num SSD M.2 SATA do dono (tipo a confirmar), mantendo o eMMC.

---

## 1. Inventário do sistema original (auditoria somente leitura, 03/12/2026)

### Equipamento e sistema
| Item | Valor |
|---|---|
| Placa | Raspberry Pi 3 Model B Rev 1.2, 905 MiB de RAM, cartão microSD de 58 GB (8% usado) |
| Sistema | Raspberry Pi OS Lite 64-bit = **Debian 13 (trixie)**, aarch64, kernel 6.18.50+rpt-rpi-v8 |
| Nome na rede | `gamehub` (`gamehub.local` via Avahi) |
| Rede | **cabo** `eth0`, IP **192.168.3.107** por DHCP, gateway/DNS 192.168.3.1; Wi-Fi não usado |
| Fuso | America/Sao_Paulo, relógio sincronizado (systemd-timesyncd) |
| Energia | Fonte USB; **aviso de tensão baixa ativo** (`throttled=0x50005`) mesmo após trocar a fonte |

### Serviços e inicialização
| Serviço | Função |
|---|---|
| `gamehub.service` | Flask na porta **8080**, usuário `gamehub`, `/opt/gamehub-venv/bin/python /opt/gamehub/app.py`, reinício automático |
| `gamehub-kiosk.service` | `cage` + Chromium em tela cheia no HDMI (`/tv?aspect=3:2`, complemento `30-display-aspect.conf`) |
| `/usr/local/sbin/gamehub-reboot` + `sudoers.d/gamehub-reboot` | único comando com privilégio: reiniciar o servidor (botão na Guition) |
| Tarefas agendadas | nenhuma do GameHub (sem cron nem timers próprios); tudo roda em threads do `app.py` |

Laços de fundo do `app.py`: Tuya (5 min), clima, rede AX53, plataformas de jogos, Switch 1, MiSTer, importação de temperaturas, TV "Casa", luzes/cenas automáticas.

### Dados (`/var/lib/gamehub`, 6,9 MB)
| Arquivo | Conteúdo |
|---|---|
| `config.json` 🔒 | configuração e segredos (35 chaves; nomes em `inventario/config-chaves.txt` do backup) |
| `history.db` | SQLite: jogos (15 554 linhas), conquistas, temperaturas (16 046 amostras), consumo (diário 21, intradiário 252) |
| `state.json`, `energy.json`, `sw1_games.json`, `mister_games.json`, `tuya_cloud_pause.json` | estado |
| `psn_token.json` 🔒, `ps5_credentials.json` 🔒, `xbox_oauth.json` 🔒 | consoles |
| `tv_cert.pem`, `tv_key.pem` 🔒 | pareamento da TV TCL (vale para qualquer servidor que tenha o par) |
| `img/` | cache de imagens |

### Integrações e protocolos
| Integração | Protocolo | Depende do servidor ser o Pi? |
|---|---|---|
| Guition ESP32-P4 (192.168.3.108) | HTTP para `gamehub.local`, alternativa IP **192.168.3.107** gravada no firmware | Não, se o mini PC herdar nome e IP |
| Site/celular, TV TCL (navegador), app Windows | HTTP 8080 (`gamehub.local`) | Não |
| Fita COB, LED do teto (Magic Home) | TCP 5577 | Não |
| Fita WS2811 (SP110E) | **Bluetooth LE** pelo dongle USB Realtek RTL8821CU | Sim: o dongle vai junto |
| JBL PartyLight Stick | Bluetooth LE por adaptador **separado** (CSR8510) | Sim: adaptador vai junto; hoje desligado por energia |
| Tuya Cloud | HTTPS | Não |
| TV TCL do quarto | androidtvremote2 (TLS) | Não (certificado no backup) |
| PS5 / Xbox | ps5-remoteplay / xbox-webapi | Não |
| PC (Wake-on-LAN + app Windows) | broadcast UDP + HTTP | Não |
| Câmeras Intelbras | HTTP Digest / RTSP (PyAV) | Não |
| Roteador AX53 | API local | Não |
| HDMI-CEC | **não usado** (há `/dev/cec0`, nenhum código o usa) | — |
| GPIO, I²C, SPI | **não usados** pelo GameHub | — |

## 2. Compatibilidade ARM (aarch64) → x86-64 (Celeron N3350)

| Componente | No x86-64 | Ação |
|---|---|---|
| Código Python do GameHub | idêntico (Python puro) | nenhuma |
| Flask, requests, Pillow, bleak, dbus-fast, websocket, protobuf, aiofiles | pacotes Debian 13 amd64, mesmas versões | `apt` |
| aiohttp, pydantic-core, yarl, cryptography, PyAV 14.2.0 | rodas prontas `manylinux x86_64` | `pip` (mesmas versões travadas) |
| cage + Chromium (Wayland) | disponíveis no Debian 13 amd64; vídeo Intel HD 500 pelo driver `i915` do kernel | nenhuma |
| `dtoverlay=disable-bt`, `config.txt` | não existem no PC | `setup.sh` agora só aplica no Pi |
| Pacotes de GPIO no venv (gpiozero, lgpio, spidev…) | vieram do sistema do Pi, não são usados | não instalar |
| Dongle RTL8821CU | driver `rtw88_8821cu` no kernel do Debian 13 | levar o dongle; testar |
| Bluetooth interno do mini PC | provavelmente Intel; o código escolhe adaptador por fabricante | testar qual fica com a fita e qual com o PartyLight |
| Botão "Reiniciar Pi" | reinicia o servidor (comando genérico) | manter; o texto pode mudar depois, fora da migração |

Conclusão: **nenhum bloqueio**. As adaptações são do instalador e do Bluetooth.

## 3. Decisões

1. **Debian 13 amd64 sem ambiente de área de trabalho** (instalar só "servidor SSH" e "utilitários padrão"), com a tela no `cage` + Chromium como hoje.
   *Por que não XFCE:* o Pi não usa área de trabalho; o quiosque em `cage` já é o comportamento aprovado. XFCE traria protetor de tela, suspensão e sessão gráfica concorrendo com o quiosque pelo HDMI, sem benefício. Se você quiser XFCE para uso próprio depois, dá para instalar sem afetar o GameHub.
2. **Mesmo nome (`gamehub`) e mesmo IP (192.168.3.107)** no final, por reserva de DHCP no roteador → Guition, celular, TV e PC continuam sem reconfigurar; **sem regravar a Guition**.
3. **Testes sem duas instâncias ao mesmo tempo:** o Bluetooth da fita só aceita um cliente, e a Tuya tem cota e soma energia por amostras. Os testes com aparelhos reais acontecem numa **janela em que o serviço do Pi fica parado** (o Pi continua intacto; voltar = religar o serviço). Antes disso, o mini PC sobe com IP temporário só para instalar e conferir telas.
4. O Pi **não é formatado**; o cartão fica guardado como contingência.

## 4. Backup

Scripts em `pi/manutencao/`:
- `backup-gamehub.sh`: no servidor, `sudo bash backup-gamehub.sh /pasta` → `.tar.gz` + `.sha256` com dados (SQLite pela API de backup, consistente com o serviço rodando), código, serviços, sudoers, módulos/udev, inventário e `MANIFESTO.txt` (SHA-256 de cada arquivo).
- `verificar-backup.py`: no PC, confere pacote, manifesto, `integrity_check` dos bancos e leitura dos JSON, sem mostrar conteúdo.
- `restaurar-gamehub.sh`: no servidor novo, guarda os dados atuais, restaura, confere bancos e deixa o serviço parado.

**Backup de 03/12/2026 10:05** (Pi em produção): `C:\Users\gabri\Documents\GameHub-backups\2026-12-03-pi\gamehub-backup-gamehub-20261203-100520.tar.gz` (3,4 MB, 179 arquivos). Verificação: SHA-256 confere, 179/179 arquivos, `history.db` íntegro com as mesmas contagens do Pi, 9 JSON válidos. **Contém segredos — não enviar ao Git.**

Pendentes: imagem completa do cartão microSD (seção 6, passo B0) e restauração real no mini PC (fase de testes).
Guition: código no Git; o firmware instalado e o de retorno ficam nas partições `app1`/`app0` do próprio painel, que a migração não toca.

## 5. Plano por etapas

| Etapa | O quê | Quem | Risco ao Pi |
|---|---|---|---|
| A | Auditoria, compatibilidade, scripts de backup | Claude | nenhum (feito) |
| B0 | Imagem completa do cartão do Pi (10–20 min fora do ar) | dono + Claude | parada curta |
| B | Pendrive e instalação do Debian no mini PC | dono, guiado | nenhum |
| C | SSH por chave, atualizações, sem suspensão, religar após falta de energia | Claude (+ BIOS pelo dono) | nenhum |
| D | `setup.sh` + restauração do backup no mini PC, serviço **parado** | Claude | nenhum |
| E | Tela HDMI no mini PC, com o mini PC em IP temporário e serviço só de leitura | Claude + dono | nenhum |
| F | Janela de teste: para o Pi, move os dongles, liga o mini PC, matriz de testes | Claude + dono | parada controlada, volta em 1 min |
| G | Troca definitiva: backup final, sincroniza, Pi desligado, mini PC assume nome e IP | Claude + dono | reversível |
| H | Monitoramento 48 h e documentação final | Claude | — |

## 6. Instalação do mini PC (etapa B)

O que é preciso: pendrive de **8 GB ou mais** (será apagado), teclado USB, monitor/TV por HDMI, cabo de rede.

1. **Baixar o Debian 13** (site oficial): https://www.debian.org/download → botão de download do `debian-13.x.x-amd64-netinst.iso`.
2. **Gravar no pendrive** com o **Rufus** (https://rufus.ie, programa oficial): abrir, escolher o pendrive em "Dispositivo", clicar em "SELECIONAR" e escolher o `.iso`, "Esquema de partição: GPT", "Sistema de destino: UEFI", clicar em "INICIAR" e aceitar o modo "Imagem ISO". ⚠️ Apaga o pendrive.
3. **Entrar na BIOS/UEFI** do mini PC: ligar e apertar repetidamente **Esc** ou **Del**. Lá (caminhos do guia do AstLinux; confirmar na tela):
   - **Chipset → Auto Power On Configuration → Power On** (liga sozinho quando a energia volta).
   - **Chipset → South Bridge → OS Selection → Intel Linux** (botão de desligar funciona no Linux).
   - Ordem de inicialização: pendrive primeiro (ou usar **F7/F11** para menu de boot).
   - Secure Boot pode ficar ligado (o Debian é compatível).
4. **Instalador do Debian** ("Install", não "Graphical install" — tanto faz):
   - Idioma Português (Brasil), local Brasil, teclado Português brasileiro.
   - Nome da máquina: **`gamehub-n150`** (temporário; vira `gamehub` na troca). Domínio: vazio.
   - Senha de root: **deixar em branco** (assim o usuário criado ganha `sudo`).
   - Nome completo: GameHub · usuário: **`gamehub`** · senha: uma senha sua, anotada em local seguro (não me envie).
   - Disco: "Assistido – usar o disco inteiro" → escolha o **SSD** (aparece como `sda` ou `nvme0n1`, com o tamanho do SSD). **Não** escolha o eMMC de 64 GB (`mmcblk0`, tem o Windows de fábrica) nem o pendrive → "todos os arquivos em uma partição" → confirmar. ⚠️ Apaga o SSD escolhido.
   - Espelho: Brasil, `deb.debian.org`.
   - **Seleção de software:** desmarque "ambiente de área de trabalho Debian" e "GNOME"; marque **somente "servidor SSH" e "utilitários de sistema padrão"**.
   - GRUB no disco principal (o NVMe).
5. Reiniciar, tirar o pendrive, entrar com `gamehub` e a senha, e rodar `ip -br addr`: me informe o IP que aparecer em `enp…` (ex.: 192.168.3.x).
6. No PC Windows, o Claude manda a chave SSH; daí em diante a instalação segue por acesso remoto.

## 7. Procedimento de reversão

- Antes da troca: nada a reverter (o Pi segue em produção).
- Durante a janela de teste: `sudo systemctl stop gamehub gamehub-kiosk` no mini PC, dongles de volta no Pi, `sudo systemctl start gamehub gamehub-kiosk` no Pi.
- Depois da troca: desligar o mini PC (ou parar o serviço), religar o Pi; o IP volta a ser dele pela reserva (trocar a reserva de volta no roteador para o MAC do Pi `b8:27:eb…`). Para não perder dados novos: rodar `backup-gamehub.sh` no mini PC e `restaurar-gamehub.sh` no Pi antes de ligar o serviço.

## 8. Matriz de testes

Será preenchida nas etapas E–G (Aprovado / Reprovado / Pendente / Não aplicável, com evidência).

## 9. Estado

- 03/12: auditoria concluída; backup feito e verificado; `setup.sh` portátil (instala pacotes do Debian, aplica o ajuste de Bluetooth só no Pi, desativa suspensão); scripts de backup/restauração. **Próximo:** imagem do cartão (B0) e instalação do Debian no mini PC (B).
