// GameHub Guition — resumo da Fase 1 (energia estimada + luz adaptativa)
// na página Casa do Persona, somente leitura. Lógica pura dos rótulos,
// testável no host (firmware/tests/test_panel_phase1.cpp); os números vêm
// dos blocos energy_estimate/adaptive_lights do /api/panel e nunca são
// inventados na placa: bloco ausente = "sem leitura".
#pragma once

namespace panelphase1 {

// Estado da luz adaptativa em uma palavra, na ordem que importa para o
// dono: sem bloco, desligada, pausada, observação (padrão seguro: calcula
// sem comandar) ou ativa.
inline const char* adaptiveLabel(bool present, bool enabled, bool observeOnly,
                                 bool paused) {
  if (!present) return "sem leitura";
  if (!enabled) return "desligada";
  if (paused) return "pausada";
  if (observeOnly) return "em observação";
  return "ativa";
}

// Alvo publicado é plausível? Brilho 0-100 e temperatura 1000-10000 K;
// fora disso a tela mostra "—" em vez de número inventado/quebrado.
inline bool targetOk(int bri, int tempK) {
  return bri >= 0 && bri <= 100 && tempK >= 1000 && tempK <= 10000;
}

}  // namespace panelphase1
