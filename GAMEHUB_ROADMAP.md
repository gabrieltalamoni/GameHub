# GameHub — roteiro da expansão

Plano aprovado pelo dono em 13/12/2026, em fases incrementais, sem
DisplayMagician e sem Home Assistant como dependência, preservando
visual, navegação e funcionalidades existentes. Cada fase: checkpoint
antes, compilação e testes ao fim, sem avançar com falha crítica e sem
remover funcionalidade sem autorização. Detalhes e licenças em
`GAMEHUB_INTEGRATIONS.md`; memória em `GAMEHUB_MEMORY_REPORT.md`;
histórico em `GAMEHUB_CHANGELOG.md`.

## Fase 1 — energia estimada, luz adaptativa, OTA pelo navegador ✅

- Energia estimada separada da medida (conceito Powercalc), perfis
  "a calibrar", site (Consumo) e faixa somente leitura na Casa do
  Persona.
- Luz adaptativa (conceito Adaptive Lighting) **desligada e em
  observação por padrão**; site (Luzes) e estado na Guition.
- OTA da Guition pelo navegador só com token (decisão do dono, sem
  confirmação física neste caminho; código da tela como retorno).
- Servidor publicado no Pi em 13/12/2026 com backup datado; firmware
  compilado e pronto para OTA com código da tela (instalação e
  confirmação física pendentes do dono).

Pendências que ficam do dono: calibrar os perfis de potência, decidir
ligar a luz adaptativa (primeiro em observação), instalar o firmware
da Fase 1 e confirmar na placa, ligar a exigência global de token
quando o indicador estiver estável.

## Fase 2 — PS5 e cartão de console

- Estado/comando do PS5 inspirado no PS5-MQTT (mensageria local, sem
  nuvem nova), reaproveitando o acompanhamento de jobs existente.
- Cartão de console inspirado no Console Card: estado, jogo atual e
  ações grandes de toque no Persona e no site, sem comprimir a
  lateral.
- Confirmar licença dos projetos de referência antes de qualquer
  reuso; reimplementação própria, como na Fase 1.

## Fase 3 — ambilight e efeitos RGB

- Ambilight inspirado no Hyperion.ng: captura de tela do PC → cor
  média/zonas nas fitas, com limite de ritmo para não saturar BLE/Pi.
- Efeitos inspirados no OpenRGB Effects Plugin: efeitos por zonas no
  servidor, selecionáveis e reversíveis, sem travar a fila de luzes.
- Medir custo no Pi (subtensão até a fonte nova) antes de ligar
  qualquer laço contínuo.

## Fase 4 — câmeras com eventos (Frigate)

- Eventos de detecção local inspirados no Frigate sobre o quadro 2×2
  atual (canais 1, 5, 7 e 8), sem vídeo contínuo e mantendo a última
  imagem válida em falha.
- Avaliar onde roda a detecção (Pi × mini PC) com números reais de
  CPU/memória; nada de nuvem.

## Fase 5 — otimização geral e regressão

- Otimização de memória/tempo de quadro da Guition e do servidor com
  as medições de `GAMEHUB_MEMORY_REPORT.md`.
- Regressão completa: suíte do Pi, testes de host do firmware,
  regressão visual do simulador e compilação ESP32, tudo verde antes
  de declarar a expansão concluída.

## Fora do plano

- DisplayMagician (decisão do dono).
- Home Assistant como dependência.
- Exigência global de token e luz adaptativa ativa: só por decisão
  explícita do dono, fora do ritmo das fases.
