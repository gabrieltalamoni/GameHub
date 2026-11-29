# GameHub — OTA, relógio com clima e snapshots Intelbras

Instalado em 29/11/2026. Fontes principais em `C:\Users\gabri\Desktop\novo gamehub`.

## Guition: atualização pela rede

Na aba Painel da Guition, toque em Ativar atualização OTA. A tela mostra um código temporário e o endereço `http://192.168.3.108/ota`. Abra esse endereço no navegador, informe o código e envie o arquivo de aplicativo `Painel.ino.bin` (não usar imagens merged, bootloader ou ZIP).

A autorização dura cinco minutos e pode ser fechada no painel. Somente o painel ou o cabo USB abre a janela; não há rota de rede para ativá-la. O código não é devolvido pelos endpoints de status. Cinco códigos incorretos fecham a janela.

O envio valida tamanho, cabeçalho ESP32-P4 e integridade pelo mecanismo de atualização do ESP32. A partição nova só é ativada após o arquivo completo ser recebido e verificado. A atualização substitui o aplicativo, preservando a NVS com Wi-Fi, Pi, brilho e revisão da tela. Os demais equipamentos não são reiniciados.

A primeira instalação usou o USB. Depois, foi executado um envio OTA real da versão `2026-11-29-ota-relogio-cameras-r2`. Ela iniciou em `app1`, com a configuração de rede preservada e a janela OTA fechada. Também foram verificados a recusa sem autorização e a recusa de firmware destinado a outro chip.

O firmware final ocupa 85% da partição de 3 MiB. A tabela existente já possui app0 e app1; não houve reparticionamento. Para próximas atualizações, preferir OTA. Após uma atualização, app1 pode ser a partição ativa: não presumir que escrever somente em 0x10000 pelo USB atualiza a versão em execução.

## Relógio após 15 minutos

O antigo escurecimento foi substituído por um relógio com horário grande, data e clima. Entra após 15 minutos sem toque. O primeiro toque retorna à aba anterior e não aciona o botão que estava por baixo.

Painel → Ver relógio com clima permite conferir o visual imediatamente. O horário usa o relógio sincronizado da Guition/Pi; o clima vem do cache existente do Pi, com indicação de indisponibilidade quando está vencido. O relógio não cria consultas adicionais à Tuya nem à previsão.

O visual foi conferido por captura da tela física. A configuração de 15 minutos e a lógica que consome o primeiro toque estão implementadas; ainda falta confirmação física do dono do ciclo completo de espera e retorno por toque.

## Câmeras / DVR

Foi localizado `MHDX` em `192.168.3.25`. A rota `GET /cgi-bin/snapshot.cgi?channel=1` respondeu 401 com autenticação Digest, sem tentativa de senha.

No site, abra Câmeras → Conectar DVR. Cadastre o usuário e a senha do DVR, confira a porta HTTP (padrão 80) e selecione os canais separados por vírgula. A senha é guardada no config.json privado do Pi e pertence a SECRET_FIELDS; não volta para as APIs nem para a Guition.

O site mostra uma captura do canal selecionado e atualiza a cada cinco segundos enquanto a aba está visível. A Guition ganhou uma aba Câmeras, com seleção de canal e atualização a cada dez segundos enquanto aberta. Não se trata de transmissão de vídeo contínua.

O Pi compartilha um cache de cinco segundos entre os clientes, reduz o JPEG para até 960×540 e mantém as imagens somente em memória. Permite apenas IPs locais e canais configurados, usa Digest e não segue redirecionamentos. Falha de autenticação pausa novas tentativas até novo cadastro; alterar as credenciais descarta capturas da configuração anterior.

**Pendente:** o dono cadastrar as credenciais e os canais no GameHub para validar a imagem real. Não foi alterada nenhuma configuração do DVR. A integração não envia comandos de movimento ou gravação.

## Verificação e recuperação

- 10 testes novos do módulo de câmera; regressão completa do servidor: 165 testes passaram no Pi.
- Interface web conferida em celular e desktop, com imagens simuladas, incluindo troca de canal e proteção da senha.
- Relógio conferido na Guition por captura e OTA conferida por envio/reinício reais.
- Backup do Pi: `/var/backups/gamehub-before-camera-20261129-090509.tgz`.
- Firmware anterior e fontes anteriores preservados na pasta de trabalho do Codex.
- Em caso de falha no futuro, não apagar NVS nem gravar uma tabela de partições diferente. A recuperação via USB deve considerar qual aplicativo está ativo.
