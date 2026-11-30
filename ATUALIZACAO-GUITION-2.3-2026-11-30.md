# Guition 2.3 — preparada, compilada e ainda não instalada

Pedido do dono em 30/11/2026: implementar o pacote e usar a imagem aprovada como alvo, preservando fontes/binário/branch de retorno. **Nenhum upload OTA/USB ou reinício foi autorizado nesta tarefa.** O Pi de produção e a Guition continuam na versão anterior.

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
- Pequeno acréscimo compatível no Pi: `home_status: {ok, at}` em `/api/panel`, sem consulta adicional. O firmware exige leitura Tuya com até dez minutos para temperatura, umidade, potência e estados de abertura. API antiga sem esse campo resulta em “sem leitura”, portanto **publicar também esse acréscimo no Pi na liberação da 2.3**. Este arquivo ainda não foi instalado no serviço de produção.
- Temperatura e umidade ausentes não viram zero; leituras offline não viram fechado. Potência soma apenas tomadas online com amostra recente; o consumo acumulado do dia sinaliza parcial quando há falta de dados. Previsão mínima/máxima só para o dia local correto.
- TV: revisão da integração existente confirmou retorno do pacote do aplicativo, sem observador de HDMI específico. A TV estava desconectada na API; não foi acionada. `tv.active_input` permanece opcional e não foi inventado. “Entrada de TV” resulta em “Entrada não informada”; aplicativo observado pode ser exibido. Estado de energia nulo também é desconhecido. Potência e extremos ausentes são marcados sem leitura, inclusive nos detalhes; o nome de um aplicativo HDMI não é inferido como entrada ativa. PC sem app conectado não é chamado de desligado.
- Preservados: RGB/brilho/Tuya nos detalhes, cenas, PC/TV/consoles, monitores físicos com reversão, câmeras 2×2 em 30 s, último quadro válido, manutenção/OTA com janela local e relógio após 15 minutos. Segurança continua somente leitura e RF cancelado permanece excluído.

## Validação concluída antes de instalar

- Compilação Arduino ESP32-P4 3.3.12, opções/bibliotecas originais: **2.723.282 bytes, 86% de 3.145.728**; globais 50.192 bytes, 15% da RAM estática. Nenhuma mudança de particionamento, NVS ou calibração.
- Teste C++17 do pacote adaptado aos sensores reais e às validações de frescor: 25 alvos de toque dentro da tela, sem sobreposição, navegação, TV, fechamento desconhecido, bloqueio sem conexão e dois toques com expiração de cinco segundos. Executado com g++ 14.2 no Pi em pasta temporária, sem serviços/dispositivos reais no teste.
- Seis testes do contrato da API passaram, incluindo estado inicial sem coleta e falha da Tuya com Pi conectado. Backend não mudou fora desse campo; nenhuma consulta adicional à nuvem foi introduzida.
- Quatro prévias simuladas executam as funções reais de `PanelHomeV2.h`; o rasterizador lê os bitmaps das fontes instaladas LovyanGFX e aproxima RGB565. Início com fixture, Início sem leituras e menus Casa/Equipamentos conferidos. São **simulações**, não capturas da Guition. Dados ilustrativos não foram adicionados ao firmware.
- Roteiro de geração e artefatos estão no workspace externo: `work/guition_native_preview.py` e `outputs/guition-2.3/`. A rasterização aproxima o arredondamento do LovyanGFX; aparência física e precisão final de fontes exigem captura após autorização.

## Liberação e retorno — pendentes de autorização

Binário candidato: `outputs/guition-2.3/GameHub-Guition-2.3-2026-11-30.bin` no workspace externo; manifesto com SHA-256 e tamanho ao lado. Não versionar builds, fotos reais da casa, backups ou dados privados.

Depois da autorização explícita: revisar o estado atual e o diff, instalar o pequeno acréscimo da API com backup, abrir a janela OTA local pelo fluxo já existente, conferir partição ativa, enviar o candidato e verificar build. Esperado, se nada mudar desde esta sessão: app0→app1, **sempre confirmar novamente**. Não expor o PIN.

A conferência final por leitura manteve o build anterior em app0, com 11 abas. Uma janela temporária OTA aberta foi observada após a retomada; nenhum envio foi feito, pois abrir a janela não substitui a autorização explícita do dono.

Somente depois de instalar: guardar captura física de Início (`/aba?n=11`, `/tela.bmp?s=1`) e menus, comparar com a referência lado a lado e ajustar se necessário. Até lá, não declarar toque/visual físico da 2.3 verificado. Para retorno, binário original acima e branch de segurança estão disponíveis; qualquer gravação também exige autorização. Não usar reset --hard nem force push.

O pedido anterior de Casa inteligente tem rascunhos em `work/smart-home` no workspace externo, não instalados nem misturados nesta branch. A implementação dessas automações continua pendente.

## Retomada de instalação em 30/11/2026

O pequeno acréscimo `home_status` da API foi instalado no Pi após seis testes de contrato e conferência de ausência de operações de energia/monitores. Backup: `/var/backups/gamehub-before-guition-v23-api-20261130-170740.tgz`. API nova conferida, canais e credenciais preservados.

O envio OTA não chegou a ser executado: a revisão automática rejeitou a autorização genérica “continue” diante da restrição anterior de instalar somente após aprovação explícita. Foi apresentada ao dono uma pergunta específica de autorização. Guition conferida ainda em `2026-11-29-cameras-quadro-30s`; nenhum firmware novo gravado. Não repetir a tentativa sem receber essa autorização.
