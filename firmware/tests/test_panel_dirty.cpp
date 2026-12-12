// Testes de host da assinatura de dados (redesenho parcial).
// Uso: compilar com g++ -std=c++17 -I firmware/Painel e executar o binário.
#include <cstdio>
#include <cstring>
#include <string>
#include "PanelDirty.h"

static int failures = 0;
static void check(const char* name, bool ok) {
  std::printf("  %s %s\n", ok ? "PASSOU" : "FALHOU", name);
  if (!ok) failures++;
}
static uint32_t sig(const std::string& s) { return panelDataSignature(s.data(), s.size()); }

int main() {
  const std::string base =
      R"({"t":1796226120,"weather":{"ok":true,"at":1796226000,"city":"Tambaú","now":{"temp":28.5}},)"
      R"("home":[{"kind":"temp","name":"Sala","temp":24.1,"min_at":1796200000}],)"
      R"("events":[{"t":1796220000,"text":"Portão abriu"}],)"
      R"("system":{"can_reboot":true,"token":"segredo-um"},)"
      R"("pc":{"metrics":{"sampled_at":1796226120,"cpu_load":12}}})";

  check("assinatura nao e zero", sig(base) != 0);
  check("mesmo corpo, mesma assinatura", sig(base) == sig(base));

  std::string volatileOnly = base;
  volatileOnly.replace(volatileOnly.find("1796226120"), 10, "1796226125");   // t da raiz
  volatileOnly.replace(volatileOnly.find("1796226000"), 10, "1796226300");   // weather.at
  volatileOnly.replace(volatileOnly.find("segredo-um"), 10, "segredo-2x");   // token
  volatileOnly.replace(volatileOnly.rfind("1796226120"), 10, "1796226125");  // sampled_at
  check("so campos volateis: assinatura igual", sig(volatileOnly) == sig(base));

  std::string tempChanged = base;
  tempChanged.replace(tempChanged.find("24.1"), 4, "24.2");
  check("temperatura mudou: assinatura diferente", sig(tempChanged) != sig(base));

  std::string eventChanged = base;
  eventChanged.replace(eventChanged.find("1796220000"), 10, "1796220300");  // t do evento conta
  check("t de evento conta", sig(eventChanged) != sig(base));

  std::string countdown = R"({"t":1,"pc":{"monitors":{"remaining_seconds":29}}})";
  std::string countdown2 = R"({"t":2,"pc":{"monitors":{"remaining_seconds":28}}})";
  check("contagem regressiva conta", sig(countdown) != sig(countdown2));

  check("espacos nao importam",
        sig("{ \"t\" : 1 , \"a\" : [ 1 , 2 ] }") == sig(R"({"t":999,"a":[1,2]})"));
  check("string com chave volatil dentro nao pula",
        sig(R"({"t":1,"msg":"at: 123, token: x"})") != sig(R"({"t":1,"msg":"at: 124, token: x"})"));
  check("valor volatil objeto e pulado inteiro",
        sig(R"({"a":{"at":{"x":[1,2,{"y":"z"}]},"v":1}})") == sig(R"({"a":{"at":5,"v":1}})"));
  check("corpo vazio devolve zero", panelDataSignature("", 0) == 0);
  check("corpo nulo devolve zero", panelDataSignature(nullptr, 10) == 0);

  long last = -1;
  check("primeiro minuto redesenha", panelMinuteChanged(1796226120, last));
  check("mesmo minuto nao redesenha", !panelMinuteChanged(1796226159, last));
  check("minuto seguinte redesenha", panelMinuteChanged(1796226180, last));
  check("sem relogio nao redesenha", !panelMinuteChanged(0, last));

  std::printf(failures ? "FALHAS: %d\n" : "TODOS OS TESTES PASSARAM\n", failures);
  return failures ? 1 : 0;
}
