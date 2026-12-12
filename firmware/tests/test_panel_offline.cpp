// Testes de host do modo offline gracioso (limiar, causa, selo, reconexão).
// Uso: compilar com g++ -std=c++17 -I firmware/Painel e executar o binário.
#include <cstdio>
#include <cstring>
#include "PanelOffline.h"

using namespace paneloffline;
static int failures = 0;
static void check(const char* name, bool ok) {
  std::printf("  %s %s\n", ok ? "PASSOU" : "FALHOU", name);
  if (!ok) failures++;
}
static bool labelIs(const Tracker& t, uint32_t now, const char* expect) {
  char buf[96];
  label(t, now, buf, sizeof(buf));
  return std::strcmp(buf, expect) == 0;
}

int main() {
  Tracker t;
  check("comeca online sem selo", !t.offline && labelIs(t, 1000, ""));
  check("sem leitura fresca nao comanda", !commandsAllowed(t, true, false, 0, 1000));

  // Conectou: leitura fresca libera comando.
  noteSuccess(t, 10000);
  check("sucesso marca online", t.everOnline && !t.offline && t.lastOkAt == 10000);
  check("leitura fresca comanda", commandsAllowed(t, true, true, 10000, 20000));
  check("leitura velha nao comanda", !commandsAllowed(t, true, true, 10000, 26000));

  // Falha isolada não declara offline (sem piscar).
  check("uma falha nao declara offline", !observe(t, 15000, true, 1) && !t.offline);
  check("falha isolada que se resolve nao declara",
        !observe(t, 20000, true, 0) && !t.offline);

  // Duas falhas seguidas com Wi-Fi de pé: offline por Pi, tempo desde o
  // último sucesso (10000), não desde a declaração.
  noteSuccess(t, 30000);
  observe(t, 35000, true, 1);
  check("segunda falha declara offline do Pi",
        observe(t, 40000, true, 2) && t.offline && t.cause == Cause::Pi);
  check("tempo conta da ultima resposta valida", offlineMs(t, 40000) == 10000);
  check("selo com menos de 1 min",
        labelIs(t, 40000, "Sem conexão com o Pi há menos de 1 min · dados em cache"));
  check("selo com minutos",
        labelIs(t, 30000 + 7 * 60000, "Sem conexão com o Pi há 7 min · dados em cache"));
  check("selo com hora cheia",
        labelIs(t, 30000 + 120 * 60000, "Sem conexão com o Pi há 2 h · dados em cache"));
  check("selo com hora e minutos",
        labelIs(t, 30000 + 83 * 60000, "Sem conexão com o Pi há 1 h 23 min · dados em cache"));
  check("offline nao comanda", !commandsAllowed(t, true, false, 30000, 40000));
  check("continuar offline nao muda o selo", !observe(t, 45000, true, 3));

  // Reconexão: sucesso limpa na hora.
  noteSuccess(t, 50000);
  check("reconexao limpa o selo", !t.offline && t.cause == Cause::None &&
        labelIs(t, 50000, ""));
  check("reconectado comanda de novo", commandsAllowed(t, true, true, 50000, 55000));

  // Wi-Fi caído: precisa durar o limiar; causa é Wi-Fi, não Pi.
  check("wifi caido por pouco nao declara", !observe(t, 60000, false, 0) && !t.offline);
  check("wifi caido ate o limiar nao declara",
        !observe(t, 60000 + WIFI_OFFLINE_MS - 1, false, 0) && !t.offline);
  check("wifi caido alem do limiar declara sem wifi",
        observe(t, 60000 + WIFI_OFFLINE_MS, false, 0) && t.offline &&
        t.cause == Cause::Wifi);
  check("selo de wifi com tempo do ultimo sucesso",
        labelIs(t, 50000 + 3 * 60000, "Sem Wi-Fi há 3 min · dados em cache"));
  check("sem wifi nao comanda", !commandsAllowed(t, false, false, 50000, 70000));

  // Wi-Fi volta mas o Pi continua fora: causa vira Pi, tempo não reinicia.
  check("wifi voltou e pi fora troca a causa",
        observe(t, 80000, true, 2) && t.offline && t.cause == Cause::Pi);
  check("tempo nao reinicia na troca de causa", offlineMs(t, 80000) == 30000);
  noteSuccess(t, 90000);
  check("sucesso depois do wifi limpa tudo", !t.offline && !t.failing);

  // Nunca conectou desde o boot: tempo conta da primeira falha e o selo
  // continua honesto (tela de erro com OTA/Configurações acessíveis).
  Tracker boot;
  observe(boot, 5000, true, 1);
  observe(boot, 10000, true, 2);
  check("sem nunca conectar declara offline", boot.offline && !boot.everOnline);
  check("sem nunca conectar o tempo e da primeira falha",
        offlineMs(boot, 10000 + 2 * 60000) == 2 * 60000 + 5000);
  check("sem nunca conectar nao comanda",
        !commandsAllowed(boot, true, false, 0, 20000));

  // Virada de millis() (overflow de 32 bits) não quebra as contas.
  Tracker wrap;
  noteSuccess(wrap, 0xFFFFF000u);
  observe(wrap, 0xFFFFF000u + 5000, true, 1);
  observe(wrap, 0xFFFFF000u + 10000, true, 2);
  check("overflow de millis mantem o tempo",
        wrap.offline && offlineMs(wrap, 0xFFFFF000u + 70000) == 70000);

  std::printf("FALHAS: %d\n", failures);
  return failures ? 1 : 0;
}
