// GameHub Guition — grade de luzes 4x2 da tela Iluminação.
//
// O dono vai instalar mais três luzes (total sete). A grade é orientada pela
// lista que o Pi publica (/api/panel, lights.list): cada luz cadastrada entra
// sozinha, com as capacidades do tipo dela, sem o firmware conhecer o modelo.
// Cabem 8 blocos por página (4 colunas x 2 linhas); com menos luzes os
// espaços restantes ficam vazios e com mais de 8 a grade pagina (Anterior /
// Próxima), sem esconder luz nenhuma.
//
// Cada bloco tem interruptor próprio (liga/desliga em um toque) e o restante
// do bloco abre o detalhe daquela luz. Estado desconhecido (sem leitura do
// Pi) não comanda nada: o interruptor vira "?" e só o detalhe abre, para
// mostrar o estado sem enviar comando.
//
// Código puro (sem Arduino) para ser testável no host:
// firmware/tests/test_panel_light_grid.cpp. O desenho fica em
// PanelLights26.h (depende das primitivas da página).
#pragma once

namespace panellightgrid {

struct Rect { int x = 0, y = 0, w = 0, h = 0; };

static constexpr int COLS = 4;
static constexpr int ROWS = 2;
static constexpr int PAGE_SIZE = COLS * ROWS;   // 8 blocos por página
static constexpr int GAP = 14;

// Capacidades de uma luz, como publicadas pelo Pi (caps).
struct Caps {
  bool power = true;
  bool bri = false;
  bool color = false;
  bool effects = false;
};

// Seções do detalhe de uma luz: só aparece o que ela suporta.
struct Detail {
  bool toggle = false;
  bool bri = false;
  bool color = false;
  bool effects = false;
};

inline Detail detailFor(Caps caps, bool known) {
  Detail d;
  d.toggle = caps.power && known;   // desconhecido não comanda
  d.bri = caps.bri;
  d.color = caps.color;
  d.effects = caps.effects;
  return d;
}

// Estado conhecido = configurada e com leitura válida do Pi.
inline bool known(bool configured, bool ok) { return configured && ok; }
inline bool canToggle(bool configured, bool ok, Caps caps) {
  return known(configured, ok) && caps.power;
}

inline int pageCount(int count) {
  if (count <= 0) return 1;
  return (count + PAGE_SIZE - 1) / PAGE_SIZE;
}
inline int clampPage(int page, int count) {
  int last = pageCount(count) - 1;
  return page < 0 ? 0 : page > last ? last : page;
}
// Quantos blocos a página mostra (última página pode vir incompleta).
inline int pageItems(int count, int page) {
  page = clampPage(page, count);
  int rest = count - page * PAGE_SIZE;
  return rest < 0 ? 0 : rest > PAGE_SIZE ? PAGE_SIZE : rest;
}

// Retângulo do bloco `slot` (0..7) dentro da área da grade.
inline Rect blockRect(Rect area, int slot) {
  int col = slot % COLS, row = slot / COLS;
  int bw = (area.w - GAP * (COLS - 1)) / COLS;
  int bh = (area.h - GAP * (ROWS - 1)) / ROWS;
  return {area.x + col * (bw + GAP), area.y + row * (bh + GAP), bw, bh};
}

// Interruptor no canto superior direito do bloco (área de toque generosa).
inline Rect switchRect(Rect block) {
  return {block.x + block.w - 118, block.y + 10, 108, 56};
}

enum class Hit { None, Switch, Body };

// Onde o toque caiu dentro do bloco: interruptor, corpo (abre detalhe) ou fora.
inline Hit hitTest(Rect block, int px, int py) {
  if (px < block.x || px >= block.x + block.w || py < block.y || py >= block.y + block.h)
    return Hit::None;
  Rect sw = switchRect(block);
  if (px >= sw.x && px < sw.x + sw.w && py >= sw.y && py < sw.y + sw.h) return Hit::Switch;
  return Hit::Body;
}

}  // namespace panellightgrid
