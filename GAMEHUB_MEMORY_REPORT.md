# GameHub — relatório de memória

Números **medidos**, com data e fonte. O que não foi medido está dito
como falta, com o método para medir — nenhum número inventado.

## Firmware Guition (ESP32-P4, partição de 3 MiB)

Compilação da Fase 1 (13/12/2026, arduino-cli 1.6.0, core
esp32:esp32 3.3.12, ArduinoJson 7.4.3, M5GFX 0.3.1, FQBN do projeto
em `CONTINUIDADE.md` §7, token provisionado fora do Git):

- Flash: 2.616.780 bytes (83%) de 3.145.728 bytes da partição app de 3 MiB; sobram 528.948 bytes.
- RAM global: 81.184 bytes (24%) de 327.680 bytes; sobram 246.496 bytes para variáveis locais.
- Binário: `build-guition-fase1/Painel.ino.bin`, 2.617.056 bytes,
  SHA-256 `c1c59841726489445fa471b7268a50ac0cc86dc8677d24a22a90c64de205d04f` (fora do Git).

Referência anterior (Persona Neutro + Football, 13/12/2026):
2.608.932 bytes (82%) de flash e 81.008 bytes (24%) de RAM global.
A Fase 1 no firmware é pequena de propósito: endpoint OTA em fluxo
(sem guardar o `.bin` na RAM; blocos de 1.436 bytes do WebServer),
lógica pura sem alocação e uma faixa somente leitura na Casa.

### Heap/PSRAM em execução (medido em 13/12/2026, firmware anterior)

Fonte: `/api/status` da Guition coletado no checkpoint da Fase 1
(20:35 -03, firmware Persona Neutro/Football em execução, sem
segredos no registro):

- heap livre: 305.988 bytes; mínimo na janela: 258.864 bytes;
  maior bloco livre mínimo: 124.916 bytes.
- PSRAM livre: 19.530.056 bytes; mínimo: 19.494.212 bytes;
  maior bloco: 19.398.644 bytes.
- Quadro: render médio 175 ms, máximo na janela 383 ms; present
  médio 41 ms. Arte 2.6 carregada (6 arquivos, 2.400 KiB).

### Falta honesta: heap/PSRAM por tela

**Não medido.** O status expõe heap/PSRAM do instante e mínimos da
janela, mas ninguém coletou uma amostra por aba (Início, Casa, Luzes,
Jogos/Futebol, Câmeras, Configurações, descanso). Método para medir,
sem instalar nada: com o dono navegando (ou pelo comando serial
`aba N` no USB), coletar `GET /api/status` em cada tela após alguns
segundos parado e registrar `health.heap_free`, `psram_free`,
`render_ms` e a aba; repetir com Persona vermelho e neutro. Fazer
isso na confirmação física da Fase 1 e atualizar esta seção — até lá,
qualquer número por tela seria invenção.

## Servidor Pi

Medido em 13/12/2026 à noite, durante a publicação da Fase 1
(somente leitura, carga leve por causa da subtensão):

- RAM: 905 MiB no total; ~643 MiB usados e ~261 MiB disponíveis no
  momento da coleta (checkpoint, 20:35: 697 MiB usados, 207 MiB
  disponíveis). O serviço `gamehub` é um processo Python/Flask; os
  laços novos da Fase 1 (estimativa e adaptativo) são de 5 em
  5 minutos e não guardam histórico em RAM além dos acumulados em
  arquivo.
- Temperatura: 62–66 °C nas coletas do dia.
- **Subtensão ativa**: `throttled=0x50005` (tensão baixa agora e
  desde o boot) em todas as coletas de 13/12/2026. Fonte nova
  aguardada; até lá, evitar carga pesada e laços contínuos novos
  (vale para as Fases 3–4).
- Disco: 57 GiB, 4,7 GiB usados (9%) no checkpoint.
- `/opt/gamehub` inteiro tem ~1,5 MiB; backup datado da Fase 1
  incluído sem custo relevante.

Falta: RSS do processo `gamehub` isolado e por módulo (não coletado;
método: `systemctl status gamehub` / `ps -o rss= -p <MainPID>` numa
janela calma, antes/depois de cada fase).
