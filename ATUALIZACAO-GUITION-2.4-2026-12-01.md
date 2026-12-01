# Guition 2.4 — tela cheia 1280×800

Data: 01/12/2026
Base: `92ef489cf93f78e8edc0db873b62eb1b0d4fe89f` (master, "Confirma integracao da Guition 2.3 ao master")
Branch: `codex/guition-v2.4-92ef489`
Pacote de referência: `GameHub-Guition-2.4-Tela-Cheia-Codex.zip`, conferido por `VERIFICAR_PACOTE.py` (14 arquivos, SHA-256 OK).

## Estado

Candidato compilado, **não gravado**. Nenhuma escrita na Guition, nenhuma OTA disparada, nenhuma partição alterada.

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
| Compilação | `arduino-cli compile` FQBN `esp32p4:prev3,PSRAM,16M,app3M_fat9M_16MB` | 2.730.002 bytes (86%), RAM 50.288 (15%) |
| Layout estático | `python firmware/tests/check_layout_2_4.py` | OK: 26 retângulos e 4 âncoras, sem sobreposição |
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

## O que não foi verificado

- Nada foi gravado nem executado na Guition física.
- Toque real, calibração do GSL3680 e cor/contraste do painel não foram observados.
- As fontes nativas não são DejaVu Sans Bold; o peso é aproximado por traço duplo e precisa de captura física para ajuste.
- O `app0`/`app1` não foram lidos nesta sessão; o mapa de partições vem do registro de 30/11.

## Backup e retorno

`C:\Users\gabri\Documents\GameHub-backups\guition-2.4-20261201`, com `SHA256SUMS.txt` conferido e `MANIFESTO.md` descrevendo o retorno à 2.3.

## Próximo passo

Aprovar a aparência nas prévias e então, com autorização separada, gravar o candidato e conferir `/api/status` no painel.

## Artefato

- `build-2.4/Painel.ino.bin` — 2.730.272 bytes, SHA-256 `d9569324103e53c7a27725a6086fb0c13b2f338a9fb553d4d8553dd57228b2cc`.
- Commit local `e908aa0` na branch `codex/guition-v2.4-92ef489`. `master` segue em `92ef489`; nada foi enviado ao `origin`.
