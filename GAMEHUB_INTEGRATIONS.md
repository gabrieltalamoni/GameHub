# GameHub — integrações e referências

Expansão incremental inspirada em projetos abertos, **sem Home Assistant
como dependência** e **sem copiar código** de nenhum deles: os conceitos
foram reimplementados no servidor do Pi (`pi/gamehub/`) e no firmware da
Guition (`firmware/Painel/`), preservando visual, navegação e
funcionalidades existentes. Nada de dado fictício apresentado como real:
o que é estimado é rotulado estimado, o que não há leitura diz
"sem leitura".

## Fase 1 — energia estimada, luz adaptativa e OTA pelo navegador (13/12/2026)

### Energia estimada (`pi/gamehub/energy_estimate.py`)

Inspirado no conceito do Powercalc: estimar o consumo do que não tem
tomada medidora, a partir de perfis de potência (W) configuráveis e dos
estados que o GameHub já conhece (luzes e brilho, PC, TV, consoles,
jogando).

- **Medido e estimado nunca se somam num número só sem rótulo**: a API
  (`GET /api/energy/estimate`) entrega os blocos `measured` e
  `estimated` separados; o site (aba Consumo) e a Guition (faixa na
  página Casa do Persona) mostram cartões distintos, sempre com a
  palavra "estimada".
- Dispositivo ligado numa tomada com medição (perfil `measured_by`)
  fica fora da estimativa, para não contar duas vezes.
- Estado desconhecido/sem leitura não integra nada — nem zero inventado.
- Perfis padrão são genéricos e marcados **"a calibrar"** até o dono
  editar (site, aba Consumo). Calibração pendente: comparar com a
  tomada medidora e ajustar os W de cada perfil.
- Integração com teto de intervalo entre amostras (900 s): depois de
  uma queda do Pi, não projeta horas que ninguém observou.
- Perfis e acumulados fora do Git, em `DATA_DIR/energy-estimate.json`.
- Bloco compacto no `/api/panel` (`energy_estimate`: W agora, hoje,
  mês, sessão) para a Guition; painel antigo ignora campos novos.

### Luz adaptativa (`pi/gamehub/adaptive_lights.py`)

Inspirado no conceito do Adaptive Lighting: curva do dia (solar, com
latitude/longitude configuradas; ou horários de nascer/pôr do sol
configurados, rotulados como tal) define brilho-alvo e
temperatura-alvo das luzes do setup.

- **Padrão seguro: desligado e em observação.** Mesmo ativado em
  observação, nada é enviado — o site (aba Luzes) e a Guition mostram o
  que faria. Só com `enabled=true` **e** `observe_only=false` o laço
  comanda, e ainda assim nunca liga nem apaga luz: só ajusta
  brilho/cor de luz acesa e lida.
- Nenhum controlador atual aceita temperatura de cor de verdade:
  cob/teto são só brilho (branco fixo); WS2811/PartyLight recebem
  aproximação RGB da temperatura, identificada como aproximação.
- Comando manual e cenas Jogar/Filme/Noite pausam o adaptativo.
- Anti-oscilação: faixa morta, passo máximo e intervalo mínimo por
  luz, laço de 5 em 5 minutos — pensando no BLE e na subtensão do Pi.
- Configuração fora do Git: `DATA_DIR/adaptive-lights.json`.
  API: `GET/POST /api/lights/adaptive`; bloco `adaptive_lights` no
  `/api/panel`. Na publicação da Fase 1 ficou **desligado/observação**,
  como combinado; ligar é decisão do dono no site.

### OTA da Guition pelo navegador, só com token

Decisão do dono (13/12/2026), ciente da alternativa com confirmação
física: na aba Servidor do site escolhe-se o `.bin`, o Pi valida o
token de comando — **sempre neste caminho**, mesmo com a exigência
global de token desligada —, valida o arquivo (tamanho, imagem ESP,
MD5) e repassa à Guition. **Sem confirmação na tela da placa neste
caminho**; a janela com código temporário continua existindo como
alternativa/retorno.

- Servidor: `pi/gamehub/guition_ota.py`, rotas
  `GET/POST /api/system/guition-ota`. Segredo nunca no Git, nunca em
  log, nunca devolvido pela API (ambiente ou arquivo restrito 0600 em
  `DATA_DIR`). Sem segredo ou sem endereço, o recurso se declara
  indisponível e diz o motivo. Endereço: `GAMEHUB_GUITION_HOST`,
  `guition_host` no config privado, ou IP aprendido quando a placa
  consulta `/api/panel` com `X-GameHub-Panel: guition`.
