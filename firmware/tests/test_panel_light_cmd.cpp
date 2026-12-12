// Testes de host do comando de luz otimista/coalescido (PanelLightCmd.h).
// Uso: compilar com g++ -std=c++17 -I firmware/Painel e executar o binário.
#include <cstdio>
#include "PanelLightCmd.h"

using namespace panellightcmd;
static int failures = 0;
static void check(const char* name, bool ok) {
  std::printf("  %s %s\n", ok ? "PASSOU" : "FALHOU", name);
  if (!ok) failures++;
}

int main() {
  const State on70{true, 70, 255, 170, 90};
  const State off{false, 70, 255, 170, 90};

  // Leitura: fresca comanda, cache recente comanda, sem leitura não,
  // Pi offline não (mesmo com stale), cache velho declarado não.
  check("leitura fresca comanda", canCommand(readingOf(true, true, false, -1, true, true)));
  check("stale recente comanda (caso do relato)",
        readingOf(true, false, true, 20, true, true) == Reading::Stale &&
        canCommand(readingOf(true, false, true, 20, true, true)));
  check("stale sem idade declarada comanda", canCommand(readingOf(true, true, true, -1, true, true)));
  check("ok=false sem stale nao comanda", !canCommand(readingOf(true, false, false, -1, true, true)));
  check("nunca houve leitura nao comanda", !canCommand(readingOf(false, false, false, -1, true, true)));
  check("Pi offline nao comanda nem com stale", !canCommand(readingOf(true, false, true, 5, false, false)));
  check("dado nao atual nao comanda", !canCommand(readingOf(true, true, false, -1, false, true)));
  check("cache velho declarado nao comanda",
        !canCommand(readingOf(true, false, true, STALE_MAX_AGE_S + 1, true, true)));
  check("cache retido dentro da janela", retainCache(true, 1000, 1000 + RETAIN_MS));
  check("cache retido fora da janela nao", !retainCache(true, 1000, 1000 + RETAIN_MS + 1));
  check("sem conhecido anterior nao retem", !retainCache(false, 1000, 2000));

  // Otimista + coalescência de +/− rápidos: um comando final só.
  Pending p;
  touchBri(p, 80, 10000, 1, on70);
  check("pretendido imediato sem confirmar", p.active && p.intended.on && p.intended.bri == 80 &&
        sealOf(p.phase, p.lastTouchAt, 10000) == 1);
  check("nao envia antes da janela", !dueToSend(p, 10000 + COALESCE_MS - 1));
  touchBri(p, 90, 10200, 2, on70);
  touchBri(p, 100, 10400, 3, on70);
  check("toques seguidos acumulam e adiam", p.intended.bri == 100 && !dueToSend(p, 10400 + 399) &&
        dueToSend(p, 10400 + COALESCE_MS));
  check("base continua a de antes da sequencia", p.base.bri == 70);
  markQueued(p);
  check("enfileirado nao reenvia", !dueToSend(p, 20000));
  markStarted(p, 3, 11000);
  check("selo vira aguardando apos alguns segundos",
        sealOf(p.phase, p.lastTouchAt, 10400 + SEAL_WAIT_MS) == 2);
  check("retorno atrasado de outro seq ignorado",
        onReply(p, 2, false, false, false, 12000) == Event::None && p.active);
  // Servidor antigo: ok final confirma.
  check("servidor antigo ok confirma", onReply(p, 3, true, false, false, 15000) == Event::Confirmed &&
        !p.active && sealOf(p.phase, 0, 15000) == 0);

  // Falha de verdade reverte.
  touchOn(p, false, 20000, 4, on70);
  check("desligar pretendido imediato", p.active && !p.intended.on && p.cmdOn && !p.cmdBri);
  markQueued(p); markStarted(p, 4, 20500);
  check("erro reverte", onReply(p, 4, false, false, false, 21000) == Event::Reverted && !p.active);

  // Servidor novo: aceito não confirma; estado seguinte que confere, sim.
  touchBri(p, 40, 30000, 5, on70);
  markQueued(p); markStarted(p, 5, 30500);
  check("aceito nao afirma confirmado",
        onReply(p, 5, true, true, false, 30800) == Event::None && p.active &&
        p.phase == Phase::Accepted && sealOf(p.phase, p.lastTouchAt, 30800) == 2);
  const State still70{true, 70, 255, 170, 90};
  const State now41{true, 41, 255, 170, 90};  // arredondamento do aparelho
  check("leitura stale nao confirma nem reverte",
        observe(p, now41, Reading::Stale, 32000) == Event::None && p.active);
  check("contradicao na graca nao reverte",
        observe(p, still70, Reading::Fresh, 30800 + CONTRADICT_GRACE_MS - 1) == Event::None && p.active);
  check("estado que confere confirma", observe(p, now41, Reading::Fresh, 34000) == Event::Confirmed &&
        !p.active);

  // Aceito mas estado seguinte contradiz duas vezes após a graça: reverte.
  touchOn(p, true, 40000, 6, off);
  markQueued(p); markStarted(p, 6, 40400);
  onReply(p, 6, true, true, false, 40600);
  check("primeira contradicao apos graca segura",
        observe(p, off, Reading::Fresh, 40600 + CONTRADICT_GRACE_MS) == Event::None && p.active);
  check("segunda contradicao reverte",
        observe(p, off, Reading::Fresh, 40600 + CONTRADICT_GRACE_MS + 5000) == Event::Reverted && !p.active);

  // Confirmado explícito do servidor novo encerra na resposta.
  touchColor(p, "teal", 0, 180, 170, 50000, 7, on70);
  check("cor pretendida imediata", p.intended.g == 180 && p.cmdColor);
  markQueued(p); markStarted(p, 7, 50400);
  check("confirmed explicito confirma",
        onReply(p, 7, true, true, true, 50600) == Event::Confirmed && !p.active);

  // Desligar substitui brilho/cor ainda não enviados.
  touchBri(p, 90, 60000, 8, on70);
  touchColor(p, "roxo", 140, 0, 255, 60100, 9, on70);
  touchOn(p, false, 60200, 10, on70);
  check("desligar descarta bri/cor pendentes", !p.cmdBri && !p.cmdColor && !p.intended.on &&
        dueToSend(p, 60200 + COALESCE_MS));
  clear(p);

  // Timeouts: sem resposta, aceito sem confirmação, preso na fila.
  touchBri(p, 60, 70000, 11, on70);
  markQueued(p); markStarted(p, 11, 70400);
  check("sem resposta dentro do prazo segura", tick(p, 70400 + REPLY_TIMEOUT_MS - 1) == Event::None);
  check("timeout de resposta reverte", tick(p, 70400 + REPLY_TIMEOUT_MS) == Event::Reverted && !p.active);
  touchBri(p, 60, 110000, 12, on70);
  markQueued(p); markStarted(p, 12, 110400);
  onReply(p, 12, true, true, false, 110600);
  check("aceito sem confirmacao reverte no timeout",
        tick(p, 110600 + CONFIRM_TIMEOUT_MS) == Event::Reverted && !p.active);
  touchOn(p, false, 200000, 13, on70);
  markQueued(p);  // nunca começou (fila presa)
  check("preso na fila reverte no timeout",
        tick(p, 200000 + QUEUE_TIMEOUT_MS) == Event::Reverted && !p.active);

  // Toque novo após envio vira sequência nova sobre o pretendido.
  touchBri(p, 80, 300000, 14, on70);
  markQueued(p); markStarted(p, 14, 300400);
  touchBri(p, 90, 301000, 15, on70);
  check("toque apos envio coalesce de novo", p.phase == Phase::Coalescing &&
        p.intended.bri == 90 && p.base.bri == 80 && dueToSend(p, 301000 + COALESCE_MS));
  check("retorno do comando anterior ignorado",
        onReply(p, 14, false, false, false, 301500) == Event::None && p.active);
  clear(p);

  // Virada do millis não quebra janela nem timeout.
  touchBri(p, 55, 0xFFFFFF00u, 16, on70);
  check("coalescencia atravessa virada", dueToSend(p, 0xFFFFFF00u + COALESCE_MS));
  markQueued(p); markStarted(p, 16, 200);
  check("timeout atravessa virada", tick(p, 200 + REPLY_TIMEOUT_MS) == Event::Reverted);

  std::printf(failures ? "FALHAS: %d\n" : "TODOS OS TESTES PASSARAM\n", failures);
  return failures ? 1 : 0;
}
