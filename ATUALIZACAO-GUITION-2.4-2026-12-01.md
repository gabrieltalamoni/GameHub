# Guition 2.4 — tela cheia 1280×800

Data: 01/12/2026
Base: `92ef489cf93f78e8edc0db873b62eb1b0d4fe89f` (master, "Confirma integracao da Guition 2.3 ao master")
Branch: `codex/guition-v2.4-92ef489`
Pacote de referência: `GameHub-Guition-2.4-Tela-Cheia-Codex.zip`, conferido por `VERIFICAR_PACOTE.py` (14 arquivos, SHA-256 OK).

## Estado

**Instalado e conferido em 01/12/2026.** Build `2026-12-01-guition-v2.4` em `app0`, ativo, com `app1` preservando a 2.3. Gravação por cabo em COM9 (ESP32-P4, MAC `80:f1:b2:d3:5d:97`), hash verificado pelo esptool em todas as gravações. `/api/status` confirma o build e a tela real foi capturada em 1280×800.

Backend implantado no Pi em 01/12/2026: `app.py`, `energy_history.py` e `temperature_history.py` em `/opt/gamehub`, serviço `gamehub` ativo, `/api/panel` publicando `home_charts`. Backup anterior em `/var/backups/gamehub-before-guition-v24-api-20261201-174618.tgz`.

Branch `codex/guition-v2.4-92ef489` enviada ao `origin` no commit `1ebf760`.

## Instalação

- `otadata` foi apagado e reescrito para selecionar `app0`; o slot 1 do `otadata` seleciona `app0` neste painel.
- Rollback testado de verdade: `slot0 seq=6` bootou a 2.3; `slot1 seq=7` voltou à 2.4. Ambos conferidos em `/api/status`.
- Persistência conferida em três reinícios seguidos com o build 2.4.
- O firmware regrava `otadata` como `slot0 seq=1` após o boot e continua iniciando a 2.4.

## O que mudou

### Geometria da tela

`06-base-geometria-1280x800.patch` aplicado limpo sobre a base:

- `Panel_JD9365.hpp`: `JD9365_UI_INSET` 40 → 0.
- `board_hal.h` / `board_hal.cpp`: `PANEL_W`/`PANEL_H` em retrato 800×1280.
- `Painel.ino`: `W`/`H` derivados do painel, com `static_assert(W == 1280 && H == 800 && JD9365_UI_INSET == 0)`.

### Home nova

`PanelHomeV2.h` reescrito para o `04-layout.json`:

- Cabeçalho em `G2_TOP = 76`, cinco abas (Início, Casa, Equipamentos, Câmeras, Histórico), indicador do Pi, relógio e engrenagem.
- 14 cartões nas coordenadas exatas da referência: dois sensores, clima, consumo, janelas, portões, movimento, três luzes, PC, TV, PS5, Xbox.
- 7 atalhos inferiores: Setup, Filme, Noite, Apagar, Telas do PC, Cenas, Desligar tudo.
- Sliders com alvo próprio, separado do toque que liga/desliga o cartão.
- Minigráficos de 24 h que só ligam pontos vizinhos com amostra real; lacuna não é interpolada.
- Estados sem leitura mostram `--`, `Sem leitura` ou `Sem série`, nunca zero inventado.
- Portões e janelas são somente leitura: o cartão navega para Casa e não emite comando.
- Desligar tudo exige dois toques e `confirmed`.

### Páginas internas

`PanelScreens.h` e os dois gráficos de histórico reflowados para 800 px de altura (relógio, câmeras, manutenção, histórico de temperatura e de consumo).

### Backend (aditivo, sem quebrar contrato)

- `temperature_history.intraday()`: 48 baldes de 30 min, média das amostras reais, balde vazio nulo.
- `energy_history`: tabela `energy_intraday` com retenção de 7 dias e `intraday()`; não altera os totais diários.
- `app.py`: campo `home_charts` em `/api/panel`, cache de 60 s, sem consulta nova à nuvem.
- Campos antigos preservados; painel 2.3 continua funcionando contra o Pi novo.

## Verificação executada

| Verificação | Comando | Resultado |
|---|---|---|
| Compilação | `arduino-cli compile` FQBN `esp32p4:prev3,PSRAM,16M,app3M_fat9M_16MB` | 2.730.052 bytes (86%), RAM 50.288 (15%) |
| Layout estático | `python firmware/tests/check_layout_2_4.py` | OK: 26 retângulos e 4 âncoras, sem sobreposição |
| Conteúdo desenhado | `python firmware/tests/check_content_2_4.py` | OK: nenhum texto colide com forma ou texto nas 7 páginas |
| Teste de host | `test_panel_home_v2.exe` | OK: 30 alvos sem sobreposição, comandos simulados |
| Backend | `test_home_charts.py` (8), `test_panel_api.py` (7), `test_energy_history.py` (9) | OK |
| Suíte do Pi | `python -m unittest discover -s pi/tests` | 184 testes, 10 erros pré-existentes (`ps5_remoteplay` ausente na base) |
| Prévias | `python firmware/tests/preview_home_v2.py` | 4 páginas 1280×800 renderizadas |

