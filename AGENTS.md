# Orientações para trabalhar no GameHub

## Comece pelo necessário

- Converse e escreva a interface em português do Brasil.
- A pasta principal é `C:/Users/gabri/Desktop/novo gamehub`.
- Use este mapa e pesquise apenas os módulos relacionados ao pedido. Leia `CONTINUIDADE.md` para decisões, comandos e estado das integrações; as notas `ATUALIZACAO-*.md` detalham cada mudança.
- Consulte `git status`, `git diff` e o histórico antes de editar. Preserve alterações existentes. Não crie cópias completas do projeto para mudanças pequenas.

## Mapa

- `pi/gamehub/app.py`: API Flask e rotinas do servidor.
- `pi/gamehub/camera.py`: quadro 2×2 do DVR com ciclo compartilhado de 30 segundos, HTTP Digest e alternativa RTSP de um quadro; cache em memória e senha privada. PyAV em `pi/requirements-camera.txt`.
- `pi/gamehub/network_monitor.py`: leitura local do AX53/EasyMesh, cache de um minuto e senha privada. Falha de autenticação pausa a coleta até nova configuração.
- `pi/gamehub/static/`: site, Casa e interface para TV.
- `pi/gamehub/tuya.py`: Tuya e cache; `temperature_history.py` e `energy_history.py`: históricos SQLite.
- `pi/gamehub/lights.py`, `consoles.py`, `tv.py`, `shutdown_all.py`: dispositivos e cenas.
- `pi/gamehub/pc.py`, `pc_displays.py`, `system_control.py`: Windows, presets e reinício do Pi.
- `windows/gamehub_app/`: aplicativo PySide6; monitores em `monitors.py` e `display_native.py`.
- `firmware/Painel/`: Guition ESP32-P4; interface em `Painel.ino`, estruturas em `Model.h`.
- `firmware/Painel/PanelHomeV2.h`: interface 2.3 de 1280×720, cinco áreas e Início; testes C++ em `firmware/tests/`. Referência e validação em `ATUALIZACAO-GUITION-2.3-2026-11-30.md`.
- `pi/tests/` e `windows/tests/`: regressões com dispositivos simulados.

## Decisões a preservar

- Portões e fechaduras são somente leitura. Não enviar comandos.
- Guition 2.3 foi instalada após autorização explícita em 30/11, por USB em `app1`; `app0` conserva a versão anterior. API `home_status` instalada. Preservar o binário de retorno, NVS, bootloader e partições. Antes de nova gravação, conferir a partição ativa; não gravar app0 automaticamente. Capturas completas funcionam rapidamente via HTTP a partir do Pi.
- LED TV e mesa por RF foi cancelado por conflito com a controladora do PC; não reativar nem testar.
- Preservar a economia Tuya: estados a cada 5 minutos, catálogo IR a cada 6 horas, importação de temperatura limitada e pausa persistente de 6 horas quando esgota a cota.
- Histórico de temperaturas de 15 dias inclui sensores da casa; não incluir sensores do PC.
- Reiniciar Pi aparece somente na Guition, com confirmação. Não reiniciar equipamentos como teste automático.
- Guition usa relógio com clima após 15 minutos sem toque; o primeiro toque apenas retorna ao painel. Atualizações de firmware agora podem usar OTA, com janela local e código temporário. A partição ativa pode ser app1; não presumir que gravar app0 pelo USB atualiza o aplicativo em execução.
- Presets usam os três monitores físicos; excluir VDD. Preservar confirmação de 30 segundos e reversão em processo independente.
- Preservar a calibração da tela 2160×1440 do Pi e as credenciais existentes.
- Câmeras usam os canais 1, 5, 7 e 8, publicados juntos no site e na Guition. Manter a última imagem válida e seu horário em caso de falha; não voltar às consultas individuais de 5/10 segundos. Capturar apenas quando houver visualização, sem vídeo contínuo.
- Segredos e dados de execução ficam fora do Git. Nunca imprimir tokens, chaves, senhas ou arquivos privados.

## Validação

- Windows, na raiz: `python -m unittest discover -s windows/tests`.
- Pi, em uma cópia das fontes no Raspberry com dependências instaladas: `/opt/gamehub-venv/bin/python -m unittest discover -s pi/tests`.
- Comandos de compilação e instalação: seção 7 de `CONTINUIDADE.md`.
- Execute os testes pertinentes à mudança. Para alterações de interface, confira a renderização; use mocks em testes que envolvem dispositivos físicos.
- Diferencie validação automática de confirmação física do dono. Não declare que funcionou fisicamente sem evidência.

## Histórico e continuidade

- Mantenha commits pequenos por melhoria; descreva a mudança e como foi verificada.
- Atualize `CONTINUIDADE.md` com o estado atual, sem duplicar todo o histórico da conversa.
- Não acrescente executáveis, builds, backups, bancos ou credenciais ao repositório.
- Confira os arquivos preparados com `git diff --cached --stat` e `git diff --cached --check` antes de registrar. Nunca force o envio para sobrescrever histórico remoto.

## Instalação existente

- Mini PC BMAX B1 Plus (Debian 13 x86_64): serviços `gamehub` e `gamehub-kiosk`, código `/opt/gamehub`, dados privados `/var/lib/gamehub`, ambiente `/opt/gamehub-venv`, IP observado `192.168.3.211` em 04/12/2026. O Pi anterior foi parado na troca; ver `CONTINUIDADE.md` para validação e pendências do Bluetooth.
- JBL PartyLight usa dongle CSR separado. A fita SP110E ainda usa o Bluetooth Realtek interno; uma mudança para o CSR está preparada, mas requer instalação e confirmação física antes de ser declarada concluída.
- O início automático do Windows ainda aponta para `C:/Users/gabri/Desktop/Gamehub/windows/dist/GameHub.exe`. Essa pasta antiga não é a fonte principal; não alterar o início automático sem necessidade.
