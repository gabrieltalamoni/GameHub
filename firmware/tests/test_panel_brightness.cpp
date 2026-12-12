// Testes de host do brilho da tela (cena, descanso, manual e rampa).
// Uso: compilar com g++ -std=c++17 -I firmware/Painel e executar o binário.
#include <cstdio>
#include "PanelBrightness.h"

using namespace panelbrightness;
static int failures = 0;
static void check(const char* name, bool ok) {
  std::printf("  %s %s\n", ok ? "PASSOU" : "FALHOU", name);
  if (!ok) failures++;
}

int main() {
  // Cena: piso de segurança e ausência de brilho publicado.
  check("cena comum vale como esta", sceneTarget(35) == 35);
  check("cena no minimo do documento sobe ao piso", sceneTarget(5) == AUTO_FLOOR);
  check("cena acima de 100 limita", sceneTarget(500) == 100);
  check("sem brilho publicado nao inventa", sceneTarget(-1) == -1);

  // Descanso: teto comum, madrugada e nunca clarear.
  check("descanso de dia limita a 20", idleTarget(80, 14) == IDLE_CAP);
  check("descanso de madrugada limita a 12", idleTarget(80, 2) == IDLE_CAP_NIGHT);
  check("descanso as 5h ja e teto comum", idleTarget(80, 5) == IDLE_CAP);
  check("descanso nao clareia brilho ja baixo", idleTarget(15, 14) == 15);
  check("hora desconhecida usa teto comum", idleTarget(80, -1) == IDLE_CAP);

  Controller c;
  init(c, 80, 0);
  check("sem cena vale o configurado", update(c, 80, -1, false, false, 14) == 80);
  check("cena ambient escurece", update(c, 80, 35, true, false, 14) == 35);
  check("mesma cena mantem o brilho dela", update(c, 80, 35, false, false, 14) == 35);
  check("descanso reduz sobre a cena", update(c, 80, 35, false, true, 14) == 20);
  check("sair do descanso volta a cena", update(c, 80, 35, false, false, 14) == 35);
  check("descanso de madrugada reduz mais", update(c, 80, 35, false, true, 3) == 12);

  // Manual vence a cena até a próxima troca dela; descanso não limpa.
  setManual(c, 60);
  check("manual vence a cena", update(c, 80, 35, false, false, 14) == 60);
  check("descanso reduz sobre o manual", update(c, 80, 35, false, true, 14) == 20);
  check("manual continua apos o descanso", update(c, 80, 35, false, false, 14) == 60);
  check("troca de cena limpa o manual", update(c, 80, 80, true, false, 14) == 80 && !c.manual);
  check("cena sem brilho volta ao configurado", update(c, 70, -1, true, false, 14) == 70);
  setManual(c, 5);
  check("manual pode ir abaixo do piso automatico", update(c, 70, 80, false, false, 14) == 5);
  check("descanso nao clareia manual baixo", update(c, 70, 80, false, true, 3) == 5);

  // Rampa: suave, sem salto, chega ao alvo e para.
  init(c, 80, 1000);
  update(c, 80, 15, true, false, 14);
  int pwm = tick(c, 1000);
  check("primeiro passo sem tempo nao muda", pwm == -1 && currentPct(c) == 80);
  pwm = tick(c, 1100);  // 100 ms a 50 pontos/s = 5 pontos
  check("rampa anda 5 pontos em 100 ms", currentPct(c) == 75 && pwm == 191);
  tick(c, 1200);
  check("rampa continua descendo", currentPct(c) == 70);
  for (uint32_t t = 1300; t <= 3000; t += 100) tick(c, t);
  check("rampa chega ao alvo", currentPct(c) == 15);
  check("no alvo nao muda mais", tick(c, 4000) == -1);
  update(c, 80, -1, true, false, 14);  // volta ao configurado: sobe
  tick(c, 4100);
  check("rampa sobe de volta", currentPct(c) == 20);
  // Pausa longa do laço não vira salto: dt limitado a 100 ms.
  tick(c, 4100 + 60000);
  check("pausa longa nao salta", currentPct(c) == 25);
  // Virada do millis não quebra a rampa.
  init(c, 80, 0xFFFFFF00u);
  update(c, 80, 20, true, false, 14);
  tick(c, 100);
  check("rampa atravessa a virada do millis", currentPct(c) < 80 && currentPct(c) >= 70);

  std::printf(failures ? "FALHAS: %d\n" : "TODOS OS TESTES PASSARAM\n", failures);
  return failures ? 1 : 0;
}
