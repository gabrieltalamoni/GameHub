// Exemplo de provisionamento do token de comando da Guition.
//
// Para compilar o binário final COM token (sem versioná-lo):
//   1. cp firmware/Painel/PanelSecrets.example.h firmware/Painel/PanelSecrets.h
//   2. Edite PanelSecrets.h e ponha o token real entre as aspas abaixo.
//      (PanelSecrets.h está no .gitignore: nunca entra no Git.)
//   3. Compile com o arduino-cli/FQBN de CONTINUIDADE.md §7 e confira com
//      `git status` que PanelSecrets.h não aparece.
//   4. OTA só com o código da tela, na ordem de ativação do CONTINUIDADE.md.
// Sem PanelSecrets.h (ou com o valor vazio), os comandos vão sem token,
// como hoje — é assim que o binário de validação é compilado.
#pragma once
#define GAMEHUB_COMMAND_TOKEN ""