As prévias executam as funções reais do header e rasterizam com os bitmaps das fontes LovyanGFX. **Não são capturas físicas.**

## Defeitos encontrados e corrigidos nas prévias

- PS5/Xbox com coordenada errada (622 em vez de 634/942).
- Relógio truncado em `14:...`.
- `Sem histórico` sobrepondo a umidade nos cartões de temperatura.
- `1 janela abe...`, `2 portões fechad...`, `Esca...` truncados.
- `Hoje` sobre a linha divisória do cartão de consumo.
- Subtítulo do cartão "Sensores e segurança" truncado.

## Defeitos encontrados na captura física e corrigidos

- `Sem série` centralizado na borda esquerda do minigráfico, sobrepondo o número da temperatura e o `W` do consumo.
- `Estado desco...` truncado no cartão do PS5.
- `1 janela abertalJanela 3`: nome do estado e detalhe colidiam no cartão de 81 px.
- **Círculos dos ícones em verde-limão.** As cores literais `0x2A2F3A` foram escritas sem o sufixo `u`; o LovyanGFX converte `int32_t` como RGB565 (`convert_rgb565`) e `uint32_t` como RGB888 (`convert_rgb888`), então o valor era truncado para `0x2F3A` e saía verde. Corrigido para `0x2A2F3Au`; o pixel medido passou de `(40,236,32)` para `(40,44,56)`.
- **Slider não correspondia à porcentagem.** O preenchimento usava `constrain(w*val/100, h, w)`, com mínimo igual à altura, então 12% desenhava cerca de 33%. Agora o raio encolhe junto e 12%, 42% e 92% batem com a barra.
- **`302 W` colidia com `Sem série`** no cartão de consumo; o número passou a ser limitado a 104 px.

`check_layout_2_4.py` agora falha se qualquer cor de seis dígitos aparecer sem o sufixo `u`, para o defeito de cor não voltar.

## Sobreposições de conteúdo (corrigidas em 01/12, segunda passagem)

A verificação anterior olhava apenas alvos de toque, então não via texto sobre forma. `check_content_2_4.py` passou a calcular a caixa real de cada texto com as métricas das fontes e a comparar com as formas desenhadas, em 7 páginas. Regra: forma que contém o texto é recipiente; só a interseção parcial é colisão.

Colisões encontradas e corrigidas:

- **Círculo do termômetro invadindo o número** nos dois cartões de temperatura (`27,4` e `25,6` contra `fillcircle` de 44 px e o bulbo de 16 px). O número desceu de `y+52` para `y+62` e passou de 46 para 42 px.
- **`--` colidindo com `Sem leitura`** no estado sem dados; a umidade desceu de `y+112` para `y+118`.
- **`-- ...` colidindo com `Agora`** no cartão de consumo; `Agora` desceu de `y+124` para `y+132`.
- **`CPU ·· GPU` truncado** quando não há telemetria; agora mostra `Sem telemetria`, e com telemetria mostra `CPU 95° · GPU 52°`.

## Páginas internas conferidas

`capture_pages.py` troca de aba por `/aba?n=N` e lê o framebuffer. As 12 páginas internas foram capturadas em 1280×800: Casa, Luzes, LEDs, PC, TV, Consoles, Desligar, Histórico, Painel, Câmeras, menu Casa e menu Equipamentos. Todas reflowadas sem corte de conteúdo; a folha de contato fica em `firmware/tests/paginas-2.4/` (fora do Git).

## O que não foi verificado

- Toque real e calibração do GSL3680 não foram exercitados; a troca de aba foi feita por HTTP, não pelo dedo. O que foi verificado é a geometria de acerto: 53 alvos (30 na Home, 11 no menu Casa, 12 no menu Equipamentos) dentro de 1280×800 e sem sobreposição, e o mapeamento `ty = ry - JD9365_UI_INSET` coerente com o inset 0.
- Cor e contraste do painel não foram medidos; a captura vem do framebuffer, não de foto.
- As fontes nativas não são DejaVu Sans Bold; o peso é aproximado por traço duplo.
- A curva de consumo do dia ainda mostra `Sem série`: a tabela `energy_intraday` começou a registrar em 01/12 e precisa de amostras ao longo do dia. As temperaturas já têm 46 de 48 pontos.

## Backup e retorno

`C:\Users\gabri\Documents\GameHub-backups\guition-2.4-20261201`, com `SHA256SUMS.txt` conferido e `MANIFESTO.md` descrevendo o retorno à 2.3.

## Próximo passo

Exercitar o toque real nas páginas internas e revisar o peso das fontes com foto do painel.

## Artefato

- `build-2.4/Painel.ino.bin` — 2.730.176 bytes, gravado em `app0` e verificado pelo esptool.
- Branch `codex/guition-v2.4-92ef489` no commit `1ebf760`, enviada ao `origin`. `master` segue em `92ef489`.
- Captura real: `Guition-2.4-real-1280x800.png` no backup externo.
