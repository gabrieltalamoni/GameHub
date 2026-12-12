// GameHub Guition — edição dos widgets da cena Personalizado na placa.
//
// Regras (item 4 das melhorias da Guition):
//   - A composição vive no Pi (display_scenes.json, grade 12×4 sem
//     sobreposição, revisão crescente). A placa só edita uma cópia local:
//     nada é enviado sem tocar em Salvar; Cancelar descarta a cópia.
//   - Salvar manda a composição com a revisão base da leitura. Se o Pi
//     mudou nesse meio-tempo, ele responde 409 e nada é sobrescrito: a
//     placa avisa, fecha a edição e recarrega na próxima leitura.
//   - Mover/redimensionar só para células livres dentro da grade; trocar o
//     tipo do widget percorre a lista conhecida (a mesma do Pi). Adicionar
//     procura o primeiro espaço livre; remover nunca deixa a cena vazia.
//   - Editar widgets é só apresentação: não aciona luz, TV, PC nem console.
//     Portões e fechaduras continuam somente leitura (nem são widgets).
//
// Código puro (sem Arduino) para ser testável no host:
// firmware/tests/test_panel_custom_edit.cpp. Quem chama desenha a tela e
// envia o corpo montado por buildSaveBody() para /api/display/scenes/widgets.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace panelcustom {

static constexpr int COLS = 12;
static constexpr int ROWS = 4;
static constexpr int MIN_W = 2;
static constexpr int MIN_H = 1;
static constexpr int MAX_WIDGETS = 12;

struct Box {
  char id[33] = "";
  char kind[32] = "";
  int col = 0, row = 0, w = 4, h = 2;
};

struct State {
  bool active = false;
  bool changed = false;
  char sceneId[33] = "";
  uint32_t baseRevision = 0;
  Box boxes[MAX_WIDGETS];
  int count = 0;
  int selected = -1;
};

// Mesma lista de pi/gamehub/display_scenes.py (WIDGETS), com rótulo pt-BR.
struct Kind { const char* kind; const char* label; };
static constexpr Kind KINDS[] = {
    {"clock", "Relógio"},          {"weather", "Clima"},
    {"climate_indoor", "Ambiente"}, {"climate_outdoor", "Exterior"},
    {"power_now", "Consumo agora"}, {"energy_today", "Consumo hoje"},
    {"windows", "Janelas"},         {"motion", "Movimento"},
    {"device_pc", "PC"},            {"device_tv", "TV"},
    {"device_ps5", "PS5"},          {"device_xbox", "Xbox"},
    {"light_desk", "Luz mesa PC"},  {"light_consoles", "Luz consoles"},
    {"light_ceiling", "Luz teto"},  {"room_spatial", "Sala"},
    {"camera_preview", "Câmeras"},
};
static constexpr int KIND_COUNT = (int)(sizeof(KINDS) / sizeof(KINDS[0]));

inline int kindIndex(const char* kind) {
  for (int i = 0; i < KIND_COUNT; i++)
    if (std::strcmp(KINDS[i].kind, kind) == 0) return i;
  return -1;
}
inline const char* kindLabel(const char* kind) {
  int i = kindIndex(kind);
  return i >= 0 ? KINDS[i].label : kind;
}

inline bool overlaps(const Box& a, int col, int row, int w, int h) {
  return col < a.col + a.w && a.col < col + w && row < a.row + a.h && a.row < row + h;
}

// Cabe na grade sem sobrepor nenhum outro widget (ignore = índice movido).
inline bool canPlace(const State& s, int ignore, int col, int row, int w, int h) {
  if (w < MIN_W || h < MIN_H || col < 0 || row < 0 || col + w > COLS || row + h > ROWS)
    return false;
  for (int i = 0; i < s.count; i++) {
    if (i == ignore) continue;
    if (overlaps(s.boxes[i], col, row, w, h)) return false;
  }
  return true;
}

inline bool validComposition(const State& s) {
  if (s.count < 1 || s.count > MAX_WIDGETS) return false;
  for (int i = 0; i < s.count; i++) {
    const Box& b = s.boxes[i];
    if (!b.id[0] || kindIndex(b.kind) < 0) return false;
    if (!canPlace(s, i, b.col, b.row, b.w, b.h)) return false;
    for (int j = i + 1; j < s.count; j++)
      if (std::strcmp(b.id, s.boxes[j].id) == 0) return false;
  }
  return true;
}

// Abre a edição sobre uma cópia. Recusa composição inválida ou vazia: sem
// widgets publicados (Pi antigo) não há o que editar na placa.
inline bool begin(State& s, const char* sceneId, uint32_t baseRevision,
                  const Box* boxes, int count) {
  s = State();
  if (!sceneId || !sceneId[0] || !boxes || count < 1 || count > MAX_WIDGETS) return false;
  std::snprintf(s.sceneId, sizeof(s.sceneId), "%s", sceneId);
  s.baseRevision = baseRevision;
  s.count = count;
  for (int i = 0; i < count; i++) s.boxes[i] = boxes[i];
  if (!validComposition(s)) { s = State(); return false; }
  s.active = true;
  s.changed = false;
  s.selected = 0;
  return true;
}

