// Testes de host da confirmação visual (destaque de toque e comando pendente).
// Uso: compilar com g++ -std=c++17 -I firmware/Painel e executar o binário.
#include <cstdio>
#include "PanelFeedback.h"

using namespace panelfeedback;
static int failures = 0;
static void check(const char* name, bool ok) {
  std::printf("  %s %s\n", ok ? "PASSOU" : "FALHOU", name);
  if (!ok) failures++;
}

int main() {
  const Rect rect{100, 200, 220, 64};

  Press press;
  check("sem toque, sem destaque", !pressVisible(press, 1000, false));
  startPress(press, rect, 1000);
  check("destaque visivel ao tocar", pressVisible(press, 1000, true));
  check("destaque fica enquanto o dedo esta na tela", pressVisible(press, 5000, true));
  check("destaque fica logo apos soltar", pressVisible(press, 1000 + PRESS_MS - 1, false));
  check("destaque expira no timeout", pressExpired(press, 1000 + PRESS_MS, false));
  check("expirado nao fica visivel", !pressVisible(press, 1000 + PRESS_MS, false));
  clearPress(press);
  check("quadro completo apaga o destaque", !press.active && !pressExpired(press, 99999, false));
  startPress(press, {0, 0, 0, 0}, 1000);
  check("retangulo vazio nao destaca", !press.active);
  startPress(press, rect, 0xFFFFFF00u);
  check("destaque atravessa a virada do millis", pressVisible(press, 100, false));
  check("destaque expira depois da virada", pressExpired(press, 100 + PRESS_MS, false));

  Pending pending;
  check("sem comando, sem selo", !pendingVisible(pending, 1000));
  startPending(pending, rect, 10000);
  uint32_t seq = pending.seq;
  check("selo visivel ao enviar", pendingVisible(pending, 10000));
  check("selo visivel durante comando BLE lento", pendingVisible(pending, 10000 + 10000));
  check("selo expira no timeout padrao", pendingExpired(pending, 10000 + PENDING_MS));
  check("expirado nao fica visivel", !pendingVisible(pending, 10000 + PENDING_MS));
  check("retorno de outro comando nao encerra", !finishPending(pending, seq + 1) && pending.active);
  check("retorno do comando encerra", finishPending(pending, seq) && !pending.active);
  check("encerrar de novo nao faz nada", !finishPending(pending, seq));

  startPending(pending, rect, 0, 100000);   // job de console: timeout maior
  check("job longo nao expira no timeout padrao", pendingVisible(pending, PENDING_MS + 1));
  check("job longo expira no timeout dele", pendingExpired(pending, 100000));
  check("encerrar sem seq encerra qualquer um", finishPending(pending) && !pending.active);

  startPending(pending, rect, 5000, 0);     // timeout zero volta ao padrao
  check("timeout zero usa o padrao", pending.timeoutMs == PENDING_MS);
  check("pontinhos comecam em zero", pendingDots(pending, 5000) == 0);
  check("pontinhos avancam a cada 500 ms", pendingDots(pending, 5500) == 1 && pendingDots(pending, 6000) == 2);
  check("pontinhos giram", pendingDots(pending, 6500) == 0);
  startPending(pending, rect, 0xFFFFFF00u);
  check("pendente atravessa a virada do millis", pendingVisible(pending, 100));
  check("pontinhos depois da virada", pendingDots(pending, 100) == 0);

  std::printf(failures ? "FALHAS: %d\n" : "TODOS OS TESTES PASSARAM\n", failures);
  return failures ? 1 : 0;
}
