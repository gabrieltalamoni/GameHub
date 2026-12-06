# GameHub / Guition — transferência técnica PartyLight (06/12/2026)

## Estado atual

- **GameHub Pi:** revisão 3 instalada, serviço ativo e API HTTP respondendo. 34 testes passaram no Pi. A versão em produção é a desta atualização; não reinstalar código antigo sobre ela. Backup em /opt/gamehub-backup-partylight-v3-20261206-014844.
- **Guition:** versão documentada em uso é 2.6.16 em app1. Fonte da 2.6.17 preparada, ainda não compilada para ESP32-P4 nem gravada.
- **Hardware:** Raspberry Pi 3B, CSR Bluetooth 4.0 já usado para GATT. Baixa tensão e throttling observados; não instalar outros dongles nem reiniciar o Pi nesta tarefa. Não usar o UGREEN CM748/BARROT 33fa:0010 automaticamente, nem Realtek 0bda.
- **Quatro JBL PartyLight Stick:** protocolo 0.6.1. Testes de cor, efeito e brilho em duas unidades demonstraram replicação interna inclusive no estado reportado. Não prometer controle individual simultâneo; operação em grupo.
- **Apagar:** o dono relatou que apenas a principal apagava quando se dependia da sincronização. Revisão 2/3 percorre cada barra detectada, envia freeze + preto + traseira desligada, consulta estado e continua se outra falhar. Acender a partir do estado apagado também percorre cada barra. A validação física dessa revisão continua pendente.
- **GitHub:** o master tinha o pacote revisão 2 e a documentação inicial, mas o driver original. Esta atualização contém os arquivos fonte em si, sem depender de ZIP ou binário.

## Arquivos e contrato

| Arquivo | Alteração |
|---|---|
| pi/gamehub/partylight.py | Driver v3, descoberta sem MAC fixo, ACK proprietário, leitura, brilho nativo, 20 efeitos, conexão alternativa, fila e acender/apagar sequencial |
| pi/gamehub/lights.py | Encaminhamento de controles e estado para o driver, configuração raiz preservada |
| pi/gamehub/app.py | POST /api/lights corrigido, RGB em lista, opções novas; GET /api/panel com contrato estendido |
| pi/gamehub/static/app.js | Cartão do grupo, RGB, brilho, velocidade, efeitos, traseira, som, Auracast, busca e resultado por grupo |
| pi/tests/test_partylight.py | 26 testes simulados, quadros capturados, ACK, parser, API e desligamento sequencial |
| pi/tests/test_panel_api.py | 8 testes do contrato compacto, compatibilidade e resumo sem MACs |
| firmware/Painel/Model.h | Campos novos do grupo com padrão desconhecido quando ausentes |
| firmware/Painel/Painel.ino | Tela avançada controlada via API do Pi, mantendo Home, menu, OTA e demais páginas |
| firmware/tests/partylight_ui_sim.cpp | Verificação simulada de JSON e hitboxes da nova tela |
| PARTYLIGHT-PROTOCOLO-2026-12-06.md | Mapa completo do protocolo, evidências e limites |

A Guition **não fala diretamente com o Bluetooth das barras**: manda comandos HTTP ao GameHub. API POST /api/lights:
- {"dev":"partylight","on":false}
- {"dev":"partylight","on":true}
- {"dev":"partylight","color":[0,255,208],"on":true,"bri":20,"pattern":"freeze"}
- {"dev":"partylight","speed":51,"on":true}
- {"dev":"partylight","rear":false,"sound":false,"auracast":false}
- {"dev":"partylight","refresh":true}

GET /api/panel: lights.partylight mantém configured, ok, on, bri, rgb, pattern, busy e err. Campos novos: controls_version=2, speed, rear, sound, auracast, verified, detected, power_total, power_ok, power_missing. Null representa não conhecido; não inventar valores. O painel anterior continua funcionando.

## Validação e próximos passos

1. Confirmar no site do Pi a busca e o acionamento das quatro barras, inclusive apagar cada uma. Caso alguma não seja detectada, verificar diagnóstico por dispositivo; não declarar sucesso de todas com base em uma única conexão. Usar configuração opcional partylight_expected_count=4 e partylight_ids somente se o dono decidir restringir as barras; não alterar config privada automaticamente.
2. Revisar a fonte Guition contra a build em funcionamento, consultar AGENTS.md e CONTINUIDADE.md. Compilar via ambiente Arduino ESP32-P4 já existente. FQBN: esp32:esp32:esp32p4:ChipVariant=prev3,PSRAM=enabled,FlashMode=qio,FlashFreq=80,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB,UploadSpeed=115200. Ver seção 7 de CONTINUIDADE.md. Testar render e toque no painel; verificar partição ativa e manter binário de rollback. Não gravar automaticamente app0/app1, bootloader, NVS ou partições.
3. Usar OTA autorizada pelo proprietário, com janela local e código temporário. Não gravar antes da compilação real e confirmação física/decisão do dono.
4. Se modificar outros módulos, preservar as decisões de AGENTS.md (Tuya, câmeras, dispositivos de segurança, firmware e rede). O escopo desta entrega é somente PartyLight.

## Comandos de teste

```bash
python -m unittest discover -s pi/tests -p test_partylight.py
python -m unittest discover -s pi/tests -p test_panel_api.py
node --check pi/gamehub/static/app.js
g++ -std=c++17 firmware/tests/partylight_ui_sim.cpp -o /tmp/partylight-ui-test
/tmp/partylight-ui-test
```

O teste C++ usa uma simulação da tela e não substitui a compilação/validação física do firmware. A investigação adicional do mecanismo proprietário de sincronização foi pausada pelo proprietário. Não tentar comandos aleatórios, alterar firmware JBL ou usar informações privadas em commits.