inline void cancel(State& s) { s = State(); }

inline bool select(State& s, int index) {
  if (!s.active || index < 0 || index >= s.count) return false;
  s.selected = index;
  return true;
}

inline bool moveSelected(State& s, int dCol, int dRow) {
  if (!s.active || s.selected < 0) return false;
  Box& b = s.boxes[s.selected];
  if (!canPlace(s, s.selected, b.col + dCol, b.row + dRow, b.w, b.h)) return false;
  b.col += dCol;
  b.row += dRow;
  s.changed = true;
  return true;
}

inline bool resizeSelected(State& s, int dW, int dH) {
  if (!s.active || s.selected < 0) return false;
  Box& b = s.boxes[s.selected];
  if (!canPlace(s, s.selected, b.col, b.row, b.w + dW, b.h + dH)) return false;
  b.w += dW;
  b.h += dH;
  s.changed = true;
  return true;
}

// Troca o tipo do widget selecionado pelo anterior/próximo da lista.
inline bool cycleKind(State& s, int dir) {
  if (!s.active || s.selected < 0) return false;
  Box& b = s.boxes[s.selected];
  int i = kindIndex(b.kind);
  if (i < 0) return false;
  i = (i + (dir >= 0 ? 1 : -1) + KIND_COUNT) % KIND_COUNT;
  std::snprintf(b.kind, sizeof(b.kind), "%s", KINDS[i].kind);
  s.changed = true;
  return true;
}

inline bool idTaken(const State& s, const char* id) {
  for (int i = 0; i < s.count; i++)
    if (std::strcmp(s.boxes[i].id, id) == 0) return true;
  return false;
}

// Adiciona um relógio 4×2 (ou 2×1 se só couber assim) no primeiro espaço
// livre, varrendo a grade linha a linha. Sem espaço, não adiciona.
inline bool addWidget(State& s) {
  if (!s.active || s.count >= MAX_WIDGETS) return false;
  const int sizes[2][2] = {{4, 2}, {2, 1}};
  for (const auto& size : sizes) {
    for (int row = 0; row + size[1] <= ROWS; row++) {
      for (int col = 0; col + size[0] <= COLS; col++) {
        if (!canPlace(s, -1, col, row, size[0], size[1])) continue;
        Box b;
        for (int n = 1; n <= MAX_WIDGETS + 1; n++) {
          std::snprintf(b.id, sizeof(b.id), "widget%d", n);
          if (!idTaken(s, b.id)) break;
        }
        std::snprintf(b.kind, sizeof(b.kind), "%s", "clock");
        b.col = col; b.row = row; b.w = size[0]; b.h = size[1];
        s.boxes[s.count] = b;
        s.selected = s.count;
        s.count++;
        s.changed = true;
        return true;
      }
    }
  }
  return false;
}

// Remove o selecionado, mas nunca o último: o Pi exige ao menos um widget.
inline bool removeSelected(State& s) {
  if (!s.active || s.selected < 0 || s.count <= 1) return false;
  for (int i = s.selected; i + 1 < s.count; i++) s.boxes[i] = s.boxes[i + 1];
  s.count--;
  if (s.selected >= s.count) s.selected = s.count - 1;
  s.changed = true;
  return true;
}

// Corpo do POST /api/display/scenes/widgets. Ids/tipos vêm validados do Pi
// (sem aspas), então a montagem direta é segura. Devolve o tamanho escrito
// ou -1 se não couber no buffer / a composição estiver inválida.
inline int buildSaveBody(const State& s, char* buf, int bufSize) {
  if (!s.active || !buf || bufSize < 64 || !validComposition(s)) return -1;
  int n = std::snprintf(buf, (size_t)bufSize,
                        "{\"target\":\"guition\",\"scene\":\"%s\",\"base_revision\":%lu,\"widgets\":[",
                        s.sceneId, (unsigned long)s.baseRevision);
  if (n < 0 || n >= bufSize) return -1;
  for (int i = 0; i < s.count; i++) {
    const Box& b = s.boxes[i];
    int m = std::snprintf(buf + n, (size_t)(bufSize - n),
                          "%s{\"id\":\"%s\",\"widget\":\"%s\",\"col\":%d,\"row\":%d,\"w\":%d,\"h\":%d}",
                          i ? "," : "", b.id, b.kind, b.col, b.row, b.w, b.h);
    if (m < 0 || n + m >= bufSize) return -1;
    n += m;
  }
  int m = std::snprintf(buf + n, (size_t)(bufSize - n), "]}");
  if (m < 0 || n + m >= bufSize) return -1;
  return n + m;
}

}  // namespace panelcustom
