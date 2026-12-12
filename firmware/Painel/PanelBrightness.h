// GameHub Guition — brilho da tela: cena, descanso e ajuste manual.
//
// Regras (item 3 das melhorias da Guition):
//   - Cena de exibição: o backlight segue o brilho da cena atual vinda do Pi
//     (5–100 no documento), com piso de 10% para a tela nunca parecer
//     desligada. Sem cena ou sem brilho publicado, vale o brilho configurado
//     nas Configurações (cfgS.bright).
//   - Ajuste manual vence: quem ajusta o brilho nas Configurações manda até
//     a próxima troca de cena (id ou brilho da cena mudarem). A troca de cena
//     limpa o ajuste manual e o brilho da nova cena passa a valer.
//   - Descanso (relógio com clima): reduz para no máximo 20% (12% de
//     madrugada, 0h–5h), nunca acima do brilho vigente e nunca abaixo dele
//     se ele já estiver menor. Ao sair do descanso, volta ao brilho vigente
//     (cena ou manual). O descanso não limpa o ajuste manual.
//   - Transição suave: rampa de 50 pontos percentuais por segundo, avançada
//     a cada volta do laço sem bloquear toque nem render (80% → 15% leva
//     ~1,3 s).
//
// Código puro (sem Arduino) para ser testável no host:
// firmware/tests/test_panel_brightness.cpp. Quem chama aplica o PWM com
// display.setBrightness() quando tick() devolve um valor novo.
#pragma once
#include <cstdint>

namespace panelbrightness {

// Piso do brilho automático (cena/descanso): abaixo disso a tela parece
// desligada. O ajuste manual pode ir a 5%, como já permitia a configuração.
static constexpr int AUTO_FLOOR = 10;
static constexpr int IDLE_CAP = 20;        // teto no descanso
static constexpr int IDLE_CAP_NIGHT = 12;  // teto no descanso de madrugada
static constexpr int NIGHT_FROM = 0;       // madrugada: 0h até 5h (exclusive)
static constexpr int NIGHT_TO = 5;
static constexpr int RAMP_PER_SECOND = 50; // pontos percentuais por segundo

inline int clampPct(int pct, int lo, int hi) { return pct < lo ? lo : (pct > hi ? hi : pct); }

// Brilho da cena com piso de segurança. scenePct < 0 = cena sem brilho
// publicado (Pi antigo): devolve -1 e quem chama usa o configurado.
inline int sceneTarget(int scenePct) {
  if (scenePct < 0) return -1;
  return clampPct(scenePct, AUTO_FLOOR, 100);
}

// Teto do descanso conforme a hora local. hour < 0 = hora desconhecida:
// usa o teto comum, sem presumir madrugada.
inline int idleCap(int hour) {
  return (hour >= NIGHT_FROM && hour < NIGHT_TO) ? IDLE_CAP_NIGHT : IDLE_CAP;
}

// Alvo no descanso: no máximo o teto, mas nunca acima do brilho vigente
// (se a cena/manual já estão em 15%, o descanso não clareia para 20%).
inline int idleTarget(int currentTarget, int hour) {
  int cap = idleCap(hour);
  return currentTarget < cap ? currentTarget : cap;
}

struct Controller {
  float current = 80.0f;   // brilho aplicado agora (%)
  int target = 80;         // brilho alvo (%)
  bool manual = false;     // ajuste manual vigente (vence a cena)
  int manualPct = 80;
  uint32_t lastTickAt = 0;
  bool started = false;
};

inline void init(Controller& c, int pct, uint32_t now) {
  c.current = (float)clampPct(pct, 1, 100);
  c.target = clampPct(pct, 1, 100);
  c.manual = false;
  c.manualPct = c.target;
  c.lastTickAt = now;
  c.started = true;
}

// Ajuste manual nas Configurações: vence a cena até a próxima troca dela.
inline void setManual(Controller& c, int pct) {
  c.manual = true;
  c.manualPct = clampPct(pct, 1, 100);
}

// Recalcula o alvo. sceneChanged = id ou brilho da cena atual mudaram desde
// a última chamada (limpa o ajuste manual). scenePct < 0 = sem brilho de
// cena. basePct = brilho configurado. hour = hora local 0–23 ou -1.
inline int update(Controller& c, int basePct, int scenePct, bool sceneChanged,
                  bool idle, int hour) {
  if (sceneChanged) c.manual = false;
  int scene = sceneTarget(scenePct);
  int vigente = c.manual ? c.manualPct
                         : (scene >= 0 ? scene : clampPct(basePct, 1, 100));
  c.target = idle ? idleTarget(vigente, hour) : vigente;
  return c.target;
}

// Avança a rampa até o alvo. Devolve o PWM 0–255 a aplicar, ou -1 se o
// valor aplicado não mudou neste passo. dt é limitado para uma pausa longa
// do laço (render, rede) não virar salto seco.
inline int tick(Controller& c, uint32_t now) {
  if (!c.started) init(c, c.target, now);
  int32_t dt = (int32_t)(now - c.lastTickAt);
  c.lastTickAt = now;
  if (dt < 0) dt = 0;
  if (dt > 100) dt = 100;
  float before = c.current;
  float step = (float)RAMP_PER_SECOND * (float)dt / 1000.0f;
  if (c.current < (float)c.target) {
    c.current += step;
    if (c.current > (float)c.target) c.current = (float)c.target;
  } else if (c.current > (float)c.target) {
    c.current -= step;
    if (c.current < (float)c.target) c.current = (float)c.target;
  }
  int pwmBefore = (int)(before * 255.0f / 100.0f + 0.5f);
  int pwm = (int)(c.current * 255.0f / 100.0f + 0.5f);
  return pwm != pwmBefore ? pwm : -1;
}

inline int currentPct(const Controller& c) { return (int)(c.current + 0.5f); }

}  // namespace panelbrightness
