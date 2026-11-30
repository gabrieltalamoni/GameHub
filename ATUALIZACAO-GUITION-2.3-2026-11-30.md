# Guition 2.3 — implementada, instalada e conferida

Pedido do dono em 30/11/2026: implementar o pacote e usar a imagem aprovada como alvo, preservando fontes/binário/branch de retorno. Na preparação não houve gravação. Depois da revisão, o dono autorizou explicitamente a instalação e informou que o painel estava conectado por USB. A API foi instalada no Pi e a Guition foi atualizada em seguida, preservando a versão anterior.

## Origem e proteção anterior

- Base local e base do pacote: `31ff84028f894be9694d0fcf3486335a52db78fd`.
- ZIP `GameHub-Guition-2.3-Codex.zip`: SHA-256 `a2f89e7eebda0c11c73717b900b2ee88e05583bb0e0ba07e4a7f5b15d62c376d`.
- ZIP de backup anexado: SHA-256 `49094cab4d1e58a655ba80f098d669af275059656abfbd4f085f2a47e997be9b`. CRC e os 118 arquivos comparados byte a byte com os blobs do Git: idênticos.
- Branch de segurança local e remota: `backup/guition-pre-v2.3-31ff84028f89`, apontando para a base. Trabalho em `codex/guition-v2.3-31ff84028f89`; master preservado.
- Backup criado **antes** da aplicação pelo `aplicar_layout.py`, fora do projeto: `C:/Users/gabri/Documents/Codex/2026-11-09/files-mentioned-by-the-user-gamehub/outputs/guition-2.3/backups/pre-guition-v2.3-31ff84028f89-20261130-151959-464960/`. Contém ZIP de fontes, manifesto e `Painel-anterior.bin`.
- Binário anterior original, preservado da OTA já realizada, **não recompilado**: build `2026-11-29-cameras-quadro-30s`, 2.693.344 bytes, SHA-256 `8ce78941c638e4dd0cf6d61bce2f1abc0c8349f2a0139b41ba1658c93d31c6d0`. Igual ao artefato original de compilação usado na instalação anterior.
- API da Guition confirmou build anterior, 11 abas, partição `app0` e OTA inativa. Registro sanitizado em `outputs/guition-2.3/Guition-anterior-status.json` no workspace externo.
- A leitura `/tela.bmp?s=1` não terminou no prazo, sem reiniciar o painel. Capturas anteriores obtidas pelo diagnóstico serial, com DTR/RTS desligados: `Guition-anterior-real-serial.bmp` (320×180) e **`Guition-anterior-real-serial-1280x720.bmp` (1280×720, íntegra)**, também em PNG e copiadas ao backup externo. A leitura integral exigiu prazo maior por causa da transferência a 115200 baud; a resposta foi lida até `===FIM===`, sem reset. A captura física de 29/11 do mesmo build foi preservada adicionalmente; nenhuma dessas imagens é da 2.3.

## Implementação

Modo de verificação do script e `git apply --check` passaram; script aplicado apenas com árvore limpa e pré-imagens corretas. Patch original mantido fora do Git para consulta. Adaptações:

- Início=11, Casa=12 e Equipamentos=13, mantendo os índices antigos para diagnóstico. Cinco abas principais e engrenagem; Jogos não aparece e seu índice legado mostra Início. Leituras de jogos/capas não são carregadas pela Guition.
- Os cinco cartões conservam os retângulos da referência: (18,94,407,254), (437,94,330,254), (779,94,483,254), (18,362,610,340), (640,362,622,340). Navegação e alvos seguem a distribuição aprovada em 1280×720.
- Fontes LovyanGFX existentes, com escalas horizontal/vertical e sobreposição de traços para aproximar o peso da referência; números e graus continuam vetores/bitmaps nativos. Sem fontes externas no firmware, novas imagens ou sprites.
- Sensores confirmados no registro da API local `/api/temperatures`: **Cima fora** (`eb606b8989e5d3ddc2oe3u`) e **Sala de jogos** (`eb3b16681c19b099a9jtzm`). Seleção por identidade, independente da ordem; fallback apenas pelo nome exato confirmado quando não há ID. Não usar Quarto fictício ou temperatura da internet como sensor.
- Pequeno acréscimo compatível no Pi: `home_status: {ok, at}` em `/api/panel`, sem consulta adicional. O firmware exige leitura Tuya com até dez minutos para temperatura, umidade, potência e estados de abertura. API antiga sem esse campo resulta em “sem leitura”, portanto **publicar também esse acréscimo no Pi na liberação da 2.3**. Esse acréscimo foi instalado e validado no serviço de produção antes do firmware.
- Temperatura e umidade ausentes não viram zero; leituras offline não viram fechado. Potência soma apenas tomadas online com amostra recente; o consumo acumulado do dia sinaliza parcial quando há falta de dados. Previsão mínima/máxima só para o dia local correto.
- TV: revisão da integração existente confirmou retorno do pacote do aplicativo, sem observador de HDMI específico. A TV estava desconectada na API; não foi acionada. `tv.active_input` permanece opcional e não foi inventado. “Entrada de TV” resulta em “Entrada não informada”; aplicativo observado pode ser exibido. Estado de energia nulo também é desconhecido. Potência e extremos ausentes são marcados sem leitura, inclusive nos detalhes; o nome de um aplicativo HDMI não é inferido como entrada ativa. PC sem app conectado não é chamado de desligado.
- Preservados: RGB/brilho/Tuya nos detalhes, cenas, PC/TV/consoles, monitores físicos com reversão, câmeras 2×2 em 30 s, último quadro válido, manutenção/OTA com janela local e relógio após 15 minutos. Segurança continua somente leitura e RF cancelado permanece excluído.

