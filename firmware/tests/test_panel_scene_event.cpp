// Testes de host do selo de evento da cena (jogar/filme).
// Uso: compilar com g++ -std=c++17 -I firmware/Painel e executar o binário.
#include <cstdio>
#include <cstring>
#include "PanelSceneEvent.h"

using namespace panelsceneevent;
static int failures = 0;
static void check(const char* name, bool ok) {
  std::printf("  %s %s\n", ok ? "PASSOU" : "FALHOU", name);
  if (!ok) failures++;
}
static bool eq(const char* a, const char* b) { return std::strcmp(a, b) == 0; }

int main() {
  check("selo jogar", eq(badgeLabel("evento", "jogar"), "Evento · Jogar"));
  check("selo filme", eq(badgeLabel("evento", "filme"), "Evento · Filme"));
  check("evento desconhecido ainda mostra selo", eq(badgeLabel("evento", "outro"), "Evento"));
  check("manual sem selo", eq(badgeLabel("manual", "jogar"), ""));
  check("automatico sem evento, sem selo", eq(badgeLabel("auto", ""), ""));
  check("pi antigo sem campos, sem selo", eq(badgeLabel("", ""), ""));
  check("nulos nao quebram", eq(badgeLabel(nullptr, nullptr), ""));

  check("modo manual", eq(modeLabel("manual", "manual", "jogar"), "Modo manual"));
  check("modo automatico com evento jogar",
        eq(modeLabel("auto", "evento", "jogar"), "Automático · evento Jogar"));
  check("modo automatico com evento filme",
        eq(modeLabel("auto", "evento", "filme"), "Automático · evento Filme"));
  check("modo automatico sem evento", eq(modeLabel("auto", "auto", ""), "Modo automático"));

  std::printf(failures ? "%d FALHA(S)\n" : "TODOS PASSARAM\n", failures);
  return failures ? 1 : 0;
}
