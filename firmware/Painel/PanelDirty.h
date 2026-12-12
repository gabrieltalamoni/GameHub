// GameHub Guition — assinatura dos dados do Pi para redesenho parcial.
//
// O painel busca /api/panel a cada 5 s e, antes, redesenhava a tela inteira a
// cada resposta, mesmo quando nada visível tinha mudado. Cada quadro custa
// ~180-390 ms e bloqueia a leitura do toque nesse intervalo.
//
// panelDataSignature() resume o JSON recebido ignorando os campos voláteis
// que mudam sem mudar a tela:
//   "t"          (relógio do Pi, só no nível raiz)
//   "at"         (carimbos de coleta: clima, casa, gráficos, consoles)
//   "sampled_at" (amostra das métricas do PC; os valores em si contam)
//   "token"      (segredo de reinício do Pi; nunca é exibido)
// Todo o resto entra na assinatura, inclusive contagens regressivas
// (remaining_seconds), para a tela continuar atualizando quando precisa.
// Se a assinatura não mudou, o quadro é pulado: os botões da tela atual
// continuam valendo e o relógio de minuto força um quadro por minuto.
//
// Código puro (sem Arduino) para ser testável no host:
// firmware/tests/test_panel_dirty.cpp.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace paneldirty {

inline uint32_t fnv1a(uint32_t h, unsigned char c) { return (h ^ c) * 16777619u; }

inline bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

// Chave cujo valor não muda a tela. "t" só é volátil na raiz: dentro de
// eventos e gráficos ele é dado de verdade.
inline bool volatileKey(const char* key, size_t len, int depth) {
  auto eq = [&](const char* s) { return std::strlen(s) == len && std::memcmp(key, s, len) == 0; };
  if (depth == 1 && eq("t")) return true;
  return eq("at") || eq("sampled_at") || eq("token");
}

// Avança i para depois de uma string JSON (i aponta para a aspa inicial).
inline void skipString(const char* s, size_t n, size_t& i) {
  i++;  // aspa inicial
  while (i < n && s[i] != '"') {
    if (s[i] == '\\' && i + 1 < n) i++;
    i++;
  }
  if (i < n) i++;  // aspa final
}

// Avança i para depois de um valor JSON qualquer.
inline void skipValue(const char* s, size_t n, size_t& i) {
  while (i < n && isSpace(s[i])) i++;
  if (i >= n) return;
  if (s[i] == '"') { skipString(s, n, i); return; }
  if (s[i] == '{' || s[i] == '[') {
    int depth = 0;
    while (i < n) {
      if (s[i] == '"') { skipString(s, n, i); continue; }
      if (s[i] == '{' || s[i] == '[') depth++;
      else if (s[i] == '}' || s[i] == ']') { if (--depth == 0) { i++; return; } }
      i++;
    }
    return;
  }
  while (i < n && s[i] != ',' && s[i] != '}' && s[i] != ']') i++;
}

}  // namespace paneldirty

// Assinatura do corpo de /api/panel. Nunca devolve 0 (0 = "sem assinatura").
inline uint32_t panelDataSignature(const char* json, size_t len) {
  using namespace paneldirty;
  if (!json || !len) return 0;
  uint32_t h = 2166136261u;
  int depth = 0;
  size_t i = 0;
  while (i < len) {
    char c = json[i];
    if (isSpace(c)) { i++; continue; }
    if (c == '"') {
      // String: pode ser chave (seguida de ':') ou valor.
      size_t start = i;
      skipString(json, len, i);
      size_t j = i;
      while (j < len && isSpace(json[j])) j++;
      bool isKey = j < len && json[j] == ':';
      if (isKey && volatileKey(json + start + 1, (i - start >= 2) ? i - start - 2 : 0, depth)) {
        i = j + 1;                 // pula ':' e o valor volátil inteiro
        skipValue(json, len, i);
        continue;
      }
      for (size_t k = start; k < i; k++) h = fnv1a(h, (unsigned char)json[k]);
      continue;
    }
    if (c == '{' || c == '[') depth++;
    else if (c == '}' || c == ']') depth--;
    h = fnv1a(h, (unsigned char)c);
    i++;
  }
  return h | 1u;
}

// O relógio da tela é HH:MM e os textos "há X min" têm granularidade de
// minuto: só vale redesenhar quando o minuto vira (antes o descanso
// redesenhava a cada segundo). Devolve true uma vez por minuto.
inline bool panelMinuteChanged(long nowSeconds, long& lastMinute) {
  if (nowSeconds <= 0) return false;
  long minute = nowSeconds / 60;
  if (minute == lastMinute) return false;
  lastMinute = minute;
  return true;
}
