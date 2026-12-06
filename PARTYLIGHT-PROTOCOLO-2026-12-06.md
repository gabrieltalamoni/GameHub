# JBL PartyLight Stick — integração BLE, 06/12/2026

## Escopo e evidência

Testes de bancada pelo proprietário em duas das quatro barras, firmware 0.6.1, com nRF Connect/Android e captura HCI do JBL ONE. A versão anterior já funcionava via GATT no Pi com CSR 4.0. A atualização abaixo precisa de validação física no Pi; os testes Python usam simuladores ou bytes capturados. Não há alteração de firmware, pareamento, reset ou comando OTA.

As duas barras aceitaram conexões simultâneas e reproduziram cor, efeitos, brilho e botões físicos entre si. Na segunda barra, a leitura AA31 confirmou tanto a cor rosa #FF00C3 enviada à primeira quanto a transição de brilho 60% (3C) para 20% (14). A sincronização permanece com PartyStage fora do grupo (4A=0000), associação a PartyBox (47=0000) e Auracast desativado. Não anunciar controle individual como funcional. A investigação foi pausada por solicitação do proprietário.

## Conexão e identificação

- Serviço GATT: 65786365-6c70-6f69-6e74-2e636f6d0000.
- Escrita: mesmo UUID com final 0002; READ/NOTIFY: final 0001. Ativar notificações (CCCD 2902), sem necessidade de bond nos testes.
- Escrita sem resposta ATT (0x52), como capturado no JBL ONE. Esperar ACK proprietário correspondente; ACK não garante mudança visual.
- Quadro: AA, opcode, comprimento de payload (1 byte), payload. SET contém byte inicial 00 seguido de TLVs (tag, tamanho, valor); resposta de consulta contém status 00 seguido de TLVs.
- Anúncio observado: Legacy, nome JBL PartyLight Stick, fabricante 0x0ECB, primeiros bytes 09 21 (PID 2109), UUID anunciado FDDF. Os endereços BLE mudam quando reiniciados; nunca fixar MAC. Bytes 9–11 do manufacturer data são um candidato a identificação estável, não uma identidade garantida. A identidade de produto pode ser confirmada pelo serial em AA11/AA12.
- Descobrir dispositivos quando precisar conectar ou ao solicitar busca. Uma conexão por vez para o grupo, priorizando ID opcional e sinal, com fallback para outra barra. Ligar a partir do estado apagado e apagar percorrem todas as barras descobertas, sequencialmente. Espera inicial 2,5 s, reutilização por 180 s, fila de comandos, releitura de estado e nova busca após falha. Não abre conexão a cada consulta HTTP.
- Não é necessário Bluetooth Extended Advertising para o controle GATT já demonstrado. UGREEN CM748 (BARROT VID 33FA PID 0010) no Windows declarou BLE sim, Extended Advertising não; não selecionado automaticamente. Manter a exclusão automática do Realtek 0bda (conflito com fita/rede). O Pi 3B apresentou throttled=0x50005: tensão baixa e throttling atuais e históricos. Resolver alimentação em etapa separada; não adicionar dongle ou reiniciar como teste automático.

## Mapa de comandos (hex)

| Função | Quadro de exemplo | Situação |
|---|---|---|
| Consultar produto | AA 11 00 | resposta AA12 (serial 40, versão 41, grupo 4A) |
| Consultar iluminação | AA 31 00 | resposta AA32 |
| Congelar | AA 33 04 00 31 01 0D | observado fisicamente |
| RGB turquesa | AA 33 09 00 32 03 00 FF D0 36 01 01 | RGB arbitrário; cor confirmada |
| Brilho 20% | AA 33 04 00 45 01 14 | ambas as barras; estado lido |
| Velocidade 51% | AA 33 04 00 46 01 33 | campo mapeado na captura e consulta |
| Luz traseira | AA 33 04 00 49 01 01 | campo mapeado, 00/01 |
| Detecção de som desligada | AA 13 04 00 45 01 00 | configuração do dispositivo; 00/01 |
| Auracast desligado | AA 13 04 00 3C 01 00 | configuração do dispositivo; não desativa sincronização entre sticks |
| ACK de SET | AA 00 02 33 00 | último byte 00 = aceite; validar opcode |
| PartyStage sair | AA AB 03 01 01 04 | grupo 4A=0000; não resolve controle individual |
| PartyStage start | AA AB 06 01 01 01 02 01 01 | ACK, sem alteração visível |
| Dance mode | AA 13 04 00 46 01 00 | ACK, efeito não confirmado; NÃO exposto |
| Liga/desliga 99 | | rejeitado anteriormente; apagar visualmente com freeze e preto, não desligamento elétrico |

Tag 47 (dois bytes) é associação a caixa de som, não um seletor de barra; não escrever. O byte 00/01 inicial do payload SET não separa as barras (parser do firmware pula o byte). Tag 36 é usado no quadro de cor personalizada; não exposto isoladamente.

### Efeitos anunciados (tag 4A de AA32)
08 Aleatório; 18 Falha; 16 Gravidade; 17 Relâmpago; 02 Neon; 09 Repetição; 0A Salto; 0B Ajuste; 0C Mudança; 0D Congelar; 19 Fogueira; 1A Universo; 1B Vagalume; 10 Mar; 11 Aurora; 12 Florada; 1F Cerveja; 20 Tempestade; 21 Flutuar; 22 Céu. Lista anunciada pelo aparelho e nomes mapeados no app; nem todos foram individualmente acionados. Aliases antigos preservados (club → neon, custom → random); cenas continuam funcionando com IDs suportados.

