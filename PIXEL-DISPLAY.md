# GameHub Pixel Display

A central em **Servidor → GameHub Pixel Display** configura o letreiro iPixel Color RGB de 64 × 16. Cadastre o endereço BLE e o adaptador do servidor, feche o aplicativo iPixel Color e use **Ligar**. No Windows, o cartão GameHub Pixel Display permite ligar, desligar, enviar uma mensagem com animação e voltar ao automático. O botão Configurar automações abre as mesmas regras do servidor.

## Automações

O contexto acompanha cenas de luz, cenas de equipamentos e modos de exibição. Os avisos usam eventos dos caches locais de jogos, conquistas, consoles, TV, PC e casa inteligente. A primeira amostra estabelece o estado inicial. O limiar de temperatura começa em 32 °C e rearma um grau abaixo dele.

Escolha um disparador, mensagem (até 80 caracteres, com {evento} e {valor}), GIF, cor, brilho, prioridade, duração e horário. Horários iguais permitem o dia inteiro. Um intervalo pode cruzar meia-noite. O disparador Agendamento executa diariamente no horário inicial e começa desativado. Cada uma das sete animações originais tem 64 × 16 pixels. O servidor compõe a transição e a mensagem sobre a animação e envia o GIF para a memória temporária do letreiro.

A fila admite até 12 avisos, ordenados por prioridade e ordem de chegada. Eventos iguais são suprimidos por 120 segundos. O tempo de exibição começa após o envio. Um aviso interrompido por outro mais prioritário retoma o tempo restante. Ao terminar, a regra pode restaurar o conteúdo anterior ou retomar o contexto automático. Desligar no GameHub limpa a fila e persiste a escolha, inclusive após reinício. Apenas Ligar no GameHub volta a habilitar a saída.

## Operação e retorno

A API local usa GET e POST em /api/pixel-display. As ações são device, power, auto, manual, rule e threshold. As configurações ficam em pixel-display.json no diretório de dados privado do servidor. O site atualiza o estado sem reconstruir formulários em edição.

Instale pi/requirements-pixel.txt no ambiente do serviço com pip install --no-deps -r requirements-pixel.txt, conservando Bleak e Pillow do servidor. A saída usa um único consumidor, adia novos envios enquanto o JBL informa atividade, limita cada tentativa a 40 segundos e espaça novas tentativas até cinco minutos. Somente uma mudança de conteúdo ou de energia inicia uma transmissão. A alimentação do Pi já registrou subtensão; evite ligar a alimentação do letreiro à USB do Pi. O estado de envio relata a conclusão pelo transporte. A comprovação de cor, brilho e movimento exige observação física.

Para reverter no Pi, restaure app.py, shutdown_all.py e static/index.html do backup anterior à publicação e reinicie o serviço gamehub. Os módulos adicionais ficam inativos. No Windows, feche o GameHub e restaure a cópia do executável anterior. No repositório, use git revert no commit da integração para preservar o histórico.

Protocolo e referências: [pypixelcolor](https://github.com/lucagoc/pypixelcolor), [ha-ipixel-color](https://github.com/cagcoach/ha-ipixel-color) e [ha-ble-led-pixel-display](https://github.com/sphings79/ha-ble-led-pixel-display).

Em **Modos de tela cheia**, escolha Relógio 24 h, Aurora boreal, Órbita ou Pista neon. O relógio usa a hora local do Pi e avança no controlador. Desligar escurece os 1.024 pixels com um quadro preto e mantém o rádio disponível para Ligar. Mensagens longas são paginadas para reduzir o volume transmitido. O símbolo de conexão pode aparecer durante os envios.

Para alternar os sete panoramas, escolha o intervalo e o brilho em **Modo Ambiente → Ativar rotação**. Cada GIF anima localmente entre as trocas. A tela pode mostrar um aviso temporário e retomar a rotação conforme a regra. Para sair, escolha um panorama fixo ou Retomar automático. Um comando Desligar continua valendo até Ligar.

Em **Meus GIFs**, envie um GIF de até 4 MB. O Pi preserva a proporção, centraliza a animação em 64 × 16 e reduz cores e quadros quando necessário para o Bluetooth. Marque **Incluir no modo Ambiente** para adicioná-la à sequência. Toque na prévia para selecionar a exibição fixa. Os GIFs ficam no diretório privado de dados, em pixel-gifs/. Reenviar o mesmo conteúdo atualiza sua inclusão na rotação.
