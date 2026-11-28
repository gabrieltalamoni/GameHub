# GameHub — reinício do Pi e presets de monitores

Instalado em 27/11/2026; confirmação na Guition corrigida e validada pelo dono em 28/11/2026.

## Reiniciar Pi

Na Guition, a aba Painel oferece Reiniciar Pi com confirmação em duas etapas. Não há botão de reinício no site nem no aplicativo Windows, conforme a preferência do dono.

A API exige confirmação explícita e token temporário de uso único. O serviço recebe permissão apenas para executar o helper fixo `/usr/local/sbin/gamehub-reboot`, sem argumentos. A instalação valida a regra sudoers e consulta a permissão sem executar o reinício. O reinício real pelo botão ainda não foi testado.

## Telas do PC

Na Guition: PC → Telas do PC. No site e no aplicativo Windows: Telas do PC.

Há sete combinações: Só LG, Só AOC, Só TV, LG + AOC, LG + TV, AOC + TV e Todas as telas. Os monitores físicos são LG ULTRAGEAR, AOC Q27G2SG4 e Beyond TV. A tela virtual VDD by MTT fica fora dos presets.

Depois de escolher, há 30 segundos para tocar em Manter ou Reverter. Um processo independente restaura a configuração anterior se não houver confirmação, mesmo que a interface feche. A configuração é salva somente após confirmar. Pedidos repetidos de confirmação são aceitos sem duplicar a operação; comandos vencidos não são executados quando o PC reconecta.

O aplicativo usa as APIs nativas do Windows e preserva os modos e posições das telas. As sete combinações passaram pela validação nativa. O dono confirmou a troca física e, após a correção, confirmou que Manter funciona pela Guition e a escolha permanece após o prazo.

## Correção de Manter

A API enviava o prazo com casas decimais. A leitura com valor padrão inteiro no ArduinoJson rejeitava esse número e retornava zero, desabilitando Manter. A Guition agora converte o valor explicitamente, e o Pi publica também o tempo restante.

Os prazos são convertidos entre os relógios do PC e do Pi. As interfaces usam contagem regressiva relativa; o Windows e a Guition consultam o serviço local a cada segundo durante a troca. Fora dela, mantêm o intervalo de cinco segundos. Isso não altera os intervalos da Tuya.

Firmware instalado: `2026-11-28-pi-telas-confirmacao`, dez abas, 84% da flash. A gravação substituiu apenas o aplicativo, preservando configurações e dados.

## Fontes, execução e validação

- Fontes principais: `C:\Users\gabri\Desktop\novo gamehub`.
- Aplicativo instalado continua em `C:\Users\gabri\Desktop\Gamehub\windows\dist\GameHub.exe`, usado pelo início automático existente. As fontes Windows atualizadas estão no projeto principal.
- Pi: `/opt/gamehub`, serviço `gamehub`. Nenhuma credencial foi modificada.
- 144 testes do Pi passaram no ambiente Linux com as dependências dos consoles. Os 9 testes Windows passaram; as interfaces web e Qt também foram conferidas com dados simulados.
- Backup do servidor antes das funcionalidades: `/var/backups/gamehub-before-pi-telas-20261127-142330.tgz`.
- Backup antes da correção de confirmação: `/var/backups/gamehub-before-confirmacao-20261128-152906.tgz`.
- Backup original do executável e das fontes anteriores preservado na pasta de trabalho do Codex.

Mantidos: economia da Tuya, históricos da casa, cenas, controles dos consoles e calibração da tela do Pi. O LED RF TV e mesa continua excluído por conflito com a controladora do PC. Nenhum portão ou fechadura foi acionado.