## Investigação de sincronização (não integrada)

Firmware OTA oficial 0.6.1, PID 2109:
https://appstorage.onecloud.harman.com/jbl_one/ota/2109/ota_config.json
MD5 anunciado e conferido: 049451f6a77a5918476ff0b1d3e78503. Bin PartyLight_Stick_OTA_V0.6.1.bin, LZMA a partir de 0x1000, imagem decodificada de 2.375.680 bytes, Airoha AB1562E, SDK AB1562E_SDK_V3.3.1.partylight_1. Análise estática identificou APP_PaData_Fill_Light_Effect, app_state_pa_pattern_fire_handler, SYNC_DATA e PA_DEMO. Duas rotinas PA chamam um manipulador de iluminação comum. Trata-se de indício de sincronização interna, não confirmação de que o transporte seja PA padrão. O log HCI de varredura estendida (1M/Coded) registrou anúncios Legacy, sem anúncios periódicos/estendidos das barras; logs do host não são captura RF completa. Não há método confirmado para interromper a replicação nem motivo para usar firmware modificado. Não publicar binários, APK, logs HCI, serial ou endereços reais.

## Uso no GameHub

No site, aba Luzes: cartão JBL PartyLight · Grupo. Switch visual, cor personalizada/presets, brilho nativo, 20 efeitos, velocidade, luz traseira, detecção sonora e Auracast, botão de busca e consulta sem alteração de cor. O resultado da última consulta e identificação referem-se à barra consultada, não confirmam individualmente todas as quatro. Valores de configuração mapeados serão validados no Pi antes de assumir funcionamento físico; flags indicam último valor conhecido ou solicitado.

API POST /api/lights:
- {"dev":"partylight","on":true,"color":[0,255,208],"bri":20,"pattern":"freeze"}
- {"dev":"partylight","speed":51}
- {"dev":"partylight","rear":true,"sound":false,"auracast":false}
- {"dev":"partylight","refresh":true}

Configuração raiz opcional de /var/lib/gamehub/config.json: partylight (true/false), partylight_adapter (hciN ou vazio para automático), partylight_preferred_id (seis dígitos hex ou vazio), partylight_ids (lista opcional de IDs autorizados) e partylight_expected_count (quantidade esperada, 0 = sem mínimo). Não editar credenciais/instalação existente. Guition mantém campos anteriores de /api/panel, sem novo firmware; opções adicionais ficam no site/API. Cenas e apagar tudo integram o grupo.

Validação: testes de quadros, parser, identificação, ACK/timeout, fila/conexão e API com simulação; sintaxe Python e JavaScript. Validar fisicamente em uma barra, depois duas e quatro, quando o proprietário voltar aos testes. Não fazer ajustes adicionais no hardware nesta rodada.

## Correção de apagar o grupo (revisão 2)

Relato físico do proprietário: ao mandar apagar no GameHub anterior, só a principal apagava. Logo, o estado preto não deve ser tratado como alteração propagada. No novo driver, desligar visualmente significa descobrir as barras, abrir e liberar uma sessão GATT por aparelho, enviar freeze + RGB preto + luz traseira desligada e consultar AA31. A frente e a traseira permanecem apagadas sem cortar energia. Ao acender novamente, a operação também percorre as barras, para não depender da propagação a unidades que estavam apagadas. A última operação de energia publica resultados por dispositivo, total aceito e ausências esperadas. Se uma barra falhar, as outras são atendidas; a API não declara o grupo apagado quando a operação falha parcialmente. ACK sem leitura é distinguido da confirmação de estado. Não pressupor que as quatro foram alcançadas quando apenas duas anunciaram. A validação física desta correção está pendente.

Para instalar, use o pacote de atualização e o instalador local no Pi. O instalador verifica se o patch aplica à base original ou à revisão anterior; se houver divergência, não sobrescreve arquivos. Efetua backup, valida sintaxe/testes, reinicia somente o serviço gamehub e restaura os arquivos se a verificação HTTP falhar.

## Revisão 3 — GameHub + Guition

O Pi foi atualizado com sucesso em 06/12/2026, após normalizar as quebras CRLF nas cópias temporárias do instalador (os quatro arquivos originais correspondiam à base GitHub). 26 testes do driver/API de iluminação e 8 do contrato de painel passaram diretamente no Raspberry Pi. Serviço e API HTTP respondendo. Backup da instalação anterior: /opt/gamehub-backup-partylight-v3-20261206-014844. A validação física das quatro barras, especialmente apagamento e reacendimento individual sequencial, continua pendente.

O endpoint /api/panel mantém os campos anteriores e acrescenta lights.partylight.controls_version=2, speed, rear, sound, auracast, verified, detected, power_total, power_ok e power_missing. A versão 2.6.16 continua compatível. Código de interface 2.6.17 preparado em firmware/Painel/Model.h e Painel.ino: botão Mais controles dentro de Iluminação, 20 efeitos, três canais RGB com aplicação explícita, brilho, velocidade, opções e resultado de grupo. Não muda a Home, o número de abas nem outros controles. Testes simulados C++ confirmaram comandos JSON e áreas de toque em 1206/1280 px. Compilação real ESP32-P4, renderização física e OTA pendentes; não declarar como instaladas.

Não publicar dados de capturas Bluetooth, arquivos APK/firmware proprietários, números de série, MACs, chaves ou configurações privadas. Ver PARTYLIGHT-HANDOFF-2026-12-06.md para a transferência técnica.
