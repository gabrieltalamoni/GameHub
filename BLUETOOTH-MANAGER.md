# Bluetooth Manager 2.0

## Base e escopo

Branch feature/bluetooth-manager-v2, derivada da master f1b03aa em 09/12/2026. O backup Git foi criado antes das edições com git bundle create e conferido com git bundle verify. O servidor, os dados privados, a Guition e os equipamentos permanecem na versão instalada até autorização para a etapa física.

A base já tinha turnos FIFO por hciN, desconexão com rádio compartilhado, controle JBL por serial e confirmação individual, SP110E por fita, e iPixel com GIF local, upload, sete panoramas, rotação, relógio e bloqueio de energia persistente. Os módulos de protocolo continuam donos de seus clientes. O app Windows tem um cliente JBL próprio; a arbitragem do serviço Linux cobre apenas clientes dentro daquele processo. Aplicativos de celular e o agente BLE do Windows podem ocupar um periférico independentemente da fila do Pi.

## Coordenação

ble_radio.turn(adapter) continua válido. Drivers identificam dispositivo, operação e prioridade. Um Future pertence ao loop do solicitante; o coordenador acorda o próximo via call_soon_threadsafe. Nenhum lock de thread fica retido durante I/O. Busca, conexão, escrita, ACK e liberação formam a seção exclusiva. Outro controlador físico pode atender uma operação simultaneamente. O grupo JBL conserva sua transação inteira para impedir que duas cenas mudem barras diferentes para estados incompatíveis.

Prioridades em ordem de atendimento: energia, manual, normal e fundo. Dentro de cada nível vale a chegada. Cada quatro segundos de espera promovem uma operação em um nível. A fila admite 32 esperas por rádio e reserva a última vaga para energia. O prazo padrão é 60 segundos; a iPixel admite 25 segundos de fila e até 40 na transação. A SP110E tem espera de até 32 segundos e orçamento externo de 40 segundos. O grupo JBL mantém o teto externo de 180 segundos. Prazos encerram tentativas com resultado incerto e liberam o turno no finally.

Ajustes pendentes substituíveis da mesma fita/parâmetro ou dos mesmos campos JBL conservam a última intenção. Um comando de energia invalida ajustes antigos ainda em espera. Operações compostas que incluem uma ordem expressa de energia preservam a semântica original. Uma operação já iniciada chega a um ponto seguro antes de outra ocupar o rádio.

## Configuração privada

Após autorização, configurar em /var/lib/gamehub/bluetooth-manager.json, no diretório privado indicado por GAMEHUB_DATA. Essa configuração é lida no início do serviço. O GET local /api/system/bluetooth mostra os identificadores aceitos sem executar descobertas. O campo identity combina o caminho físico USB com o endereço do controlador. Um endereço ou porta que corresponda a vários rádios é recusado. Se o vínculo desaparecer, o driver comunica indisponibilidade. Com o mesmo endereço e porta ele volta a funcionar mesmo se hciN mudar.

Sem arquivo, o serviço usa Compatibilidade com um único CSR USB identificado pelo fabricante 0a12. Se houver dois CSR, informe qual usar. Exemplo (substitua o endereço de exemplo pelo controller real):

~~~json
{"mode":"compatibility","adapter":"AA:BB:CC:DD:EE:FF"}
~~~

Em Desempenho, use o mesmo campo adapter, mode igual a performance e validated igual a true somente após homologação local. Sem essa confirmação vale Compatibilidade. O serviço permite até uma conexão ociosa registrada por rádio, mais a operação ativa. Só a primeira SP110E configurada ou o JBL pode conservar a sessão. O encerramento é solicitado no loop que a criou. Três falhas consecutivas da mesma combinação dispositivo/rádio rebaixam o modo pelo restante do processo. A próxima operação drena a conexão retida antes de usar o rádio.

Após estabilizar Compatibilidade, a distribuição manual por rádio pode usar:

~~~json
{
  "mode":"multiple",
  "routes":{
    "jbl":"AA:BB:CC:DD:EE:01",
    "ipixel":"AA:BB:CC:DD:EE:01",
    "sp110e":"AA:BB:CC:DD:EE:02",
    "sp110e:ws2":"AA:BB:CC:DD:EE:02"
  }
}
~~~

Os nomes depois de sp110e: são IDs de fitas já cadastradas. Prefira rotas explícitas para hardwares de mesmo fabricante. JBL recusa Realtek, vendor 33fa e fabricante desconhecido. Nenhuma dessas configurações exige habilitar o Bluetooth interno ou mudar o boot.

## Recuperação e observabilidade

