# Câmeras em quadro com atualização a cada 30 segundos

O site e a Guition mostram juntos os quatro canais selecionados: **1, 5, 7 e 8**, numa grade 2×2. Esta atualização substitui os intervalos de 5/10 segundos descritos na nota anterior de OTA, relógio e câmeras.

## Funcionamento

- Um único ciclo no Pi, compartilhado entre os clientes, começa no máximo a cada 30 segundos enquanto a tela de câmeras está aberta. As capturas são buscadas em sequência para evitar sobreposição no DVR e publicadas juntas ao final do lote. Os horários individuais aparecem sobre cada imagem.
- A API `/api/camera/mosaic.jpg` entrega um JPEG 960×540. Enquanto o próximo lote é preparado, continua servindo o quadro anterior. As consultas de acompanhamento a cada dois segundos leem o cache e não iniciam quatro novas capturas.
- Uma falha conserva a última foto válida do canal, com horário e indicação de imagem anterior; sem captura anterior, aparece um espaço identificado. A imagem atual não desaparece durante uma oscilação de rede.
- O formulário permite até quatro canais. Usuário e senha existentes foram preservados; a senha permanece privada no Pi e não é retornada ao navegador.

## Canal 7

O dono confirmou imagem normal no aplicativo/monitor do DVR. Os canais 1, 5 e 8 responderam ao snapshot HTTP; o canal 7 expirou também na tentativa HTTP alternativa.

Foi acrescentada captura de um quadro do substream RTSP local, com PyAV **14.2.0**. O canal que necessita dessa alternativa é lembrado em memória, evitando repetir o timeout HTTP em todo ciclo. A captura aguarda um quadro-chave sem indicação de corrupção, com prazo e limite de quadros, e fecha a conexão imediatamente. Não há vídeo contínuo nem credenciais em argumentos de processo ou logs. A autenticação HTTP recusada continua pausando a coleta.

Dependência registrada em `pi/requirements-camera.txt` e instalada pelo `pi/setup.sh` no ambiente `/opt/gamehub-venv`, usando wheel binária e `--no-user`. O PyAV foi confirmado nesse ambiente. A tentativa inicial por apt encontrou um estado de dpkg interrompido, anterior a esta alteração; não foi executada recuperação do sistema ou reinício do Pi.

## Guition e implantação

- Firmware **`2026-11-29-cameras-quadro-30s`**, compilação ESP32-P4 com 2.693.076 bytes (85% da partição).
- Instalado por OTA: passou de `app1` para `app0`, nova versão confirmada pela API e janela OTA encerrada. Não foram alteradas partições, credenciais ou calibração do monitor do Pi.
- Quadro exibido em 992×558 no painel, preservando a proporção das imagens. Relógio, demais abas e autorização local de OTA foram mantidos.
- Backups anteriores do servidor: `/var/backups/gamehub-before-camera-grid-20261129-094050.tgz` e `/var/backups/gamehub-before-camera-keyframe-20261129-094733.tgz`.

## Verificação

- 18 testes de câmera: ciclo compartilhado, publicação conjunta, retenção de imagem anterior, troca de configuração, API, alternativa RTSP, recusa de autenticação, descarte de quadro incompleto e prazo de leitura.
- Suíte completa no Pi: **173 testes passaram** após o ajuste de quadro-chave.
- Interface testada com relógio simulado, recuperação de falha e layouts de 390/1280 pixels; formulário não dispara capturas durante a edição.
- Site real recebeu o quadro com quatro canais e não apresentou erros JavaScript; senha continua vazia no formulário.
- Dois ciclos reais com os quatro canais responderam com sucesso, intervalo medido de 30,3 segundos; a verificação foi repetida após o ajuste de quadro-chave com o mesmo resultado. A captura da Guition mostrou o canal 7 completo. Os arquivos com imagens da casa ficam apenas no workspace, fora do Git.

As consultas e os limites da Tuya não foram alterados.
