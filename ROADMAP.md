# GameHub — Roadmap

Atualizado em 03/12/2026. Detalhes técnicos em `CONTINUIDADE.md` e `MIGRACAO-N150.md`.

Legenda: ✅ feito · 🔄 em andamento · ⏳ próximo · 💡 ideia

## 1. Migração do Raspberry Pi para o mini PC BMAX B1 Plus 🔄

Objetivo: trocar o servidor sem perder funções, dados nem configurações, e sem regravar a Guition.

- [x] ✅ Auditoria do Pi (somente leitura): inventário de sistema, serviços, dados, integrações e rede
- [x] ✅ Relatório de compatibilidade ARM → x86-64 (sem bloqueios)
- [x] ✅ Scripts de backup, verificação e restauração (`pi/manutencao/`)
- [x] ✅ Backup do Pi verificado (179/179 arquivos, `history.db` íntegro)
- [x] ✅ `setup.sh` funcionando no Pi e no x86-64
- [ ] ⏳ Imagem completa do cartão microSD do Pi
- [ ] ⏳ Confirmar o tipo do SSD (M.2 SATA) e instalá-lo no B1 Plus
- [ ] ⏳ Pendrive e instalação do Debian 13 (sem área de trabalho) no SSD
- [ ] BIOS: ligar sozinho após falta de energia
- [ ] Acesso SSH por chave, atualizações, sem suspensão
- [ ] Instalar o GameHub e restaurar o backup no mini PC (serviço parado)
- [ ] Tela HDMI em tela cheia (cage + Chromium), proporção 3:2
- [ ] Bluetooth no mini PC: fita WS2811 (dongle Realtek) e PartyLight (adaptador separado)
- [ ] Janela de testes controlada (Pi parado, nunca dois servidores ao mesmo tempo) e matriz de testes
- [ ] Troca definitiva: backup final, mesmo nome `gamehub` e IP 192.168.3.107 por reserva no roteador
- [ ] Monitorar 48 h; Pi guardado intacto para contingência

## 2. Pendências atuais ⏳

- [ ] PartyLight sem adaptador enquanto o Pi tem tensão baixa (resolve com o mini PC)
- [ ] Tensão baixa no Pi 3B mesmo com fonte nova (cabo/hub sem fonte)
- [ ] Tela Iluminação para 7 luzes (grade 4 × 2 + painel de detalhes) — aguardando os modelos das luzes novas
- [ ] Confirmação física da Guition 2.6.5 (toques e páginas antigas)

## 3. Depois da migração 💡

Somente após a migração validada, uma de cada vez:

- [ ] Backups automáticos com retenção e verificação
- [ ] Monitoramento de CPU, RAM, SSD e temperatura do servidor
- [ ] Recuperação automática de serviços e alertas
- [ ] Atualizações com reversão rápida
- [ ] Câmeras ao vivo com aceleração Intel (Quick Sync / VA-API)
- [ ] Botão "Assistir Plex" (painel e Guition): liga o PC por Wake-on-LAN, espera o Plex e abre o app na TV TCL. O servidor Plex continua no PC (o Celeron do mini PC não transcodifica 4K)
- [ ] Várias telas Guition e perfis por ambiente
- [ ] Painel administrativo e registro de eventos
- [ ] Filtro de picos nas temperaturas; Alexa por emulação Hue (sem Home Assistant)
