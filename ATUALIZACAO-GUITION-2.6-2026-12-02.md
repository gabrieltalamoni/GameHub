# Guition 2.6 — "Sala de jogos" com arte no microSD

Data: 02/12/2026
Base: `8150b15839d319ae264281a6440c35883a99a850` (master, PR #1, Guition 2.5)
Backup da base: branch local `backup/guition-2.5-8150b15`
Branch de trabalho: `guition-v2.6-8150b15` (local, não enviada)
Pacote de especificação: `GameHub26.zip` (LEIA-ME, prompt, layout-2.6.json, referência aprovada)

## Estado

**Instalada em 02/12/2026, com autorização do dono.** O firmware compila
(2.309.008 bytes, MD5 `3cf56342411d9ca7491ea03c13e13bf5`, 73% da partição de 3 MB;
a 2.5 usava ~91%).

- OTA pela janela da tela: a 2.6 roda em `app1`; a 2.5 ficou em `app0` como retorno.
- microSD (2 GB, FAT32, estava vazio): copiada só a pasta `gamehub/assets/2.6/`, sem
  formatar; os 6 arquivos conferidos por SHA-256 após a cópia (manifesto `dfa30eb6…`).
- `/api/status` após religar: `assets_ok` true, "Arte 2.6 carregada · 6 arquivos · 2400 KiB",
  `assets_ms` 1684, `room_compose_ms` 102, `frame_map` 1, `page_map` 0, `render_ms` 250–282,
  PSRAM livre ~19 MB.
- Captura real (`tela.bmp`): Home com a arte do cartão, luz da Mesa PC composta, rótulos,
  janelas, equipamentos e cenas sem textos cortados; Equipamentos também conferido.
- Ainda falta confirmação física do dono: toques, páginas antigas e efeito das luzes ao vivo.

## O que mudou

| Arquivo | Conteúdo |
|---|---|
| `firmware/Painel/PanelHome26.h` | Menu lateral, cabeçalho, sala com rótulos e janelas, iluminação, equipamentos, faixa inferior, cenas, menus Casa/Equipamentos, descanso 2.6 e estado dos recursos. |
| `firmware/Painel/PanelGfx26.h` | Composição direta no quadro (texto A4, ícones A8, formas suavizadas, transparência real). Mapeamento do buffer descoberto por autoteste; sem reconhecimento usa readPixel/drawPixel. |
| `firmware/Painel/PanelAssets26.h` | Carregador do cartão: manifesto, lista fechada de arquivos, caminhos seguros, duplicatas, formato, dimensões, tamanho exato, SHA-256 próprio; cache PSRAM; composição das luzes só quando o estado muda. |
| `firmware/Painel/assets/GH26Fonts.h`, `GH26Icons.h` | Roboto (SIL OFL 1.1) em 16–46 px e relógio de 190 px; ícones próprios. Gerados por `firmware/tools/gerar_recursos_26.py`. |
| `firmware/Painel/Painel.ino` | Modo 2.6 com retorno à 2.5; páginas antigas desenhadas num sprite de 1206×800 à direita do menu; `text()` usa o atlas Roboto (as fontes japonesas, ~1 MB, saíram do binário); paleta grafite nas páginas antigas; cartão lido antes do Wi-Fi; `/api/status` com `ui`, `assets_*`, `render_ms`, PSRAM. |
| `firmware/tools/gerar_sala_26.py` | Arte limpa da sala (vista de cima) e camadas A8: mesa PC, consoles, teto, TV e monitores. |
| `firmware/tools/preparar_assets.py` | Conversor do pacote (PNG → RGB565 LE / A8 + manifesto SHA-256), com seus testes. |
| `firmware/tests/preview-2.6.cpp`, `preview_2_6.py` | Simulador de host com o código real e os testes. |

### Decisões

- **Cartão só no início, antes do Wi-Fi.** O rádio ESP-Hosted usa o mesmo controlador SDMMC; montar/desmontar depois poderia derrubar o Wi-Fi. "Reler cartão" em Configurações reinicia o painel (dois toques).
- **Sem cartão ou arquivo inválido:** sala vetorial interna; comandos, navegação e dados continuam iguais.
- **Estado desconhecido não comanda nada:** o interruptor "?" abre a página do aparelho. Desligar o PC, repousar/desligar consoles e "Desligar tudo" pedem dois toques.
- **Repouso ≠ ligado:** Xbox/PS5 em repouso mostram interruptor desligado com marcador amarelo.
- **Cores das luzes:** Mesa PC usa a cor real da fita; Consoles em branco quente e teto em branco frio (fitas de cor fixa, corrigido na 2.6.4 a pedido do dono).
- **Interface 2.5 preservada:** Configurações → "Voltar à interface 2.5" (dois toques); na 2.5, Configurações → "Usar interface 2.6". Comando serial `ui 25` / `ui 26`. Preferência `ui26` na NVS.

## Validação

| ID | Resultado | Evidência |
|---|---|---|
| B01 | PASSOU | SHA base acima, backup e branch criados |
| B02 | PASSOU | `arduino-cli compile`, 73% da partição |
| V01/V03/V06/V07 | PASSOU (simulação) | `firmware/tests/preview-2.6/*.png`: estados mistos, apagada, acesa, offline, indisponível, confirmação |
| V08 | PARCIAL | Simulados: Home, Casa, Equipamentos, Câmeras, Configurações, descanso. Casa·sensores, Iluminação, PC, TV, Histórico só no aparelho |
| T01/T02 | PASSOU (simulação) | Nenhuma área de toque fora da tela ou sobreposta nos 11 cenários; PS5 desconhecido não envia comando; Desligar tudo só no 2º toque |
| C01–C04 | PASSOU (simulação) | Cartão válido, ausente, byte trocado, `../`, duplicata, versão errada, camada truncada |
| C05 (cartão no aparelho) | PASSOU | `assets_ok` true, 1684 ms de leitura antes do Wi-Fi; sem cartão válido mostrou a sala interna |
| P01–P02 (mapa/tempo) | PASSOU | `frame_map` 1, `page_map` 0, render 250–282 ms, composição 102 ms |
| R01 (OTA com retorno) | PASSOU | 2.6 em `app1`, 2.5 em `app0` |
| C06–C07, P03–P05, R02 | NÃO EXECUTADO | Toques e retorno dependem do uso físico |

Para repetir: `python firmware/tests/preview_2_6.py` (gera o pacote em `firmware/tests/build/2.6/cartao`, fora do Git).

## Instalação (somente com autorização)

1. Conferir a partição ativa (`/api/status`, `otadata`) e capturar `http://192.168.3.108/tela.bmp?s=1` da 2.5.
2. **Cartão:** sem formatar e sem apagar nada, copiar a pasta `gamehub/assets/2.6/` de `firmware/tests/build/2.6/cartao/` para a raiz do microSD. Não tocar em `gamehub.ini`/`config.ini`.
3. **Firmware:** OTA pela tela Configurações → atualização (vai para o slot inativo; o atual fica como retorno).
4. Conferir `/api/status`: `build` `2026-12-02-guition-v2.6`, `assets_ok`, `frame_map` ≥ 0, `render_ms`, `psram_block`.

## 2.6.1 — ajustes após as capturas reais (02/12)

Capturas das 15 telas pelo `/aba` + `tela.bmp` (sem tocar nem comandar nada) mostraram:
bolinha de chuva cobrindo a mínima da previsão, texto dos portões cortado, "Arte 2.6: Arte 2.6
carregada" repetido e títulos duplicados (Histórico, Telas do PC, Cenas) sob o cabeçalho 2.6.

- Previsão: marcador de chuva ao lado do nome do dia.
- Portões: estado e "abriu às…" em linhas separadas.
- Configurações: estado da arte sem prefixo repetido.
- Na 2.6 o título dessas páginas fica só no cabeçalho (2.5 inalterada).

Instalada por OTA com autorização do dono (2.309.168 bytes, MD5 `9c6285545eaad64ac0c421807d46105d`).
Agora roda em `app0` (a 2.5 completa que estava lá foi substituída, com autorização); `app1`
guarda a 2.6 como retorno. `/api/status`: `2026-12-02-guition-v2.6.1`, `assets_ok` true,
render 278 ms. Capturas reais conferidas: Casa·sensores, Histórico, Configurações e Home.

## 2.6.2 e 2.6.3 — lentidão e toques perdidos (02/12)

Relato do dono: painel bem mais lento e toques que nem sempre funcionam. Causa: o toque
só é lido entre quadros, e cada quadro da Início levava ~240 ms (até ~430 ms quando a sala
era recomposta, o que acontecia em quase metade das atualizações por pequenas variações da fita).

- 2.6.2: preenchimentos e cantos percorrem o buffer girado na ordem da memória; Início e
  Configurações não redesenham a cada segundo sem comando em andamento; `present_ms`.
  Medido: quase sem ganho (render ~240 ms, envio à tela 42 ms).
- 2.6.3: sala guardada na ordem/troca de bytes do quadro e copiada por `memcpy` (envio
  de 19 ms); composição com tabelas e deslocamentos; assinatura das luzes em passos de 4%
  e 4 bits por canal; `room_blit_ms`. Medido no aparelho: render 178–199 ms, sem
  recomposições repetidas. Simulação: imagens iguais, salvo até 9 níveis de cor na sala acesa.

Cada OTA foi autorizada pelo dono com código da tela. 2.6.3 roda em `app0`; `app1` tem a 2.6.2.
Confirmação física do dono (02/12): os toques melhoraram com a 2.6.3.

## 2.6.4 — luzes no máximo e cores fixas (02/12)

Relato do dono: com as luzes no máximo a sala estourava e ficava quase ilegível; Consoles é
LED branco quente e teto branco frio (sem cor). A luz agora clareia as superfícies por ganho
(até ~2×) com brilho leve somado, intensidade máxima ~60%, em vez de somar cor até o branco.
Simulação com tudo a 100% (`home-acesa`): desenho legível, brilhos visíveis.
Instalada por OTA com código do dono (2.310.912 bytes, MD5 `ff1f052c0ffa6787a421aebea0248b9d`);
roda em `app1`, `app0` guarda a 2.6.3. Captura real com Mesa PC 96% e teto 83%: sala legível;
render 177 ms (≈390 ms quando a sala é recomposta, 174 ms de composição). O brilho da TV ficou
discreto com o novo cálculo.

## Retorno

- Visual: Configurações → "Voltar à interface 2.5".
- Firmware: desde a 2.6.1 o slot de retorno (`app1`) tem a 2.6; para voltar à 2.5 completa, nova OTA com o binário 2.5 (`master`). O visual 2.5 continua disponível dentro da 2.6.
- Cartão: a 2.5 ignora `gamehub/assets/2.6/`; basta deixar ou remover essa pasta.

## Limitações

- A arte é ilustração gerada por código (fiel ao enquadramento, não fotográfica).
- Mapeamento de buffer, tempos de composição/renderização e leitura do SD ainda não medidos no aparelho.
