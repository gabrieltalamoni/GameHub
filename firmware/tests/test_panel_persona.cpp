// Testes de host do estilo Persona (lógica pura).
#include <cstdio>
#include <cstring>
#include "PanelPersonaStyle.h"
using namespace panelpersona;
static int failures = 0;
static void check(const char* name, bool ok) {
  std::printf("  %s %s\n", ok ? "PASSOU" : "FALHOU", name);
  if (!ok) failures++;
}
int main() {
  check("padrao e visual atual", normalizeUi(0) == UiStyle::Current);
  check("1 e Persona", normalizeUi(1) == UiStyle::Persona);
  check("lixo volta ao atual", normalizeUi(9) == UiStyle::Current && normalizeUi(-1) == UiStyle::Current);
  check("lateral tem 12 destinos", NAV_COUNT == 12);
  check("lateral comeca em Inicio e termina em Configuracoes",
        NAV_TABS[0] == 11 && NAV_TABS[11] == 9 &&
        std::strcmp(NAV_LABELS[0], "Início") == 0 &&
        std::strcmp(NAV_LABELS[11], "Configurações") == 0);
  bool unique = true;
  for (int i = 0; i < NAV_COUNT; i++)
    for (int j = i + 1; j < NAV_COUNT; j++) if (NAV_TABS[i] == NAV_TABS[j]) unique = false;
  check("destinos sem duplicata", unique);
  check("rotulos da lateral em caixa alta com acentos (LEDs preservado)",
        std::strcmp(NAV_LABELS_DISPLAY[0], "INÍCIO") == 0 &&
        std::strcmp(NAV_LABELS_DISPLAY[3], "LEDs") == 0 &&
        std::strcmp(NAV_LABELS_DISPLAY[9], "HISTÓRICO") == 0 &&
        std::strcmp(NAV_LABELS_DISPLAY[11], "CONFIGURAÇÕES") == 0);
  check("menus acendem destino pai", navIndexForTab(12) == 1 && navIndexForTab(13) == 4);
  // Cor do Persona: vermelho é o padrão de quem já usa; neutro grafite
  // só entra por escolha salva, lixo volta ao vermelho.
  check("cor padrao e vermelho", normalizeColor(0) == PersonaColor::Red);
  check("1 e neutro grafite", normalizeColor(1) == PersonaColor::Neutral);
  check("lixo volta ao vermelho", normalizeColor(9) == PersonaColor::Red &&
        normalizeColor(-1) == PersonaColor::Red);
  check("rotulos da cor", std::strcmp(colorLabel(PersonaColor::Red), "Vermelho") == 0 &&
        std::strcmp(colorLabel(PersonaColor::Neutral), "Neutro grafite") == 0);
  Palette red = palette(PersonaColor::Red, false);
  Palette redNight = palette(PersonaColor::Red, true);
  Palette neu = palette(PersonaColor::Neutral, false);
  Palette neuNight = palette(PersonaColor::Neutral, true);
  check("paleta vermelha intacta", red.accent == 0xD90429u &&
        red.accentOnWhite == 0xD90429u && redNight.accent == 0x8F031Bu);
  check("paleta neutra grafite", neu.accent == 0x3A3D42u &&
        neu.accentOnWhite == 0x23262Bu && neu.accentText == 0x9AA3AFu &&
        neu.accentBorder == 0x565E68u);
  check("neutro ignora noite contida", neu.accent == neuNight.accent &&
        neu.accentText == neuNight.accentText);
  auto lum = [](uint32_t c) {
    return 0.2126 * ((c >> 16) & 255) + 0.7152 * ((c >> 8) & 255) +
           0.0722 * (c & 255);
  };
  check("contraste neutro: texto branco na lateral grafite",
        lum(0xF5F7FAu) - lum(neu.accent) > 150);
  check("contraste neutro: ativo escuro no branco e identidade no fundo",
        lum(0xF5F7FAu) - lum(neu.accentOnWhite) > 180 &&
        lum(neu.accentText) - lum(0x05070Du) > 100);
  check("cameras e historico na lateral", navIndexForTab(10) == 8 && navIndexForTab(8) == 9);

  Intensity s;
  check("sem ajuste nao preenche", intensityAlpha(s, 1000) == 0 && !intensityAnimating(s, 1000));
  intensityTouch(s, 3, 70, 1000);
  check("preenche junto com o toque", intensityAlpha(s, 1000) == 255 && intensityVisible(s, 3, 1000));
  check("outra luz nao preenche", !intensityVisible(s, 4, 1000));
  check("segura ~4 s apos o ultimo toque (pedido do dono: 3-5 s)",
        INTENSITY_HOLD_MS >= 3000 && INTENSITY_HOLD_MS <= 5000 &&
        intensityAlpha(s, 1000 + INTENSITY_HOLD_MS) == 255);
  check("some suave em 0,8 s", INTENSITY_FADE_MS == 800 &&
        intensityAlpha(s, 1000 + INTENSITY_HOLD_MS + 100) < 255 &&
        intensityAlpha(s, 1000 + INTENSITY_HOLD_MS + 700) > 0);
  check("volta ao vazado apos permanencia + sumico",
        intensityAlpha(s, 1000 + INTENSITY_HOLD_MS + INTENSITY_FADE_MS) == 0 &&
        !intensityAnimating(s, 1000 + INTENSITY_HOLD_MS + INTENSITY_FADE_MS));
  intensityTouch(s, 3, 60, 3000);  // toque durante a permanencia reinicia
  check("toque na permanencia reinicia os 4 s",
        intensityAlpha(s, 3000 + INTENSITY_HOLD_MS) == 255 && s.percent == 60);
  intensityTouch(s, 3, 45, 3000 + INTENSITY_HOLD_MS + 400);  // durante o sumiço
  check("toque novo reabre na hora", intensityAlpha(s, 3000 + INTENSITY_HOLD_MS + 400) == 255 &&
        s.percent == 45 &&
        intensityAlpha(s, 3000 + INTENSITY_HOLD_MS + 400 + INTENSITY_HOLD_MS) == 255);
  check("proporcao do preenchimento", fillWidth(400, 70) == 280 && fillWidth(400, 20) == 80 &&
        fillWidth(400, 100) == 400 && fillWidth(400, 0) == 0 && fillWidth(400, 140) == 400);

  // Símbolo de power (pedido do dono): alvo grande, sem sobrepor −/+ nem
  // o corpo, nos três tamanhos de bloco (Home, grade de 7 e detalhe).
  const int blocks[3][2] = {{459, 158}, {300, 154}, {936, 250}};
  bool geomOk = true;
  for (auto& b : blocks) {
    LightGeom g = lightGeom(b[0], b[1]);
    geomOk = geomOk && g.powerW >= 88 && g.powerH >= 72 && g.powerR >= 22;
    geomOk = geomOk && !rectsOverlap(g.powerX, g.powerY, g.powerW, g.powerH,
                                     g.minusX, g.btnY, g.btnW, g.btnH);
    geomOk = geomOk && !rectsOverlap(g.powerX, g.powerY, g.powerW, g.powerH,
                                     g.plusX, g.btnY, g.btnW, g.btnH);
    geomOk = geomOk && !rectsOverlap(g.powerX, g.powerY, g.powerW, g.powerH,
                                     0, 0, g.bodyW, g.bodyH);
    geomOk = geomOk && g.powerX + g.powerW <= b[0] && g.powerY + g.powerH < g.btnY;
    geomOk = geomOk && g.bodyW > 120 && g.bodyH > 60;
  }
  check("power grande sem sobrepor -/+ nem corpo", geomOk);
  // Bloco compacto da grade com faixa Tuya: power sem sobrepor −/+.
  {
    LightGeom g = lightGeom(300, 132);
    check("power compacto sem sobrepor -/+",
          !rectsOverlap(g.powerX, g.powerY, g.powerW, g.powerH,
                        g.minusX, g.btnY, g.btnW, g.btnH) &&
          !rectsOverlap(g.powerX, g.powerY, g.powerW, g.powerH,
                        g.plusX, g.btnY, g.btnW, g.btnH) &&
          g.powerY + g.powerH < g.btnY && g.btnH >= 44);
  }

  // Interruptores Tuya (regressão: sumiram da página Luzes Persona).
  check("tuya luz comanda, sem luz e somente leitura",
        tuyaCommandable(true) && !tuyaCommandable(false));
  check("tuya otimista mostra pretendido e volta ao real",
        tuyaDisplayOn(false, true, true, 100) &&
        tuyaStillPending(false, true, true, 100) &&
        !tuyaStillPending(true, true, true, 100) &&
        tuyaDisplayOn(false, true, true, TUYA_PENDING_MS) == false &&
        !tuyaStillPending(false, true, true, TUYA_PENDING_MS));
  {
    // 4 luzes + 6 Tuya (caso do dono): grade cheia + faixa 3x2 grande.
    LightsLayout l = lightsLayout(4, 6);
    int tuyaBottom = l.tuyaY + 2 * l.tuyaBlockH + 12;
    check("layout 4 luzes + 6 tuya cabe sem apertar",
          l.showTuya && l.rowH == 154 && l.tuyaCols == 3 && l.tuyaRows == 2 &&
          tuyaBlockW(l.tuyaCols) >= 290 && l.tuyaBlockH >= 64 &&
          tuyaBottom <= 700);
    // 7-8 luzes + 6 Tuya: grade compacta, faixa inteira acima da base.
    LightsLayout l7 = lightsLayout(7, 6);
    int bottom7 = l7.tuyaY + 2 * l7.tuyaBlockH + 12;
    check("layout 7 luzes + 6 tuya cabe compacto",
          l7.rowH == 132 && l7.tuyaBlockH >= 56 && bottom7 <= 700 &&
          l7.tuyaY > l7.gridY + 3 * l7.rowH);
    // Sem Tuya, layout é o de sempre; 8 Tuya viram 4 colunas.
    LightsLayout l0 = lightsLayout(7, 0);
    LightsLayout l8 = lightsLayout(4, 8);
    check("sem tuya nao muda; 8 tuya em 4 colunas",
          !l0.showTuya && l0.rowH == 154 && l8.tuyaCols == 4 &&
          tuyaBlockW(4) >= 210);
  }
  std::printf("falhas: %d\n", failures);
  return failures ? 1 : 0;
}
