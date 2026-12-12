// Testes de host dos atalhos do descanso e do indicador de portão/janela.
// Uso: compilar com g++ -std=c++17 -I firmware/Painel e executar o binário.
#include <cstdio>
#include <cstring>
#include "PanelIdleAlert.h"

using namespace panelidlealert;
static int failures = 0;
static void check(const char* name, bool ok) {
  std::printf("  %s %s\n", ok ? "PASSOU" : "FALHOU", name);
  if (!ok) failures++;
}
static bool labelIs(const Indicator& ind, const char* expect) {
  char buf[96];
  indicatorLabel(ind, buf, sizeof(buf));
  return std::strcmp(buf, expect) == 0;
}
static Counts counts(int gates, int windows, int unknown = 0, int total = 4) {
  Counts c; c.gatesOpen = gates; c.windowsOpen = windows;
  c.unknown = unknown; c.total = total; return c;
}

int main() {
  // --- Gesto de atalho no descanso ---
  check("cartao esquerdo e Iluminacao",
        zoneAt(LIGHTS_CHIP.x + 10, LIGHTS_CHIP.y + 10) == Shortcut::Lights);
  check("cartao direito e Cameras",
        zoneAt(CAMERAS_CHIP.x + 10, CAMERAS_CHIP.y + 10) == Shortcut::Cameras);
  check("fora dos cartoes nao e atalho", zoneAt(420, 300) == Shortcut::None);
  check("cartoes nao se sobrepoem",
        LIGHTS_CHIP.x + LIGHTS_CHIP.w <= CAMERAS_CHIP.x);

  Gesture g;
  gestureDown(g, LIGHTS_CHIP.x + 100, LIGHTS_CHIP.y + 20, 10000);
  check("toque curto no cartao nao dispara",
        gesturePoll(g, LIGHTS_CHIP.x + 100, LIGHTS_CHIP.y + 20, 10000 + LONG_PRESS_MS - 1) == Shortcut::None);
  check("soltar antes do limiar acorda para o painel", gestureUp(g));

  gestureDown(g, LIGHTS_CHIP.x + 100, LIGHTS_CHIP.y + 20, 20000);
  check("toque longo no cartao abre Iluminacao",
        gesturePoll(g, LIGHTS_CHIP.x + 100, LIGHTS_CHIP.y + 20, 20000 + LONG_PRESS_MS) == Shortcut::Lights);
  check("atalho nao dispara duas vezes",
        gesturePoll(g, LIGHTS_CHIP.x + 100, LIGHTS_CHIP.y + 20, 20000 + LONG_PRESS_MS + 5000) == Shortcut::None);
  check("soltura apos atalho nao acorda de novo", !gestureUp(g));

  gestureDown(g, CAMERAS_CHIP.x + 100, CAMERAS_CHIP.y + 20, 30000);
  check("toque longo no cartao abre Cameras",
        gesturePoll(g, CAMERAS_CHIP.x + 100, CAMERAS_CHIP.y + 20, 30000 + LONG_PRESS_MS) == Shortcut::Cameras);
  gestureUp(g);

  gestureDown(g, 420, 300, 40000);
  check("toque longo fora dos cartoes nao navega",
        gesturePoll(g, 420, 300, 40000 + 5000) == Shortcut::None);
  check("toque longo fora dos cartoes acorda ao soltar", gestureUp(g));

  gestureDown(g, LIGHTS_CHIP.x + 100, LIGHTS_CHIP.y + 20, 50000);
  check("arrastar para longe cancela o atalho",
        gesturePoll(g, LIGHTS_CHIP.x + 100 + MOVE_CANCEL_PX + 40, LIGHTS_CHIP.y + 20, 50000 + LONG_PRESS_MS) == Shortcut::None);
  check("arrastado acorda ao soltar", gestureUp(g));

  gestureDown(g, LIGHTS_CHIP.x + 100, LIGHTS_CHIP.y + 20, 60000);
  check("tremida pequena nao cancela",
        gesturePoll(g, LIGHTS_CHIP.x + 110, LIGHTS_CHIP.y + 28, 60000 + LONG_PRESS_MS) == Shortcut::Lights);
  gestureUp(g);

  // Virada do millis(): down perto do fim, poll depois da virada.
  gestureDown(g, LIGHTS_CHIP.x + 100, LIGHTS_CHIP.y + 20, 0xFFFFF000u);
  check("toque longo atravessa a virada do millis",
        gesturePoll(g, LIGHTS_CHIP.x + 100, LIGHTS_CHIP.y + 20,
                    0xFFFFF000u + LONG_PRESS_MS) == Shortcut::Lights);
  gestureUp(g);

  // --- Contagem a partir das amostras ---
  const Sample samples[] = {{true, true, true},    // portão aberto
                            {true, true, false},   // janela aberta
                            {true, false, false},  // janela fechada
                            {false, true, false}}; // sem leitura: não conta aberto
  Counts c = countSamples(samples, 4);
  check("contagem separa portao, janela e desconhecido",
        c.gatesOpen == 1 && c.windowsOpen == 1 && c.unknown == 1 && c.total == 4);
  check("sem amostras conta zero", countSamples(nullptr, 0).openTotal() == 0);

  // --- Indicador: visibilidade e rótulo ---
  Indicator ind;
  check("sem leitura previa nao mostra", !indicatorVisible(ind) && labelIs(ind, ""));
  indicatorUpdate(ind, counts(0, 0), false, 1000);
  check("offline sem cache nao inventa estado", !indicatorVisible(ind) && !ind.stale);
  check("primeira leitura fresca fechada nao mostra",
        indicatorUpdate(ind, counts(0, 0), true, 2000) && !indicatorVisible(ind));
  check("abrir aparece na hora",
        indicatorUpdate(ind, counts(1, 0), true, 3000) && indicatorVisible(ind) &&
        labelIs(ind, "Portão aberto"));
  check("janela junto soma no rotulo",
        indicatorUpdate(ind, counts(1, 2), true, 4000) &&
        labelIs(ind, "Portão + 2 janelas abertos"));

  // Fechar espera estabilidade: oscilação não pisca o indicador.
  check("fechar nao some na hora",
        !indicatorUpdate(ind, counts(0, 0), true, 5000) && indicatorVisible(ind));
  check("reabrir cancela o fechamento pendente",
        !indicatorUpdate(ind, counts(1, 2), true, 6000) && indicatorVisible(ind));
  indicatorUpdate(ind, counts(0, 0), true, 7000);
  check("fechado instavel continua mostrando",
        !indicatorUpdate(ind, counts(0, 0), true, 7000 + CLOSE_STABLE_MS - 1) &&
        indicatorVisible(ind));
  check("fechado estavel some",
        indicatorUpdate(ind, counts(0, 0), true, 7000 + CLOSE_STABLE_MS) &&
        !indicatorVisible(ind));

  // Oscilação rápida aberto/fechado nunca derruba o indicador.
  indicatorUpdate(ind, counts(0, 1), true, 100000);
  for (int i = 0; i < 5; i++) {
    indicatorUpdate(ind, counts(0, 0), true, 101000 + i * 2000);
    indicatorUpdate(ind, counts(0, 1), true, 102000 + i * 2000);
  }
  check("oscilacao nao pisca", indicatorVisible(ind) && labelIs(ind, "1 janela aberta"));

  // Offline congela como cache, sem afirmar estado atual.
  check("offline marca cache",
        indicatorUpdate(ind, counts(0, 0), false, 200000) && ind.stale &&
        labelIs(ind, "1 janela aberta · cache"));
  check("offline repetido nao muda o desenho",
        !indicatorUpdate(ind, counts(0, 0), false, 260000));
  check("reconexao fresca limpa o cache",
        indicatorUpdate(ind, counts(0, 1), true, 300000) && !ind.stale &&
        labelIs(ind, "1 janela aberta"));

  // Só desconhecidos mudando também espera estabilidade (sem piscar).
  Indicator ind2;
  indicatorUpdate(ind2, counts(0, 1, 0), true, 1000);
  check("desconhecido novo nao troca na hora",
        !indicatorUpdate(ind2, counts(0, 1, 2), true, 2000) && ind2.shown.unknown == 0);
  check("desconhecido estavel entra",
        indicatorUpdate(ind2, counts(0, 1, 2), true, 2000 + CLOSE_STABLE_MS) &&
        ind2.shown.unknown == 2);

  std::printf("FALHAS: %d\n", failures);
  return failures ? 1 : 0;
}
