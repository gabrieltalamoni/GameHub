# GameHub

Repositório privado: [gabrieltalamoni/GameHub](https://github.com/gabrieltalamoni/GameHub). Branch principal: `master`.

Central pessoal de jogos e automação da casa: Raspberry Pi com API e site, aplicativo Windows e painel Guition ESP32-P4.

## Por onde começar

- [AGENTS.md](AGENTS.md): mapa curto e orientações para alterar o projeto.
- [CONTINUIDADE.md](CONTINUIDADE.md): estado atual, decisões e comandos de compilação/instalação.
- [Presets e reinício do Pi](ATUALIZACAO-PI-TELAS-2026-11-28.md).
- [Economia de consultas Tuya](ATUALIZACAO-ECONOMIA-TUYA-2026-11-27.md).
- [Revisão e recuperação das fontes Windows](ATUALIZACAO-REVISAO-2026-11-27.md).

## Estrutura

| Pasta | Conteúdo |
|---|---|
| `pi/gamehub` | Servidor Flask, integrações e interfaces web |
| `pi/tests` | Testes do servidor com dispositivos simulados |
| `windows` | Aplicativo PySide6, telemetria e controle das telas |
| `firmware/Painel` | Firmware e interface da Guition |

As fontes oficiais ficam em `C:/Users/gabri/Desktop/novo gamehub`. O Git guarda versões do código; o envio ao GitHub é feito após conferir cada alteração.

## Verificar uma alteração

Na raiz, com as dependências Windows instaladas:

```console
python -m unittest discover -s windows/tests
```

No Raspberry Pi, em uma cópia das fontes com as dependências do servidor disponíveis:

```console
/opt/gamehub-venv/bin/python -m unittest discover -s pi/tests
```

Não iniciar serviços nem acionar equipamentos físicos para executar esses testes. Compilação e implantação estão descritas em `CONTINUIDADE.md`.

Configurações reais, credenciais, bancos, logs e executáveis ficam fora do repositório. O modelo público de configuração é `pi/config.example.json`.