A recuperação SP110E permanece restrita ao endereço da fita e ao controlador selecionado. As barras são identificadas pelo serial antes dos comandos. A sequência de desligamento continua utilizando modo fixo, preto, brilho nativo zero e traseira apagada. A operação parcial mantém o resultado por barra; ACK, leitura do dispositivo e confirmação visual têm significados diferentes. O transporte iPixel mantém escritas de 20 bytes e hash dos GIFs importados. Os resultados incluem tamanho e duração dos GIFs enviados. A animação roda no controlador.

Após três falhas consecutivas do dispositivo, sua janela de recuperação cresce exponencialmente até 60 segundos. Se seis falhas seguidas em até um minuto atingirem mais de um dispositivo no mesmo rádio, esse rádio aguarda dez segundos. Outra operação bem-sucedida interrompe a sequência de falhas do rádio. Não há reset automático de serviço, USB ou Raspberry. Nova tentativa ocorre na próxima ação elegível do driver. O retry iPixel mantém também o recuo original do letreiro.

A seção Servidor → Bluetooth e a API mostram adaptadores, vínculos, fila, operação ativa, ocupação desde o início do processo, espera média, taxa de sucesso, erros, conexões e retentativas instrumentadas e resultados individuais JBL. Os eventos têm horário; as últimas 80 observações ficam em memória. Consultas passivas de bluetoothctl e journalctl usam argumentos fixos, timeout e cache de 30 segundos. Se a versão local de BlueZ ou as permissões de journal não permitirem a leitura, o diagnóstico pode ficar incompleto. A ausência de registros não comprova que um rádio permaneceu conectado. O indicador de alimentação usa a mesma leitura de vcgencmd da aba Servidor. O bit 0 identifica subtensão presente e o bit 16 indica ocorrência desde o boot.

### Limitações físicas

A instalação anterior registrou 0x50005, desconexões USB do CSR e falhas de comandos HCI. Já houve transferências iPixel com erro ATT e operações JBL com resultados diferentes entre barras. Uma falha ATT descreve o resultado do protocolo; uma remoção USB afeta o adaptador inteiro. A proximidade temporal permite investigar a alimentação, sem provar a causa de cada falha. A fonte nova ainda precisa ser confirmada pelo proprietário. Um celular com o app iPixel aberto também pode manter uma conexão externa.

## Comparativo simulado

Medição em pasta temporária no Raspberry, com barramento D-Bus de sistema indisponível ao teste. Doze repasses de um único rádio lógico, mantendo o primeiro ocupante por 5 ms. O cronômetro começa ao liberar o turno. Valores em milissegundos de uma execução:

| Implementação | Mediana | Máximo |
|---|---:|---:|
| f1b03aa, sondagem a cada 100 ms | 95,140 | 96,844 |
| 2.0, notificação entre loops | 2,317 | 3,829 |

Esses tempos medem o agendamento de software. Descoberta BLE, throughput GATT e estabilidade elétrica exigem o ensaio físico. Para reproduzir, exporte a versão anterior de pi/gamehub/ble_radio.py com git show f1b03aa:pi/gamehub/ble_radio.py e passe o caminho ao script pi/tests/bench_ble_handoff.py.

## Instalação e rollback após autorização

1. Conferir a alimentação com vcgencmd get_throttled, o hardware presente e os IDs no sysfs. Registrar a versão atual do servidor e aguardar a conclusão de comandos em andamento.
2. Parar apenas o serviço gamehub na janela aprovada. Fazer backup de /opt/gamehub e do eventual bluetooth-manager.json; guardar os backups privados fora do Git e verificar seus hashes. Preservar /var/lib/gamehub.
3. A partir da branch revisada, instalar os módulos Python e os arquivos estáticos alterados em /opt/gamehub, com a mesma propriedade e permissões dos arquivos já instalados. Não executar o instalador geral do Pi para esta atualização. Não há novas dependências Python nem firmware.
4. Iniciar o serviço, conferir /api/system/bluetooth e abrir Servidor. Começar por Compatibilidade. Testar cada dispositivo em separado antes das cenas de grupo, GIF em concorrência e desligamento geral. Registrar o horário e a observação física por barra. Só depois testar distribuição e persistência.
5. Se for necessário reverter, parar o serviço, restaurar o diretório de código anterior e a configuração privada que foi salva, iniciar o serviço e verificar a página e a API anteriores. O rollback do código não exige apagar históricos, GIFs, credenciais ou os arquivos de cenas.

## Referências e dependências

Foram consultados os repositórios Bleak (MIT), bleak-retry-connector (MIT), bluetooth-auto-recovery (MIT), BlueZ (identificador de repositório GPL-2.0), pypixelcolor (MIT), cagcoach/ha-ipixel-color e sphings79/ha-ble-led-pixel-display (GPL-3.0). A integração segue usando o Bleak já instalado e pypixelcolor 0.5.0. As bibliotecas de recuperação e os componentes Home Assistant foram usados como referências de arquitetura, sem incorporar código ou reset global. O coordenador usa apenas a biblioteca padrão Python.
