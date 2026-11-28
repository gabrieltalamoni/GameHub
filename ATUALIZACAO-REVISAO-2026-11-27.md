# GameHub — revisão de continuidade e históricos

Revisão de 27/11/2026, sobre o repositório novo gamehub.

## Correções instaladas

A importação de temperaturas agora guarda no SQLite o cursor e os limites fixos da consulta. Se chegar ao limite de 50 páginas ou houver falha, a próxima passagem continua do ponto salvo, inclusive após reiniciar o serviço. O marcador de importação concluída só avança depois de terminar o intervalo inteiro. Uma primeira passagem desta versão refaz a janela disponível de 15 dias para recuperar lacunas deixadas por marcadores anteriores; depende dos registros que ainda existam na nuvem.

O histórico de consumo inclui has_data por dia, por tomada e no resumo. Zero registrado continua aparecendo como 0 kWh; ausência de linha diária aparece como **Sem registro** no site, na tela /casa e na Guition. Não são inventadas medições anteriores à coleta. Registros já existentes, inclusive zeros antigos, foram preservados: não há metadados suficientes para reclassificar retroativamente esses zeros.

Os totais continuam sendo estimativas da integração de potência da Tuya, somando os registros disponíveis. Intervalos offline não permitem afirmar consumo real zero. Registros de uma tomada ausente do acumulador não são criados artificialmente como zero.

## Fontes e continuidade

- A pasta windows foi recuperada da versão anterior, incluindo o aplicativo, cenas, histórico de temperaturas e fontes do coletor e instalador de sensores. Arquivos gerados e executáveis não entram no Git.
- O aplicativo Windows instalado e a inicialização automática não precisaram ser substituídos; esta revisão recupera suas fontes. O novo histórico de consumo continua disponível no site e na Guition.
- O CONTINUIDADE.md foi corrigido: PS5 e Xbox já foram integrados e testados pelo dono; o LED TV e mesa por RF permanece cancelado devido ao conflito de frequência.
- Integrações, cenas, calibração 3:2 e configurações de rede foram preservadas.
- Alterações ficam visíveis no Git para revisão; não foi feito commit nem push automático.

## Validação

**122 testes passaram** em cópia isolada no ambiente do Pi, com comandos dos aparelhos simulados. Incluem 6.000 leituras divididas entre passagens: todas são recuperadas, mesmo simulando reinício; falha de rede preserva a posição; marcadores antigos são reprocessados; zero e ausência são distintos.

Site conferido nos tamanhos de celular e desktop. Tela /casa conferida em 1920×1080 e 2160×1440 (3:2), com dados simulados para os estados sem registro e zero. A versão instalada também foi consultada: quatro tomadas, dez cenas e coleta atual do PC seguem disponíveis.

Guition compilada e gravada somente na partição do aplicativo em 0x10000, com verificação do hash; Wi-Fi e NVS preservados. Alternância Temperaturas/Consumo conferida por navegação serial e capturas. Toque físico não foi retestado nesta revisão.

Build da Guition: 2026-11-27-revisao-historicos.
SHA256 do aplicativo da Guition: 9ea111e91574e61ed4beb3542eea97d66ef24889d6080eeadf2650783f3a2b3d.

## Recuperação

Backups privados do Pi:
- /var/backups/gamehub-before-revisao-20261127-095308.tgz
- /var/backups/gamehub-before-revisao-20261127-095308.db

Backup das fontes anteriores à revisão no workspace do Codex: work/novo-gamehub-before-revisao-20261127.zip.

O banco e as credenciais ficam nos equipamentos e não entram no pacote público. Para voltar o código, restaurar o backup e reiniciar o serviço; as tabelas adicionais não substituem dados existentes. Não restaurar o banco sobre dados mais recentes sem avaliar os registros acumulados depois do backup.


## Validação e instalação

- 122 testes passaram no Pi em uma cópia isolada, com aparelhos simulados.
- Regressão com 6.000 leituras: as duas passagens recuperam todas as 6.000, mantendo o cursor e o intervalo após reiniciar. Falha no meio e marcador da versão antiga também foram verificados.
- Site conferido em celular e desktop: ausência de registro, zero registrado e troca de tomada/modo. Tela /casa conferida em 16:9 e 3:2.
- Guition: compilação e gravação somente da partição do aplicativo; Wi-Fi e NVS preservados. Diagnóstico /aba?n=8&consumo=1&dia=0 permite conferir uma data sem registro pela rede, sem acionar aparelhos. Toque físico continua dependente de conferência pelo dono.
- Cenas, drivers dos consoles, LEDs, monitor do Pi e coletor do PC preservados. Nenhum comando de energia ou iluminação foi enviado nesta revisão.
- Backup do código do Pi: /var/backups/gamehub-before-revisao-20261127-095308.tgz.
- Backup consistente do banco: /var/backups/gamehub-before-revisao-20261127-095308.db.
- Fontes anteriores do repositório: work/novo-gamehub-before-revisao-20261127.zip no workspace do Codex.
- SHA256 Guition: ba3153392f47b8984396d82d5b8fa78d30da64893cc476ce977b3b3e1083c20f.

## Limitação externa identificada

Na conferência de 27/11/2026 a Tuya retornou **IoT Core trial quota is exhausted.** Portanto a coleta atual e a recuperação real de lacunas da nuvem dependem da liberação da cota na conta Tuya. As correções foram testadas com paginação simulada; os dados locais já salvos foram preservados. Esta revisão não altera assinatura ou cobrança da Tuya.
