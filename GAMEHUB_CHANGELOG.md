# GameHub — changelog da expansão

Registro das fases da expansão (ver `GAMEHUB_ROADMAP.md`). O histórico
anterior e o estado corrente continuam em `CONTINUIDADE.md`.

## Fase 1 — 13/12/2026

### Servidor e site (publicado no Pi)

- `energy_estimate.py`: energia estimada por perfis de potência,
  separada da medida das tomadas; `GET/POST /api/energy/estimate`,
  bloco `energy_estimate` no `/api/panel`, aba Consumo no site.
  Perfis padrão genéricos, marcados "a calibrar".
- `adaptive_lights.py`: luz adaptativa por curva do dia, **desligada
  e em observação por padrão**; `GET/POST /api/lights/adaptive`,
  bloco `adaptive_lights` no `/api/panel`, controles na aba Luzes.
  Comando manual e cenas Jogar/Filme/Noite pausam.
- `guition_ota.py`: OTA da Guition pelo navegador só com token
  (sempre exigido neste caminho), `GET/POST /api/system/guition-ota`,
  envio na aba Servidor; segredo fora do Git/log/API, endereço por
  config privado ou IP aprendido da placa.
- Publicação: só os 12 arquivos alterados desde `ba8ca88`, com backup
  datado `/opt/gamehub-backup-fase1-20261213-2219`; Bluetooth v2.7,
  site Persona e Football Hub (Champions + Palmeiras) preservados e
  conferidos após um único reinício. `guition_host` provisionado no
  config privado (0600). Adaptativo ficou desligado/observação e a
  exigência global de token continua desligada.

### Firmware Guition (compilado, aguardando OTA com código da tela)

- `POST /ota/token`: `.bin` cru com `X-GameHub-Token`,
  `X-Firmware-MD5` e `X-Firmware-Size`; token compilado de
  `PanelSecrets.h` (fora do Git), comparação em tempo constante,
  recuo por falhas, um job por vez, tamanho/magic/chip/MD5
  conferidos, partição inativa, JSON `{ok,message}` antes de
  reiniciar, log sem token. Sem confirmação física neste caminho
  (decisão do dono); janela com código da tela mantida como retorno.
- `X-GameHub-Panel: guition` nas consultas ao Pi (o servidor aprende
  o IP da placa), sem mudar eventos/comandos/token existente.
- Faixa somente leitura na página Casa do Persona: energia estimada
  (rotulada) e estado da luz adaptativa, a partir dos blocos do
  `/api/panel`; sem bloco, "sem leitura". Lateral, faixa Tuya,
  Futebol e contorno inclinado intactos.
- Testes de host novos: `test_panel_ota_token.cpp` (38 checagens) e
  `test_panel_phase1.cpp` (7 checagens); regressão visual com 47
  imagens (só `persona-casa` regravada, pela faixa nova).
- Compilação ESP32-P4 (FQBN do projeto, token provisionado):
  2.616.780 bytes (83%) da partição de 3 MiB e 81.184 bytes (24%) de RAM global. Binário fora do Git em
  `build-guition-fase1/Painel.ino.bin` (SHA-256 `c1c59841726489445fa471b7268a50ac0cc86dc8677d24a22a90c64de205d04f`).
  **Não instalado**: falta o código OTA da tela e a confirmação
  física do dono.

### Documentos

- Novos: `GAMEHUB_INTEGRATIONS.md`, `GAMEHUB_MEMORY_REPORT.md`,
  `GAMEHUB_CHANGELOG.md`, `GAMEHUB_ROADMAP.md`; `CONTINUIDADE.md`
  atualizado com a Fase 1.
