#pragma once
// GameHub Guition — lógica pura do futebol Persona (sem Arduino/desenho).
// Escolha do destaque, formatação de placar/linha/detalhe e frescor do
// dado. Quem desenha (PanelPersona.h) converte o FootballMatch do
// Model.h nesta visão leve; os testes de host exercitam só daqui.
#include <cstddef>
#include <cstdio>
#include <cstring>

namespace panelfootball {

struct MatchView {
  const char* league = "";
  const char* home = "";
  const char* away = "";
  const char* status = "";
  int homeGoals = -1, awayGoals = -1, minute = -1;  // -1 = não publicado
  long start = 0;
  bool favorite = false;
};

enum class Kind { None, Live, Next, Recent };
struct Pick { Kind kind = Kind::None; int index = -1; };

// Destaque: ao vivo > próximo favorito > próximo > recente. Listas vazias
// (ou ponteiros nulos) caem para o próximo critério; nada publicado =
// Kind::None, e a tela mostra o estado honesto de sem leitura.
inline Pick pickHighlight(const MatchView* live, int nLive,
                          const MatchView* next, int nNext,
                          const MatchView* recent, int nRecent) {
  if (live && nLive > 0) return {Kind::Live, 0};
  if (next && nNext > 0) {
    for (int i = 0; i < nNext; i++)
      if (next[i].favorite) return {Kind::Next, i};
    return {Kind::Next, 0};
  }
  if (recent && nRecent > 0) return {Kind::Recent, 0};
  return {};
}

inline const char* kindLabel(Kind k) {
  switch (k) {
    case Kind::Live: return "AO VIVO";
    case Kind::Next: return "PRÓXIMO JOGO";
    case Kind::Recent: return "ÚLTIMO RESULTADO";
    default: return "";
  }
}

inline bool hasScore(const MatchView& m) {
  return m.homeGoals >= 0 && m.awayGoals >= 0;
}

// "2 × 1" com placar publicado; sem placar, só o "×" do confronto —
// nunca um 0 × 0 inventado.
inline void scoreText(const MatchView& m, char* buf, size_t n) {
  if (!buf || !n) return;
  if (hasScore(m)) {
    int home = m.homeGoals > 99 ? 99 : m.homeGoals;
    int away = m.awayGoals > 99 ? 99 : m.awayGoals;
    std::snprintf(buf, n, "%d × %d", home, away);
  }
  else std::snprintf(buf, n, "×");
}

// "Casa 2 × 1 Fora" / "Casa × Fora".
inline void matchLine(const MatchView& m, char* buf, size_t n) {
  if (!buf || !n) return;
  char score[16];
  scoreText(m, score, sizeof(score));
  std::snprintf(buf, n, "%s %s %s", m.home ? m.home : "", score,
                m.away ? m.away : "");
}

// Dia civil em America/Sao_Paulo (UTC-3, sem horário de verão): só para
// decidir hoje/amanhã do próximo jogo; a hora exibida vem do relógio da
// placa (hhmm), passada pronta por quem desenha.
inline long localDay(long epoch) {
  long shifted = epoch - 3L * 3600L;
  return shifted >= 0 ? shifted / 86400L : -((-shifted + 86399L) / 86400L);
}

// Quando é o próximo jogo: "em 25 min", "hoje · 21:30", "amanhã · 16:00",
// "em 3 dias · 16:00". Sem horário publicado, diz isso em vez de chutar.
inline void whenText(long start, long now, const char* hhmm, char* buf, size_t n) {
  if (!buf || !n) return;
  if (start <= 0) { std::snprintf(buf, n, "horário a confirmar"); return; }
  long delta = start - now;
  if (delta > 0 && delta < 3600) {
    long mins = (delta + 59) / 60;
    std::snprintf(buf, n, "em %ld min", mins);
    return;
  }
  const char* time = hhmm && hhmm[0] ? hhmm : "--:--";
  if (now <= 0) { std::snprintf(buf, n, "%s", time); return; }
  long days = localDay(start) - localDay(now);
  if (days <= 0) std::snprintf(buf, n, "hoje · %s", time);
  else if (days == 1) std::snprintf(buf, n, "amanhã · %s", time);
  else std::snprintf(buf, n, "em %ld dias · %s", days, time);
}

// Linha de detalhe do destaque/linha de lista, por tipo. O status que o
// Pi publica entra como veio (ex.: "Intervalo", "Encerrado"); sem status,
// o texto mínimo honesto do tipo.
inline void detailText(const MatchView& m, Kind k, long now, const char* hhmm,
                       char* buf, size_t n) {
  if (!buf || !n) return;
  const char* status = m.status ? m.status : "";
  switch (k) {
    case Kind::Live:
      if (m.minute >= 0 && status[0])
        std::snprintf(buf, n, "%d' · %s", m.minute, status);
      else if (m.minute >= 0)
        std::snprintf(buf, n, "%d'", m.minute);
      else if (status[0])
        std::snprintf(buf, n, "%s", status);
      else
        std::snprintf(buf, n, "ao vivo");
      break;
    case Kind::Next: {
      char when[48];
      whenText(m.start, now, hhmm, when, sizeof(when));
      if (m.favorite) std::snprintf(buf, n, "%s · favorito", when);
      else std::snprintf(buf, n, "%s", when);
      break;
    }
    case Kind::Recent:
      std::snprintf(buf, n, "%s", status[0] ? status : "encerrado");
      break;
    default:
      buf[0] = '\0';
      break;
  }
}

// Frescor do bloco: presente/ok/idade viram texto curto para o cabeçalho
// da página. Idade desconhecida é dita como desconhecida.
inline void ageText(bool present, bool ok, int ageS, char* buf, size_t n) {
  if (!buf || !n) return;
  if (!present) { std::snprintf(buf, n, "sem leitura do Pi"); return; }
  if (!ok) {
    if (ageS >= 0) {
      char age[32];
      ageText(true, true, ageS, age, sizeof(age));
      std::snprintf(buf, n, "fonte indisponível · último dado %s", age);
    } else {
      std::snprintf(buf, n, "fonte indisponível");
    }
    return;
  }
  if (ageS < 0) { std::snprintf(buf, n, "idade desconhecida"); return; }
  if (ageS < 90) std::snprintf(buf, n, "atualizado agora");
  else if (ageS < 3600) std::snprintf(buf, n, "atualizado há %d min", ageS / 60);
  else if (ageS < 86400) std::snprintf(buf, n, "atualizado há %d h", ageS / 3600);
  else std::snprintf(buf, n, "atualizado há %d dias", ageS / 86400);
}

// Acima de 30 min o dado é tratado como antigo na tela (âmbar), sem
// esconder o que foi publicado.
static constexpr int STALE_AFTER_S = 1800;
inline bool isStale(int ageS) { return ageS > STALE_AFTER_S; }

// Altura de cada linha de coluna (próximos/recentes) cabendo na área
// disponível, com teto para não esticar quando há poucas linhas.
inline int columnRowH(int availH, int rows, int gap, int maxH) {
  if (rows <= 0 || availH <= 0) return 0;
  int h = (availH - (rows - 1) * gap) / rows;
  if (h > maxH) h = maxH;
  return h < 0 ? 0 : h;
}

}  // namespace panelfootball
