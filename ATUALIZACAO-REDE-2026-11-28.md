# GameHub — AX53 e EX511 EasyMesh

Primeira etapa instalada em 28/11/2026. O AX53 é o roteador principal; o EX511 participa como ponto EasyMesh.

## Acesso e cadastro

No site do GameHub, abra Rede → Conectar roteador. O IP identificado do AX53 é 192.168.3.1. Use a senha local de administração do AX53, que pode ser diferente da senha do Wi-Fi e da conta TP-Link.

A senha é salva no config.json privado do Pi. `network_password` pertence a `SECRET_FIELDS`; a API geral de configuração informa apenas se está salva. A API da rede não devolve senha nem dados de sessão. O cadastro passa por `/api/network/config`, sem disparar atualização Tuya.

O protocolo SG foi identificado por consultas públicas, sem senha nem tentativa de login. A biblioteca `tplinkrouterc6u` 5.43.0 identifica passivamente o cliente e faz uma única tentativa de autenticação. O coletor usa somente consultas de estado, firmware, malha e logout.

## Informações disponíveis

- Lista de aparelhos ativos, nome, IP, MAC, tipo de conexão e ponto mesh associado, quando informados pelo AX53.
- Nós da malha, função principal/satélite e estado.
- Uso de processador e memória, quando o firmware fornece.
- Download/upload por cliente em Mbps; os campos do roteador são bytes por segundo, conforme a conversão no componente público da própria interface do AX53.
- Tráfego acumulado informado por aparelho, em bytes. O período e eventuais reinicializações desse contador dependem do roteador; não corresponde automaticamente ao consumo do dia ou mês.

Valores ausentes aparecem como Indisponível, preservando a diferença entre ausência e zero. Não há histórico diário estimado a partir das taxas instantâneas nesta etapa.

## Atualização e falhas

O Pi consulta o roteador a cada minuto. As consultas do site leem apenas o cache do Pi. A sessão termina com logout depois de cada coleta. A interface TP-Link aceita uma sessão de administração por vez; a coleta pode disputar essa sessão com o painel manual. Desconectar na configuração da Rede remove a senha salva e interrompe a coleta.

Falha na autenticação pausa novas tentativas, inclusive após reiniciar o serviço. Para tentar novamente, confira a senha e toque em Conectar. Falha de leitura preserva a última lista, marcada como anterior/indisponível. Respostas e exceções privadas da biblioteca não são publicadas no painel nem nos logs do GameHub.

## Implantação e validação

- Servidor: `network_monitor.py`, rotas `/api/network` e `/api/network/config`, campos privados no `store.py` e laço em segundo plano.
- Site: aba Rede e `static/network.js`, conferida em 390 e 1280 pixels com dados simulados.
- Dependências fixadas em `pi/requirements-network.txt`; instalação no ambiente isolado existente. Não foi necessário atualizar o requests do sistema.
- 11 testes novos de configuração, proteção da senha, cache, falhas, dispositivos inativos e concorrência. Regressão completa no Pi: 155 testes passaram.
- Backup antes da instalação: `/var/backups/gamehub-before-rede-20261128-160803.tgz`.
- Backup antes dos campos de download/upload: `/var/backups/gamehub-before-rede-rates-20261128-161019.tgz`.

**Pendente:** o dono cadastrar a senha local no GameHub para verificar a lista real, o EX511 e os contadores fornecidos pelo seu firmware. Ainda não há tela dedicada dessa integração na Guition nem no aplicativo Windows; a primeira etapa está no site, acessível também pelo navegador do PC.

Nenhuma configuração de Wi-Fi, mesh, DHCP ou firmware foi alterada. A economia Tuya foi preservada.
