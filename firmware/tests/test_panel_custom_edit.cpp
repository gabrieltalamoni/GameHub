// Testes de host da edição de widgets do Personalizado (grade e serialização).
// Uso: compilar com g++ -std=c++17 -I firmware/Painel e executar o binário.
#include <cstdio>
#include <cstring>
#include "PanelCustomEdit.h"

using namespace panelcustom;
static int failures = 0;
static void check(const char* name, bool ok) {
  std::printf("  %s %s\n", ok ? "PASSOU" : "FALHOU", name);
  if (!ok) failures++;
}

static Box box(const char* id, const char* kind, int col, int row, int w, int h) {
  Box b;
  std::snprintf(b.id, sizeof(b.id), "%s", id);
  std::snprintf(b.kind, sizeof(b.kind), "%s", kind);
  b.col = col; b.row = row; b.w = w; b.h = h;
  return b;
}

// Composição padrão do Pi (display_scenes.default_config).
static State padrao() {
  Box boxes[5] = {box("relogio", "clock", 0, 0, 4, 2), box("clima", "weather", 4, 0, 4, 2),
                  box("consumo", "power_now", 8, 0, 4, 2), box("janelas", "windows", 0, 2, 6, 2),
                  box("luzes", "light_consoles", 6, 2, 6, 2)};
  State s;
  begin(s, "custom", 7, boxes, 5);
  return s;
}

int main() {
  State s = padrao();
  check("abre edicao com a composicao do Pi", s.active && s.count == 5 && s.baseRevision == 7 && !s.changed);
  check("rotulo pt-BR do tipo", std::strcmp(kindLabel("power_now"), "Consumo agora") == 0);
  check("tipo desconhecido mantem o nome", std::strcmp(kindLabel("video"), "video") == 0);

  // Sem widgets publicados ou composição inválida não abre edição.
  State vazio;
  check("sem widgets nao abre", !begin(vazio, "custom", 1, nullptr, 0) && !vazio.active);
  Box sobrepostos[2] = {box("a", "clock", 0, 0, 4, 2), box("b", "weather", 2, 0, 4, 2)};
  check("sobreposto nao abre", !begin(vazio, "custom", 1, sobrepostos, 2));
  Box fora[1] = {box("a", "clock", 10, 0, 4, 2)};
  check("fora da grade nao abre", !begin(vazio, "custom", 1, fora, 1));
  Box tipoRuim[1] = {box("a", "video", 0, 0, 4, 2)};
  check("tipo desconhecido nao abre", !begin(vazio, "custom", 1, tipoRuim, 1));

  // Grade cheia: mover e redimensionar são recusados sem alterar nada.
  check("mover para celula ocupada recusa", !moveSelected(s, 1, 0) && s.boxes[0].col == 0 && !s.changed);
  check("mover para fora da grade recusa", !moveSelected(s, -1, 0) && !moveSelected(s, 0, -1));
  check("crescer sobre o vizinho recusa", !resizeSelected(s, 1, 0) && s.boxes[0].w == 4);
  check("encolher abaixo do minimo recusa", !resizeSelected(s, -3, 0));

  // Encolher libera espaço; mover usa o espaço livre.
  check("encolher largura", resizeSelected(s, -2, 0) && s.boxes[0].w == 2 && s.changed);
  check("mover para o espaco livre", moveSelected(s, 2, 0) && s.boxes[0].col == 2);
  check("selecionar outro widget", select(s, 4) && s.selected == 4);
  check("selecionar fora da lista recusa", !select(s, 5) && !select(s, -1));

  // Trocar o tipo percorre a lista nos dois sentidos, com volta completa.
  s = padrao();
  check("trocar tipo avanca", cycleKind(s, 1) && std::strcmp(s.boxes[0].kind, "weather") == 0);
  check("trocar tipo volta", cycleKind(s, -1) && std::strcmp(s.boxes[0].kind, "clock") == 0);
  check("trocar tipo da volta na lista", cycleKind(s, -1) && std::strcmp(s.boxes[0].kind, "camera_preview") == 0);

  // Grade cheia não adiciona; com espaço, adiciona com id único e seleciona.
  s = padrao();
  check("grade cheia nao adiciona", !addWidget(s) && s.count == 5);
  check("remover libera espaco", removeSelected(s) && s.count == 4);
  check("adicionar ocupa o espaco livre", addWidget(s) && s.count == 5 && s.selected == 4 &&
        s.boxes[4].col == 0 && s.boxes[4].row == 0 && !idTaken(s, "outro"));
  check("id novo nao repete", std::strcmp(s.boxes[4].id, "clima") != 0);
  while (s.count > 1) removeSelected(s);
  check("nunca remove o ultimo", s.count == 1 && !removeSelected(s));

  // Cancelar descarta a cópia inteira.
  s = padrao();
  cycleKind(s, 1);
  cancel(s);
  check("cancelar fecha sem guardar", !s.active && s.count == 0 && !s.changed);
  check("editar fechado recusa tudo", !moveSelected(s, 1, 0) && !cycleKind(s, 1) && !addWidget(s));

  // Serialização do salvar: revisão base e widgets na ordem da grade.
  s = padrao();
  char buf[1024];
  int n = buildSaveBody(s, buf, (int)sizeof(buf));
  check("corpo de salvar montado", n > 0 && (int)std::strlen(buf) == n);
  check("corpo leva cena e revisao base",
        std::strstr(buf, "\"scene\":\"custom\"") && std::strstr(buf, "\"base_revision\":7"));
  check("corpo leva os widgets",
        std::strstr(buf, "{\"id\":\"relogio\",\"widget\":\"clock\",\"col\":0,\"row\":0,\"w\":4,\"h\":2}") &&
        std::strstr(buf, "{\"id\":\"luzes\",\"widget\":\"light_consoles\",\"col\":6,\"row\":2,\"w\":6,\"h\":2}"));
  char pequeno[64];
  check("buffer pequeno recusa sem truncar", buildSaveBody(s, pequeno, (int)sizeof(pequeno)) == -1);
  cancel(s);
  check("fechado nao serializa", buildSaveBody(s, buf, (int)sizeof(buf)) == -1);

  std::printf(failures ? "FALHAS: %d\n" : "TODOS OS TESTES PASSARAM\n", failures);
  return failures ? 1 : 0;
}
