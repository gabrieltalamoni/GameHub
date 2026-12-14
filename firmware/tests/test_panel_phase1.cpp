// Testes de host dos rótulos da Fase 1 na Guition (PanelPhase1.h).
// Uso: compilar com g++ -std=c++17 -I firmware/Painel e executar o binário.
#include <cstdio>
#include <cstring>
#include "PanelPhase1.h"

using namespace panelphase1;
static int failures = 0;
static void check(const char* name, bool ok) {
  std::printf("  %s %s\n", ok ? "PASSOU" : "FALHOU", name);
  if (!ok) failures++;
}
static bool labelIs(bool p, bool e, bool o, bool pa, const char* want) {
  return std::strcmp(adaptiveLabel(p, e, o, pa), want) == 0;
}

int main() {
  check("sem bloco: sem leitura", labelIs(false, true, true, false, "sem leitura"));
  check("desligada vence pausa/observacao", labelIs(true, false, true, true, "desligada"));
  check("pausada vence observacao", labelIs(true, true, true, true, "pausada"));
  check("observacao e o padrao seguro", labelIs(true, true, true, false, "em observação"));
  check("ativa so sem observacao nem pausa", labelIs(true, true, false, false, "ativa"));
  check("alvo plausivel", targetOk(70, 4000) && targetOk(0, 1000) && targetOk(100, 10000));
  check("alvo fora da faixa recusado",
        !targetOk(-1, 4000) && !targetOk(101, 4000) &&
        !targetOk(70, 999) && !targetOk(70, 10001) && !targetOk(0, 0));
  std::printf("%s (%d falhas)\n", failures ? "FALHOU" : "OK", failures);
  return failures ? 1 : 0;
}
