#pragma once
// GameHub Guition — telas de descanso 2.6 escolhíveis pelo dono.
//
// Três desenhos aprovados em protótipo (12/12/2026): Grade modular
// assimétrica, Noite em gradiente e a Fusão das duas. A escolha fica na
// NVS (chave "idleStyle") e é feita nas Configurações, em blocos grandes
// touch-first. Padrão: Grade, a mais legível do sofá.
//
// Este header é lógica pura (sem Arduino nem desenho): normalização do
// valor salvo, rótulos, saudação e classificação/formatacao dos estados
// que as telas mostram. Testes em firmware/tests/test_panel_idle_style.cpp.
// O desenho fica em PanelIdle26.h. A interface 2.5 não usa nada daqui:
// o descanso antigo dela continua intacto como retorno.

#include <cstddef>
#include <cstdio>
#include <cstring>

namespace panelidle {

enum class Style : int { Grid = 0, Night = 1, Fusion = 2, Persona = 3 };

// Valor vindo da NVS pode ser de firmware futuro ou lixo: qualquer coisa
// fora de 0..3 volta para a Grade, nunca para uma tela inexistente.
inline Style normalize(int saved) {
  if (saved == 1) return Style::Night;
  if (saved == 2) return Style::Fusion;
  if (saved == 3) return Style::Persona;
  return Style::Grid;
}

inline const char* label(Style s) {
  switch (s) {
    case Style::Night: return "Noite";
    case Style::Fusion: return "Fusão";
    case Style::Persona: return "Persona";
    default: return "Grade";
  }
}

// Saudação curta sob o relógio. hour < 0 (sem horário) não inventa nada.
inline const char* greeting(int hour) {
  if (hour < 0 || hour > 23) return "";
  if (hour < 6) return "boa madrugada";
  if (hour < 12) return "bom dia";
  if (hour < 18) return "boa tarde";
  return "boa noite";
}

// Estado da casa para o módulo/faixa "Casa". Somente leitura: isto só
// classifica o que o Pi publicou, nunca gera comando.
enum class House { Closed, Open, Unknown, Stale };

struct HouseCounts {
  int gatesOpen = 0;
  int windowsOpen = 0;
  int unknown = 0;   // sensores sem leitura
  int total = 0;     // sensores publicados
};

inline House houseState(const HouseCounts& c, bool fresh) {
  if (!fresh) return House::Stale;          // cache: não afirmar estado atual
  if (c.gatesOpen + c.windowsOpen > 0) return House::Open;
  if (c.total == 0 || c.unknown > 0) return House::Unknown;
  return House::Closed;
}

// Título e detalhe do estado da casa. Aberto é o único alerta (âmbar no
// desenho); desconhecido e cache nunca viram "tudo fechado".
inline void houseText(const HouseCounts& c, bool fresh, char* title, size_t titleSize,
                      char* detail, size_t detailSize) {
  switch (houseState(c, fresh)) {
    case House::Open: {
      if (c.gatesOpen > 0 && c.windowsOpen > 0)
        std::snprintf(title, titleSize, "Portão + %d janela%s", c.windowsOpen,
                      c.windowsOpen == 1 ? "" : "s");
      else if (c.gatesOpen > 0)
        std::snprintf(title, titleSize, "Portão aberto");
      else
        std::snprintf(title, titleSize, "%d janela%s aberta%s", c.windowsOpen,
                      c.windowsOpen == 1 ? "" : "s", c.windowsOpen == 1 ? "" : "s");
      std::snprintf(detail, detailSize, "conferir na casa");
      break;
    }
    case House::Unknown:
      std::snprintf(title, titleSize, "Sem leitura");
      std::snprintf(detail, detailSize, "janelas e portão");
      break;
    case House::Stale:
      std::snprintf(title, titleSize, "Dados em cache");
      std::snprintf(detail, detailSize, "janelas e portão");
      break;
    default:
      std::snprintf(title, titleSize, "Tudo fechado");
      std::snprintf(detail, detailSize, "janelas e portão");
      break;
  }
}

// Luzes: acesas entre as conhecidas. Sem leitura de nenhuma, não afirma
// "apagadas". total = luzes cadastradas publicadas pelo Pi.
inline void lightsText(int lit, int known, int total, bool fresh, char* title,
                       size_t titleSize, char* detail, size_t detailSize) {
  if (!fresh) {
    std::snprintf(title, titleSize, "Em cache");
    std::snprintf(detail, detailSize, "luzes da sala");
    return;
  }
  if (known == 0) {
    std::snprintf(title, titleSize, "Sem leitura");
    std::snprintf(detail, detailSize, "luzes da sala");
    return;
  }
  if (lit == 0) std::snprintf(title, titleSize, "Apagadas");
  else if (lit == 1) std::snprintf(title, titleSize, "1 acesa");
  else std::snprintf(title, titleSize, "%d acesas", lit);
  if (total > 0) std::snprintf(detail, detailSize, "de %d na sala", total);
  else std::snprintf(detail, detailSize, "luzes da sala");
}

// Equipamentos ligados, em texto curto. Nomes já resolvidos por quem
// desenha (PC/TV/consoles); aqui só a junção e o estado vazio honesto.
inline void equipmentText(bool pcOn, bool tvOn, bool consoleOn, bool anyKnown,
                          bool fresh, char* title, size_t titleSize) {
  if (!fresh) { std::snprintf(title, titleSize, "Em cache"); return; }
  if (!anyKnown) { std::snprintf(title, titleSize, "Sem leitura"); return; }
  const char* names[3] = {"PC", "TV", "console"};
  const bool on[3] = {pcOn, tvOn, consoleOn};
  int n = 0;
  for (int i = 0; i < 3; i++) if (on[i]) n++;
  if (n == 0) { std::snprintf(title, titleSize, "Tudo desligado"); return; }
  title[0] = '\0';
  int written = 0;
  for (int i = 0; i < 3; i++) {
    if (!on[i]) continue;
    written++;
    if (written > 1)
      std::snprintf(title + std::strlen(title),
                    titleSize - std::strlen(title),
                    written == n ? " e " : ", ");
    std::snprintf(title + std::strlen(title),
                  titleSize - std::strlen(title), "%s", names[i]);
  }
  std::snprintf(title + std::strlen(title),
                titleSize - std::strlen(title),
                n == 1 ? " ligado" : " ligados");
}

}  // namespace panelidle
