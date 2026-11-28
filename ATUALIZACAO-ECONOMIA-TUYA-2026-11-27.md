# GameHub — economia de consultas Tuya

Atualização instalada em 27/11/2026, após a revisão de históricos.

## Intervalos

| Consulta | Antes | Agora |
|---|---|---|
| Lista/estado dos aparelhos | A cada minuto | A cada 5 minutos, com cache compartilhado |
| Catálogo de botões do Controle Universal | A cada 15 minutos | A cada 6 horas |
| Temperaturas na Casa | Logs da nuvem a cada 10 minutos | Leituras atuais e extremos do SQLite, sem chamadas extras de log |
| Histórico de eventos | Cache de 15 minutos ou 2 minutos quando mudava | Cache de 1 hora ou 15 minutos quando muda; máximo de 2 páginas por consulta |
| Importação do histórico de temperatura | Até 50 páginas por sensor, a cada hora | Até 3 páginas por sensor a cada 24 horas |
| Cota esgotada | Repetia as tentativas na rotina normal | Pausa de até 6 horas, persistente após reiniciar |

A consulta periódica da lista cai de aproximadamente 1.440 para 288 vezes por dia: **80% menos**, sem contar paginação, autenticação e atualizações solicitadas manualmente. Os demais intervalos também reduzem chamadas; esse percentual não é uma promessa de redução de toda a conta Tuya.

A importação mantém o cursor e os limites do intervalo. Se não terminar nas três páginas, continua na passagem diária seguinte. O horário da tentativa também fica no banco, para reiniciar o Pi não provocar uma nova importação no mesmo período. A recuperação de dias antigos fica mais lenta e depende dos registros ainda disponíveis na nuvem.

## Comandos e consumo

Comandos de iluminação e cenas continuam sendo enviados imediatamente quando a nuvem está disponível. A espera de cinco minutos se aplica à coleta automática, não aos comandos.

A indicação de sensores e estados externos pode atrasar até cinco minutos. A linha do tempo de eventos acompanha os intervalos maiores de histórico; não é um sistema de alarme em tempo real.

O consumo continua sendo uma estimativa. A integração de potência agora considera o intervalo esperado de cinco minutos, com limite de seis minutos por amostra para não somar horas de indisponibilidade como se fossem medições contínuas. A resolução temporal é menor; variações rápidas entre consultas podem não ser capturadas.

## Cota atual

A Tuya já havia informado que a cota estava esgotada. A instalação aproveitou esse resultado salvo para ativar a pausa, **sem fazer uma nova consulta à nuvem**.

A pausa fica no arquivo privado /var/lib/gamehub/tuya_cloud_pause.json, vinculada ao projeto por impressão digital; não contém o Access Secret. Quando houver liberação da cota, o botão de atualização manual pode tentar novamente antes das seis horas. A alteração não renova nem compra serviços e não repõe uma cota já consumida.

Referência de códigos de erro: https://developer.tuya.com/en/docs/iot/error-code?id=K989ruxx88swc (28841004 e 28841104).

## Validação

**130 testes passaram** no Pi, em cópia isolada, com rede e aparelhos simulados. Incluem cache entre consultas, retomada diária após reiniciar, limite de páginas, bloqueio após cota esgotada, retomada manual, comandos imediatos, temperatura local e integração de potência no intervalo novo.

O aplicativo Windows, o firmware da Guition e as regras das cenas permanecem compatíveis com a API existente. Só o servidor do Pi precisou ser atualizado.


Backups da instalação: /var/backups/gamehub-before-tuya-economia-20261127-101012.tgz e /var/backups/gamehub-before-tuya-economia-20261127-101012.db. Fontes anteriores em work/novo-gamehub-before-tuya-economia.zip no workspace do Codex.