## Validação concluída antes de instalar

- Compilação Arduino ESP32-P4 3.3.12, opções/bibliotecas originais: **2.723.282 bytes, 86% de 3.145.728**; globais 50.192 bytes, 15% da RAM estática. Nenhuma mudança de particionamento, NVS ou calibração.
- Teste C++17 do pacote adaptado aos sensores reais e às validações de frescor: 25 alvos de toque dentro da tela, sem sobreposição, navegação, TV, fechamento desconhecido, bloqueio sem conexão e dois toques com expiração de cinco segundos. Executado com g++ 14.2 no Pi em pasta temporária, sem serviços/dispositivos reais no teste.
- Seis testes do contrato da API passaram, incluindo estado inicial sem coleta e falha da Tuya com Pi conectado. Backend não mudou fora desse campo; nenhuma consulta adicional à nuvem foi introduzida.
- Quatro prévias simuladas executam as funções reais de `PanelHomeV2.h`; o rasterizador lê os bitmaps das fontes instaladas LovyanGFX e aproxima RGB565. Início com fixture, Início sem leituras e menus Casa/Equipamentos conferidos. São **simulações**, não capturas da Guition. Dados ilustrativos não foram adicionados ao firmware.
- Roteiro de geração e artefatos estão no workspace externo: `work/guition_native_preview.py` e `outputs/guition-2.3/`. A rasterização aproxima o arredondamento do LovyanGFX; aparência física e precisão final de fontes exigem captura após autorização.

## Instalação concluída após autorização

- Autorização explícita recebida após a revisão automática pedir confirmação. A indicação do dono sobre USB foi incorporada à instalação. O bloqueio anterior não foi contornado.
- API instalada com seis testes de contrato aprovados; backup: `/var/backups/gamehub-before-guition-v23-api-20261130-170740.tgz`. Credenciais e canais 1/5/7/8 preservados; nenhum reinício do sistema operacional do Pi.
- As tentativas OTA por Windows e pela rede do Pi encerraram a conexão sem confirmar gravação. O build e a partição anteriores foram conferidos antes da alternativa pelo cabo; não repetir envio às cegas.
- Instalação por USB COM9, ESP32-P4 revisão 1.3, MAC 80:f1:b2:d3:5d:97. Ferramentas oficiais Espressif v5.5.2 (`otatool.py`, `parttool.py`) usando o esptool Arduino 5.3.1. Referência: https://docs.espressif.com/projects/esp-idf/en/v5.3/esp32p4/api-reference/system/ota.html .
- Mapa real conferido: `app0` 0x10000/0x300000, `app1` 0x310000/0x300000, `otadata` 0xe000/0x2000. Somente app1 e o seletor OTA foram escritos. Não houve coleta ou alteração de NVS, bootloader, senhas ou calibração.
- App1 foi lida de volta e o trecho do candidato conferiu por SHA-256: `c080a312845b32e7e9e96b8c17ee54e28ca21f8d2a01a268534249335a4f3d78` (2.723.552 bytes de arquivo). Metadados OTA anteriores preservados fora do Git. Em seguida app1 foi selecionada com a ferramenta oficial.
- API confirmou build **`2026-11-30-guition-v2.3`**, partição **`app1`**, cinco áreas principais, Início=11 e janela OTA fechada. App0 mantém a versão anterior.

## Validação física após instalar

- Capturas BMP reais de **1280×720** obtidas por HTTP a partir do Pi, em cerca de 3–7 segundos cada. Esta via foi mais estável que a transferência direta pelo Windows e que o diagnóstico serial lento.
- Início, Casa e Equipamentos conferidos visualmente. A primeira sequência sofreu interferência de navegação; foi refeita sem toques e os arquivos finais correspondem às páginas solicitadas.
- Os cinco retângulos foram medidos na borda da captura RGB565 e ficaram dentro de ±2 pixels do layout. Dados reais diferem dos exemplos da referência. Fontes nativas e cores RGB565 foram mantidas; rótulos longos usam reticências para respeitar o limite dos cartões.
- Também conferidos por navegação: Histórico com os registros locais de 15 dias, sete presets físicos dos monitores e quadro de câmeras 2×2. Nenhuma combinação de monitores nem comando de luz, console, TV, tomada ou portão foi executado pelos testes.
- Tuya permanece com a cota esgotada e as consultas pausadas. Sensores/potência/segurança sem amostra recente aparecem como sem leitura. O clima estava indisponível na API e aparece como tal; nenhuma previsão fictícia foi preenchida. O histórico anterior continua acessível.
- Navegação terminou em Início. Toque físico, decurso integral de 15 minutos até o relógio e ações reais dos aparelhos não são declarados como testados nesta atualização; seus fluxos foram preservados e a lógica de comandos foi verificada nos mocks.

Artefatos externos: `outputs/guition-2.3/Instalacao-2.3-confirmada.json`, `Firmware-2.3-manifesto.json`, `Validacao-real-2.3.json`, `Comparacao-referencia-real.png` e imagens em `real/`. Capturas privadas, binários, leitura de verificação e backups ficam **fora do Git**.

## Retorno

App0 original, binário anterior e branch local/remota de segurança continuam preservados. Para retorno autorizado, confirmar a partição atual e selecionar app0 com a ferramenta oficial; a cópia original também permite regravação assistida. Não apagar NVS nem reinstalar bootloader/particionamento. Não usar reset --hard ou force push.

O pedido anterior de Casa inteligente tem rascunhos em `work/smart-home` no workspace externo, não instalados nem misturados nesta branch. A implementação dessas automações continua pendente.
