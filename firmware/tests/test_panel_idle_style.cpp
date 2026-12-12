// Testes de host das telas de descanso 2.6 escolhiveis (logica pura).
// Uso: compilar com g++ -std=c++17 -I firmware/Painel e executar.
#include <cstdio>
#include <cstring>
#include "PanelIdleStyle.h"

using namespace panelidle;
static int failures = 0;
static void check(const char* name, bool ok) {
  std::printf("  %s %s\n", ok ? "PASSOU" : "FALHOU", name);
  if (!ok) failures++;
}
static bool eq(const char* a, const char* b) { return std::strcmp(a, b) == 0; }

int main() {
  // Escolha salva na NVS: padrao Grade, lixo volta para Grade.
  check("padrao e Grade", normalize(0) == Style::Grid);
  check("1 e Noite", normalize(1) == Style::Night);
  check("2 e Fusao", normalize(2) == Style::Fusion);
  check("3 e Persona", normalize(3) == Style::Persona);
  check("valor futuro volta para Grade", normalize(9) == Style::Grid);
  check("negativo volta para Grade", normalize(-1) == Style::Grid);
  check("rotulos", eq(label(Style::Grid), "Grade") && eq(label(Style::Night), "Noite") && eq(label(Style::Persona), "Persona"));

  check("saudacao noite", eq(greeting(23), "boa noite"));
  check("saudacao manha", eq(greeting(9), "bom dia"));
  check("saudacao sem hora nao inventa", eq(greeting(-1), ""));

  char title[64], detail[64];
  HouseCounts c; c.total = 4;
  houseText(c, true, title, sizeof(title), detail, sizeof(detail));
  check("tudo fechado", eq(title, "Tudo fechado") && houseState(c, true) == House::Closed);

  c.windowsOpen = 1;
  houseText(c, true, title, sizeof(title), detail, sizeof(detail));
  check("uma janela aberta", eq(title, "1 janela aberta") && houseState(c, true) == House::Open);

  c.gatesOpen = 1; c.windowsOpen = 2;
  houseText(c, true, title, sizeof(title), detail, sizeof(detail));
  check("portao e janelas", eq(title, "Portão + 2 janelas"));

  HouseCounts u; u.total = 4; u.unknown = 1;
  houseText(u, true, title, sizeof(title), detail, sizeof(detail));
  check("sem leitura nao vira fechado", eq(title, "Sem leitura") &&
        houseState(u, true) == House::Unknown);

  houseText(c, false, title, sizeof(title), detail, sizeof(detail));
  check("cache nao afirma estado", eq(title, "Dados em cache") &&
        houseState(c, false) == House::Stale);

  lightsText(1, 4, 4, true, title, sizeof(title), detail, sizeof(detail));
  check("uma luz acesa", eq(title, "1 acesa") && eq(detail, "de 4 na sala"));
  lightsText(0, 4, 4, true, title, sizeof(title), detail, sizeof(detail));
  check("luzes apagadas", eq(title, "Apagadas"));
  lightsText(0, 0, 4, true, title, sizeof(title), detail, sizeof(detail));
  check("luz sem leitura", eq(title, "Sem leitura"));
  lightsText(2, 4, 4, false, title, sizeof(title), detail, sizeof(detail));
  check("luz em cache", eq(title, "Em cache"));

  equipmentText(true, true, false, true, true, title, sizeof(title));
  check("pc e tv ligados", eq(title, "PC e TV ligados"));
  equipmentText(true, false, false, true, true, title, sizeof(title));
  check("so pc ligado", eq(title, "PC ligado"));
  equipmentText(false, false, false, true, true, title, sizeof(title));
  check("tudo desligado", eq(title, "Tudo desligado"));
  equipmentText(false, false, false, false, true, title, sizeof(title));
  check("equipamento sem leitura", eq(title, "Sem leitura"));
  equipmentText(true, true, false, true, false, title, sizeof(title));
  check("equipamento em cache", eq(title, "Em cache"));

  std::printf("falhas: %d\n", failures);
  return failures ? 1 : 0;
}
