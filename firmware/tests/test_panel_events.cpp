// Testes de host dos eventos por long-polling e do token de comando,
// simulando relógio e respostas do Pi (evento dispara busca, reconexão com
// recuo crescente, reserva periódica, prioridade de comando/OTA, frescor).
// Uso: compilar com g++ -std=c++17 -I firmware/Painel e executar o binário.
#include <cstdio>
#include <cstring>
#include "PanelEvents.h"
#include "PanelOffline.h"

using namespace panelevents;
static int failures = 0;
static void check(const char* name, bool ok) {
  std::printf("  %s %s\n", ok ? "PASSOU" : "FALHOU", name);
  if (!ok) failures++;
}

int main() {
  // Token: só envia quando provisionado (valor fictício).
  check("sem token nao envia cabecalho", !shouldSendToken("") && !shouldSendToken(nullptr));
  check("com token envia cabecalho", shouldSendToken("token-ficticio"));
  check("cabecalho e X-GameHub-Token", std::strcmp(TOKEN_HEADER, "X-GameHub-Token") == 0);
  // Identificação p/ o Pi aprender o IP da Guition (OTA pelo navegador).
  check("cabecalho de painel e X-GameHub-Panel: guition",
        std::strcmp(PANEL_HEADER, "X-GameHub-Panel") == 0 &&
        std::strcmp(PANEL_ID, "guition") == 0);

  // Parse da resposta de /api/events/wait.
  long v = -9; bool changed = false;
  check("parse changed", parseWait("{\"changed\": true, \"t\": 1, \"version\": 7}", v, changed) && v == 7 && changed);
  check("parse timeout", parseWait("{\"changed\":false,\"version\":7}", v, changed) && v == 7 && !changed);
  check("parse lixo falha", !parseWait("<html>404</html>", v, changed) && !parseWait(nullptr, v, changed));
  check("parse incompleto falha", !parseWait("{\"version\": 3}", v, changed));

  // Simulação: placa liga, sincroniza, evento dispara busca imediata.
  Tracker t;
  uint32_t now = 100000;
  check("comeca sem canal: reserva de 5 s", reserveMs(t.healthy, false) == 5000);
  check("pode esperar com wifi e sem comando/OTA", shouldWait(t, now, true, false, false));
  check("primeira resposta busca e sincroniza", onResult(t, Outcome::Changed, 3, now) && t.seen == 3);
  check("canal sao: reserva de 45 s", t.healthy && reserveMs(t.healthy, false) == 45000);
  check("monitores rapidos vencem a reserva", reserveMs(t.healthy, true) == 1000);

  // 10 s sem mudança: sem busca, mas frescor renovado (comando liberado
  // mesmo com /api/panel de 40 s atrás, dentro do limiar de 15 s do vivo).
  now += 10000;
  check("timeout nao busca", !onResult(t, Outcome::Timeout, 3, now));
  check("timeout renova frescor", t.aliveAt == now);

  // Mudança anunciada: busca já; frescor NÃO renova antes da leitura nova.
  uint32_t aliveBefore = t.aliveAt;
  now += 4000;
  check("evento dispara busca", onResult(t, Outcome::Changed, 4, now) && t.seen == 4);
  check("evento nao renova frescor antes de buscar", t.aliveAt == aliveBefore);
  check("anuncio repetido nao busca de novo", !onResult(t, Outcome::Changed, 4, now + 1000));

  // Prioridade: comando ou OTA em andamento impede/aborta a espera.
  check("comando em andamento impede espera", !shouldWait(t, now, true, false, true));
  check("OTA impede espera", !shouldWait(t, now, true, true, false));
  check("sem wifi impede espera", !shouldWait(t, now, false, false, false));
  check("aborto nao conta falha nem busca", !onResult(t, Outcome::Aborted, 4, now) && t.failures == 0 && t.healthy);
  check("aborto respeita pausa curta", !shouldWait(t, now + 500, true, false, false) &&
        shouldWait(t, now + ABORT_RETRY_MS, true, false, false));

  // Pi cai: falhas com recuo crescente, reserva volta a 5 s (hoje).
  now += 2000;
  check("falha nao busca e derruba saude", !onResult(t, Outcome::Failed, 4, now) && !t.healthy);
  check("sem canal reserva volta a 5 s", reserveMs(t.healthy, false) == 5000);
  check("recuo 1 s apos 1a falha", t.nextTryAt == now + 1000 && !shouldWait(t, now + 999, true, false, false));
  now = t.nextTryAt;
  onResult(t, Outcome::Failed, 4, now);
  check("recuo 2 s apos 2a falha", t.nextTryAt == now + 2000);
  check("recuo cresce ate o teto", backoffMs(3) == 4000 && backoffMs(6) == 30000 && backoffMs(20) == 30000);

  // Pi volta com versão nova: reconecta, busca o que mudou e reserva 45 s.
  now = t.nextTryAt;
  check("reconexao com mudanca busca", onResult(t, Outcome::Changed, 9, now) && t.seen == 9);
  check("reconexao zera falhas e volta a reserva longa",
        t.failures == 0 && t.healthy && reserveMs(t.healthy, false) == 45000);

  // Reserva periódica: mesmo sem evento, 45 s desde a última busca vencem
  // (a netTask compara millis()-lastFetch com reserveMs).
  check("reserva vence em 45 s", RESERVE_MS == 45000 && WAIT_TIMEOUT_S == 10);
  check("timeout do long-poll abaixo do frescor de 15 s", WAIT_TIMEOUT_S * 1000 < 15000);

  // Virada do millis(): recuo continua respeitado.
  Tracker w; w.nextTryAt = 0xFFFFFF00u;
  check("virada do millis nao libera cedo", !shouldWait(w, 0xFFFFFE80u, true, false, false));
  check("virada do millis libera na hora", shouldWait(w, 0x00000100u, true, false, false));

  // Oscilação online/offline (defeito após a OTA de eventos): painel só na
  // reserva de 45 s e eventos saudáveis a cada 10 s nunca declaram offline,
  // e o dado continua atual porque "sem mudança" prova o cache.
  {
    Tracker ev; paneloffline::Tracker off;
    uint32_t panelAt = 1000000, t0 = panelAt;
    onResult(ev, Outcome::Changed, 1, panelAt);
    paneloffline::noteSuccess(off, panelAt);
    bool everOffline = false, everStale = false;
    for (uint32_t now = t0; now <= t0 + 180000; now += 1000) {
      if (now > t0 && (now - t0) % 10000 == 0)
        onResult(ev, Outcome::Timeout, 1, now);      // eventos a cada 10 s
      if (now > t0 && (now - t0) % 45000 == 0) panelAt = now;  // reserva
      bool alive = paneloffline::serverAlive(panelAt, ev.lastOkAt, now);
      bool current = paneloffline::dataCurrent(panelAt, ev.aliveAt, now);
      paneloffline::observe(off, now, true, 0, alive,
                            panelAt > ev.lastOkAt ? panelAt : ev.lastOkAt);
      everOffline = everOffline || off.offline || !alive;
      everStale = everStale || !current;
    }
    check("eventos 10 s + painel 45 s nunca offline", !everOffline);
    check("eventos sem mudanca mantem dado atual", !everStale);

    // Servidor vivo com dado em cache: evento anunciou mudança (lastOkAt
    // anda, aliveAt não) e o painel ainda não voltou. Online, sem offline,
    // mas dado não é atual.
    uint32_t changedAt = t0 + 190000;
    onResult(ev, Outcome::Changed, 2, changedAt);
    check("mudanca anunciada mantem servidor vivo",
          paneloffline::serverAlive(panelAt, ev.lastOkAt, changedAt + 6000));
    check("mudanca anunciada nao finge dado atual",
          !paneloffline::dataCurrent(panelAt, ev.aliveAt, changedAt + 6000));
    check("cache com servidor vivo nao declara offline",
          !paneloffline::observe(off, changedAt + 6000, true, 1, true, ev.lastOkAt) &&
          !off.offline);

    // Os dois canais falhando: declara offline após o limiar, sem piscar
    // numa falha isolada, e a recuperação limpa uma vez só.
    uint32_t failAt = changedAt + 20000;  // último sucesso já envelheceu
    onResult(ev, Outcome::Failed, 2, failAt);
    check("falha isolada dos dois canais nao declara",
          !paneloffline::observe(off, failAt, true, 1, false, ev.lastOkAt) &&
          !off.offline);
    check("dois canais falhando declara offline",
          paneloffline::observe(off, failAt + 5000, true, 2, false, ev.lastOkAt) &&
          off.offline && off.cause == paneloffline::Cause::Pi);
    check("continuar falhando nao pisca",
          !paneloffline::observe(off, failAt + 10000, true, 3, false, ev.lastOkAt));
    uint32_t backAt = failAt + 20000;
    onResult(ev, Outcome::Timeout, 2, backAt);
    check("recuperacao pelos eventos limpa offline",
          paneloffline::observe(off, backAt, true, 2,
                                paneloffline::serverAlive(panelAt, ev.lastOkAt, backAt),
                                ev.lastOkAt) && !off.offline);
    check("recuperado nao pisca de volta",
          !paneloffline::observe(off, backAt + 5000, true, 0, true, ev.lastOkAt) &&
          !off.offline);
    check("comando exige dado atual, nao so servidor vivo",
          paneloffline::commandsAllowed(off, true, true, true) &&
          !paneloffline::commandsAllowed(off, true, true, false));
  }

  std::printf(failures ? "FALHOU: %d\n" : "TODOS PASSARAM\n", failures);
  return failures ? 1 : 0;
}
