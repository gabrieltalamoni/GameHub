// Testes de host do futebol Persona (lógica pura, PanelFootball.h).
#include <cstdio>
#include <cstring>
#include "PanelFootball.h"
using namespace panelfootball;
static int failures = 0;
static void check(const char* name, bool ok) {
  std::printf("  %s %s\n", ok ? "PASSOU" : "FALHOU", name);
  if (!ok) failures++;
}
static bool eq(const char* a, const char* b) { return std::strcmp(a, b) == 0; }

int main() {
  // 2026-12-13 13:00 em Sao Paulo (UTC-3) = 16:00 UTC.
  const long now = 1797177600L;  // 2026-12-13T16:00:00Z
  MatchView live[2] = {};
  live[0].league = "Liga Exemplo"; live[0].home = "Estrela do Norte";
  live[0].away = "Porto Azul"; live[0].homeGoals = 2; live[0].awayGoals = 1;
  live[0].minute = 67; live[0].status = "2º tempo";
  live[1].home = "Vale Verde"; live[1].away = "Serra Alta";
  MatchView next[3] = {};
  next[0].home = "Vale Verde"; next[0].away = "Serra Alta";
  next[0].start = now + 3 * 3600;
  next[1].home = "Estrela do Norte"; next[1].away = "Rio Claro";
  next[1].start = now + 26 * 3600; next[1].favorite = true;
  next[2].home = "Porto Azul"; next[2].away = "Monte Belo";
  next[2].start = now + 3 * 86400;
  MatchView recent[1] = {};
  recent[0].home = "Rio Claro"; recent[0].away = "Monte Belo";
  recent[0].homeGoals = 0; recent[0].awayGoals = 0; recent[0].status = "Encerrado";

  // Escolha do destaque: ao vivo > favorito próximo > próximo > recente.
  Pick p = pickHighlight(live, 2, next, 3, recent, 1);
  check("destaque e o ao vivo", p.kind == Kind::Live && p.index == 0);
  p = pickHighlight(nullptr, 0, next, 3, recent, 1);
  check("sem ao vivo, favorito proximo vence a ordem",
        p.kind == Kind::Next && p.index == 1);
  next[1].favorite = false;
  p = pickHighlight(live, 0, next, 3, recent, 1);
  check("sem favorito, primeiro proximo", p.kind == Kind::Next && p.index == 0);
  p = pickHighlight(nullptr, 0, nullptr, 0, recent, 1);
  check("so recente vira destaque", p.kind == Kind::Recent && p.index == 0);
  p = pickHighlight(nullptr, 0, nullptr, 0, nullptr, 0);
  check("nada publicado nao inventa destaque",
        p.kind == Kind::None && p.index == -1 && eq(kindLabel(p.kind), ""));
  check("rotulos do destaque",
        eq(kindLabel(Kind::Live), "AO VIVO") &&
        eq(kindLabel(Kind::Next), "PRÓXIMO JOGO") &&
        eq(kindLabel(Kind::Recent), "ÚLTIMO RESULTADO"));

  // Placar e linha: sem gols publicados nao sai 0 x 0 inventado.
  char buf[192];
  scoreText(live[0], buf, sizeof(buf));
  check("placar publicado", eq(buf, "2 × 1"));
  scoreText(next[0], buf, sizeof(buf));
  check("sem placar so o confronto", eq(buf, "×") && !hasScore(next[0]));
  matchLine(live[0], buf, sizeof(buf));
  check("linha ao vivo", eq(buf, "Estrela do Norte 2 × 1 Porto Azul"));
  matchLine(next[0], buf, sizeof(buf));
  check("linha proximo", eq(buf, "Vale Verde × Serra Alta"));
  matchLine(recent[0], buf, sizeof(buf));
  check("0 x 0 publicado aparece", eq(buf, "Rio Claro 0 × 0 Monte Belo"));

  // Detalhe por tipo.
  detailText(live[0], Kind::Live, now, "", buf, sizeof(buf));
  check("detalhe ao vivo com minuto e status", eq(buf, "67' · 2º tempo"));
  live[0].status = "";
  detailText(live[0], Kind::Live, now, "", buf, sizeof(buf));
  check("detalhe ao vivo so minuto", eq(buf, "67'"));
  live[0].minute = -1; live[0].status = "Intervalo";
  detailText(live[0], Kind::Live, now, "", buf, sizeof(buf));
  check("detalhe ao vivo so status", eq(buf, "Intervalo"));
  live[0].status = "";
  detailText(live[0], Kind::Live, now, "", buf, sizeof(buf));
  check("detalhe ao vivo minimo honesto", eq(buf, "ao vivo"));
  detailText(recent[0], Kind::Recent, now, "", buf, sizeof(buf));
  check("detalhe recente com status", eq(buf, "Encerrado"));
  recent[0].status = "";
  detailText(recent[0], Kind::Recent, now, "", buf, sizeof(buf));
  check("detalhe recente sem status", eq(buf, "encerrado"));

  // Quando e o proximo jogo (dia civil de Sao Paulo).
  whenText(now + 25 * 60, now, "13:25", buf, sizeof(buf));
  check("comeca em minutos", eq(buf, "em 25 min"));
  whenText(now + 3 * 3600, now, "16:00", buf, sizeof(buf));
  check("hoje com hora", eq(buf, "hoje · 16:00"));
  whenText(now + 26 * 3600, now, "15:00", buf, sizeof(buf));
  check("amanha com hora", eq(buf, "amanhã · 15:00"));
  whenText(now + 3 * 86400, now, "19:00", buf, sizeof(buf));
  check("em dias com hora", eq(buf, "em 3 dias · 19:00"));
  whenText(0, now, "", buf, sizeof(buf));
  check("sem horario nao chuta", eq(buf, "horário a confirmar"));
  next[1].favorite = true;
  detailText(next[1], Kind::Next, now, "15:00", buf, sizeof(buf));
  check("detalhe proximo favorito", eq(buf, "amanhã · 15:00 · favorito"));

  // Frescor do bloco.
  ageText(false, false, -1, buf, sizeof(buf));
  check("pi antigo sem bloco", eq(buf, "sem leitura do Pi"));
  ageText(true, false, -1, buf, sizeof(buf));
  check("fonte fora sem idade", eq(buf, "fonte indisponível"));
  ageText(true, false, 600, buf, sizeof(buf));
  check("fonte fora com ultimo dado",
        eq(buf, "fonte indisponível · último dado atualizado há 10 min"));
  ageText(true, true, -1, buf, sizeof(buf));
  check("idade desconhecida dita", eq(buf, "idade desconhecida"));
  ageText(true, true, 30, buf, sizeof(buf));
  check("agora", eq(buf, "atualizado agora"));
  ageText(true, true, 300, buf, sizeof(buf));
  check("minutos", eq(buf, "atualizado há 5 min"));
  ageText(true, true, 7200, buf, sizeof(buf));
  check("horas", eq(buf, "atualizado há 2 h"));
  ageText(true, true, 2 * 86400, buf, sizeof(buf));
  check("dias", eq(buf, "atualizado há 2 dias"));
  check("antigo depois de 30 min",
        !isStale(STALE_AFTER_S) && isStale(STALE_AFTER_S + 1) && !isStale(-1));

  // Geometria das colunas: cabe na area, teto sem esticar.
  check("linhas cabem na area",
        columnRowH(258, 4, 8, 76) == 58 && 4 * 58 + 3 * 8 <= 258);
  check("poucas linhas nao esticam", columnRowH(310, 2, 8, 76) == 76);
  check("sem linhas sem altura", columnRowH(310, 0, 8, 76) == 0);

  std::printf("falhas: %d\n", failures);
  return failures ? 1 : 0;
}