- Firmware: `POST http://<guition>/ota/token`, corpo `.bin` cru
  (`application/octet-stream`), cabeçalhos `X-GameHub-Token`,
  `X-Firmware-MD5`, `X-Firmware-Size`. A placa:
  - token vazio (sem `PanelSecrets.h` provisionado) = endpoint
    indisponível (503), sem abrir janela;
  - comparação do token em tempo constante; recuo por falhas
    (3ª falha bloqueia 30 s, dobrando até 15 min; sucesso zera);
  - um job por vez entre os dois caminhos de OTA (409 se ocupado);
  - tamanho declarado estrito (dígitos, mínimo 1 KiB, cabe na
    partição inativa), MD5 obrigatório (32 hex, `Update.setMD5`),
    magic ESP e chip ESP32-P4 conferidos no cabeçalho da imagem;
  - grava na partição OTA inativa — a atual permanece como retorno;
  - responde JSON `{ok, message}` **antes** de reiniciar (1,2 s
    depois); log sem token; progresso na tela como no caminho do
    código.
  - Lógica pura em `firmware/Painel/PanelOtaToken.h`, testada no host
    (`firmware/tests/test_panel_ota_token.cpp`).
- A placa passou a enviar `X-GameHub-Panel: guition` nas consultas ao
  Pi (GET/POST/bytes/sonda/eventos/arte), para o servidor aprender o
  IP; eventos, comandos e o token existente não mudaram.
- Limite honesto: o transporte é HTTP na rede local (como o restante
  do GameHub). O token protege contra envio sem credencial, não
  contra quem já está na rede e captura o tráfego. Não exponha a
  Guition nem o Pi à internet.

## Referências e licenças (inspiração, sem cópia)

| Projeto | Conceito aproveitado | Licença do projeto | Fase |
|---|---|---|---|
| Powercalc (bramstroker/homeassistant-powercalc) | perfis de potência → energia estimada separada da medida | MIT | 1 (feita) |
| Adaptive Lighting (basnijholt/adaptive-lighting) | curva do dia → brilho/temperatura-alvo, pausa manual | Apache-2.0 | 1 (feita) |
| PS5-MQTT | estado/comando do PS5 por mensageria local | a confirmar na fase | 2 |
| Console Card | cartão de console com estado e ações | a confirmar na fase | 2 |
| Hyperion.ng | ambilight por captura de tela | a confirmar na fase | 3 |
| OpenRGB Effects Plugin | efeitos RGB por zonas | OpenRGB: GPL-2.0-or-later | 3 |
| Frigate | eventos de câmera com detecção local | MIT (núcleo) | 4 |

Regras mantidas em todas as fases: reimplementação própria (nenhum
código, perfil ou asset copiado), fontes gratuitas respeitando
licenças e termos, sem Home Assistant como dependência, sem remover
funcionalidade existente sem autorização do dono, checkpoint antes de
modificar e testes ao fim de cada fase sem avançar com falha crítica.
DisplayMagician ficou fora do plano por decisão do dono.

## Checkpoint e restauração

Checkpoint da Fase 1 (antes de qualquer modificação), fora do Git:
`~/workspace/gamehub/checkpoints/fase1-2026-12-13/` na VM do agente,
com manifesto `MANIFESTO-RESTAURACAO.md` (bundle da branch em
`f523fe6`, tar de `/opt/gamehub`, binários conhecidos dos slots
app0/app1, dados sem segredos e `SHA256SUMS`). Segredos e bancos
pessoais **não** estão no checkpoint de propósito; a recuperação deles
é o backup automático do próprio GameHub no Pi.

Na publicação da Fase 1 no Pi ficou também o backup datado
`/opt/gamehub-backup-fase1-20261213-2219` (código/site anteriores) e
`config.json.bak-fase1-20261213-2219` em `/var/lib/gamehub` (0600).
Restaurar o servidor: parar o serviço, guardar o `/opt/gamehub` atual
com outro nome (não apagar), copiar o backup de volta, subir o
serviço e conferir `/api/panel`. Guition: reinstalar só por OTA com
código da tela (ou, com o firmware novo já instalado, pelo navegador
com token) ou USB, com autorização do dono, preservando o slot de
retorno e conferindo a partição ativa antes.
