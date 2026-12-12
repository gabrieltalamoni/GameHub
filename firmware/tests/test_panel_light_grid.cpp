// Testes de host da grade de luzes 4x2 (posições, toque, detalhe, páginas).
// Uso: compilar com g++ -std=c++17 -I firmware/Painel e executar o binário.
#include <cstdio>
#include "PanelLightGrid.h"

using namespace panellightgrid;
static int failures = 0;
static void check(const char* name, bool ok) {
  std::printf("  %s %s\n", ok ? "PASSOU" : "FALHOU", name);
  if (!ok) failures++;
}

int main() {
  Rect area{24, 300, 1158, 220};   // área da grade na página (1206 de largura)
  Rect b0 = blockRect(area, 0), b3 = blockRect(area, 3), b4 = blockRect(area, 4), b7 = blockRect(area, 7);
  check("bloco 0 no canto", b0.x == 24 && b0.y == 300 && b0.w > 250 && b0.h > 90);
  check("4 colunas", b3.x > b0.x && b3.y == b0.y && b3.x + b3.w <= area.x + area.w);
  check("segunda linha", b4.x == b0.x && b4.y > b0.y && b7.y == b4.y);
  check("grade cabe na area", b7.x + b7.w <= area.x + area.w && b7.y + b7.h <= area.y + area.h);
  check("sem sobreposicao horizontal", b0.x + b0.w < blockRect(area, 1).x);
  check("sem sobreposicao vertical", b0.y + b0.h < b4.y);

  Rect sw = switchRect(b0);
  check("toque no interruptor", hitTest(b0, sw.x + 10, sw.y + 10) == Hit::Switch);
  check("toque no corpo abre detalhe", hitTest(b0, b0.x + 20, b0.y + 20) == Hit::Body);
  check("toque sob o interruptor e corpo", hitTest(b0, sw.x + 10, b0.y + b0.h - 8) == Hit::Body);
  check("toque fora do bloco", hitTest(b0, b0.x - 1, b0.y + 10) == Hit::None);

  check("7 luzes cabem numa pagina", pageCount(7) == 1 && pageItems(7, 0) == 7);
  check("8 luzes cabem numa pagina", pageCount(8) == 1 && pageItems(8, 0) == 8);
  check("9 luzes paginam", pageCount(9) == 2 && pageItems(9, 0) == 8 && pageItems(9, 1) == 1);
  check("pagina limitada", clampPage(5, 9) == 1 && clampPage(-2, 9) == 0);
  check("sem luzes, uma pagina vazia", pageCount(0) == 1 && pageItems(0, 0) == 0);
  check("menos luzes, pagina incompleta", pageItems(4, 0) == 4);

  Caps branca{true, true, false, false};
  Caps colorida{true, true, true, false};
  Caps efeitos{true, true, true, true};
  Detail d1 = detailFor(branca, true);
  check("luz branca sem cor no detalhe", d1.toggle && d1.bri && !d1.color && !d1.effects);
  Detail d2 = detailFor(colorida, true);
  check("luz colorida com cor, sem efeitos", d2.color && !d2.effects);
  Detail d3 = detailFor(efeitos, true);
  check("partylight com efeitos", d3.color && d3.effects);
  Detail d4 = detailFor(efeitos, false);
  check("desconhecido nao comanda", !d4.toggle && d4.bri && d4.color);
  check("canToggle exige leitura", canToggle(true, true, branca) && !canToggle(true, false, branca) &&
                                     !canToggle(false, true, branca));

  std::printf(failures ? "%d FALHA(S)\n" : "TODOS PASSARAM\n", failures);
  return failures ? 1 : 0;
}
