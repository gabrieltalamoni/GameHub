// GameHub Guition — selo da cena disparada por evento (jogar/filme).
//
// O Pi detecta o evento e publica display_scenes.source/event no /api/panel;
// a placa só exibe a cena efetiva e mostra de onde ela veio. Trocar de cena
// é só apresentação: nenhum dispositivo é acionado.
//
// Código puro (sem Arduino) para ser testável no host:
// firmware/tests/test_panel_scene_event.cpp.
#pragma once
#include <cstring>

namespace panelsceneevent {

// Rótulo do selo no cabeçalho; "" quando a cena não veio de evento
// (manual, padrão ou Pi antigo sem os campos).
inline const char* badgeLabel(const char* source, const char* event) {
  if (!source || !event || std::strcmp(source, "evento") != 0) return "";
  if (std::strcmp(event, "jogar") == 0) return "Evento · Jogar";
  if (std::strcmp(event, "filme") == 0) return "Evento · Filme";
  return "Evento";
}

// Linha de modo do seletor de cenas.
inline const char* modeLabel(const char* mode, const char* source, const char* event) {
  if (mode && std::strcmp(mode, "manual") == 0) return "Modo manual";
  const char* badge = badgeLabel(source, event);
  if (badge[0] && std::strcmp(event, "jogar") == 0) return "Automático · evento Jogar";
  if (badge[0] && std::strcmp(event, "filme") == 0) return "Automático · evento Filme";
  if (badge[0]) return "Automático · evento";
  return "Modo automático";
}

}  // namespace panelsceneevent
