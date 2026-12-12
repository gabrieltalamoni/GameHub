// GameHub Guition — desenho da grade de luzes 4x2 e do detalhe de cada luz.
//
// Usa só as primitivas da página (cv, text, card, drawButton, addButton) para
// o mesmo código rodar no firmware e no simulador de host
// (firmware/tests/preview-2.6.cpp). A lógica de posições/toque/capacidades
// fica em PanelLightGrid.h; quem envia comando é quem chama (callbacks),
// sempre pelos comandos que já existem em /api/lights.
#pragma once

namespace panellights {

using panellightgrid::Rect;

struct Callbacks {
  std::function<void(const LightItem&)> onToggle;   // interruptor do bloco/detalhe
  std::function<void(const LightItem&)> onOpen;     // corpo do bloco: abre detalhe
  std::function<void(const LightItem&, int)> onBri;
  std::function<void(const LightItem&, const String&, int, int, int)> onColor;
  std::function<void()> onBack;
  std::function<void(int)> onPage;                  // -1 / +1
  std::function<void()> onEffects;                  // PartyLight: página completa existente
};

inline panellightgrid::Caps capsOf(const LightItem& it) {
  return {it.canPower, it.canBri, it.canColor, it.canEffects};
}
inline bool knownOf(const LightItem& it) {
  // Conhecido = leitura fresca ou cache recente (stale do Pi/retido na
  // placa) com o Pi atual. Sem leitura de verdade ou Pi offline, o
  // interruptor vira "?" e nada é comandado (PanelLightCmd.h).
  return lightKnown(it);
}

// Corpo do comando existente em /api/lights (PanelLightState.h).
inline String commandBody(const LightItem& it, const String& fields) {
  return lightCommandBody(it.id, it.kind, fields);
}

inline String statusText(const LightItem& it) {
  // Selo discreto do comando otimista: pretendido já aparece no bloco,
  // mas só vira estado confirmado quando o Pi confirma.
  String base = !it.on ? String("Apagada")
                : it.bri >= 0 ? "Acesa · " + String(it.bri) + "%" : String("Acesa");
  if (it.pendingPhase == 1) return base + " · enviando…";
  if (it.pendingPhase == 2) return base + " · aguardando…";
  if (it.busy) return "Enviando...";
  if (!knownOf(it)) return "Sem resposta";
  if (it.stale) return base + " · cache";
  return base;
}

inline void drawSwitch(Rect r, const LightItem& it) {
  bool known = knownOf(it) || it.pendingPhase > 0;
  int x = r.x + (r.w - 84) / 2, y = r.y + (r.h - 44) / 2;
  if (!known) {
    cv->fillRoundRect(x, y, 84, 44, 22, C_PANEL2);
    text("?", x + 42, y + 22, F_M, C_DIM, 0, middle_center);
    return;
  }
  cv->fillRoundRect(x, y, 84, 44, 22, it.on ? C_OK : C_PANEL2);
  cv->fillCircle(it.on ? x + 62 : x + 22, y + 22, 17, 0xFFFFFFu);
}

inline void drawBlock(Rect b, const LightItem& raw, const Callbacks& cb) {
  LightItem it = lightDisplay(raw, millis());
  bool known = knownOf(it);
  uint32_t glow = ((uint32_t)it.r << 16) | ((uint32_t)it.g << 8) | (uint32_t)it.b;
  card(b.x, b.y, b.w, b.h, nullptr, known && it.on ? mix(C_LINE, glow, 0.7f) : C_LINE);
  cv->fillCircle(b.x + 30, b.y + 32, 13, known && it.on ? glow : C_PANEL2);
  int textW = panellightgrid::switchRect(b).x - (b.x + 54) - 6;
  text(it.name, b.x + 54, b.y + 14, F_S, C_TEXT, textW);
  text(statusText(it), b.x + 54, b.y + 44, F_S,
       known || it.busy ? C_DIM : C_ALERT, textW);
  if (it.canBri && known && it.on && it.bri > 0) {
    int tw = b.w - 44;
    cv->fillRoundRect(b.x + 22, b.y + b.h - 24, tw, 8, 4, C_PANEL2);
    cv->fillRoundRect(b.x + 22, b.y + b.h - 24, max(8, tw * it.bri / 100), 8, 4, glow);
  } else if (it.canColor) {
    text("Cor e brilho no detalhe", b.x + 22, b.y + b.h - 34, F_S, C_FAINT, b.w - 44);
  } else {
    text("Brilho no detalhe", b.x + 22, b.y + b.h - 34, F_S, C_FAINT, b.w - 44);
  }
  Rect sw = panellightgrid::switchRect(b);
  drawSwitch(sw, it);
  // Botões sem sobreposição: interruptor, corpo à esquerda dele e faixa
  // inferior sob o interruptor (ambos abrem o detalhe).
  addButton(sw.x, sw.y, sw.w, sw.h, [it, cb]() { if (cb.onToggle) cb.onToggle(it); });
  addButton(b.x, b.y, sw.x - b.x, b.h, [it, cb]() { if (cb.onOpen) cb.onOpen(it); });
  addButton(sw.x, sw.y + sw.h, sw.w, b.y + b.h - (sw.y + sw.h),
            [it, cb]() { if (cb.onOpen) cb.onOpen(it); });
}

inline void drawEmptyBlock(Rect b) {
  cv->drawRoundRect(b.x, b.y, b.w, b.h, 18, C_LINE);
  text("Nova luz", b.x + b.w / 2, b.y + b.h / 2 - 14, F_S, C_FAINT, b.w - 24, middle_center);
  text("aguardando cadastro", b.x + b.w / 2, b.y + b.h / 2 + 14, F_S, C_FAINT, b.w - 24, middle_center);
}

// Grade 4x2 com cabeçalho (título, página e Anterior/Próxima quando há mais
// de 8 luzes). `area` inclui o cabeçalho de 40 px.
inline void drawGrid(Rect area, const std::vector<LightItem>& items, int page,
                     const Callbacks& cb) {
  int count = (int)items.size();
  page = panellightgrid::clampPage(page, count);
  int pages = panellightgrid::pageCount(count);
  text("Luzes", area.x + 4, area.y + 4, F_M, C_TEXT);
  if (pages > 1) {
    String info = "Página " + String(page + 1) + " de " + String(pages);
    text(info, area.x + area.w - 330, area.y + 8, F_S, C_DIM, 150, top_right);
    drawButton(area.x + area.w - 320, area.y, 150, 40, "Anterior", C_PANEL2,
               page > 0 ? C_TEXT : C_FAINT,
               [cb]() { if (cb.onPage) cb.onPage(-1); }, F_S);
    drawButton(area.x + area.w - 160, area.y, 160, 40, "Próxima", C_PANEL2,
               page + 1 < pages ? C_TEXT : C_FAINT,
               [cb]() { if (cb.onPage) cb.onPage(1); }, F_S);
  } else {
    text(count == 1 ? String("1 luz") : String(count) + " luzes",
         area.x + area.w, area.y + 8, F_S, C_DIM, 200, top_right);
  }
  Rect grid{area.x, area.y + 48, area.w, area.h - 48};
  int shown = panellightgrid::pageItems(count, page);
  for (int slot = 0; slot < panellightgrid::PAGE_SIZE; slot++) {
    Rect b = panellightgrid::blockRect(grid, slot);
    int idx = page * panellightgrid::PAGE_SIZE + slot;
    if (slot < shown) drawBlock(b, items[idx], cb);
    else if (pages == 1) drawEmptyBlock(b);   // capacidade para as luzes novas
  }
}

// Detalhe de uma luz: só as seções que a capacidade dela permite. Luz sem cor
// não mostra cores; efeitos só onde existem (PartyLight abre a página
// completa já existente). Estado desconhecido mostra o aviso e não comanda.
inline void drawDetail(Rect area, const LightItem& raw, const std::vector<Color>& colors,
                       const Callbacks& cb) {
  LightItem it = lightDisplay(raw, millis());
  bool known = knownOf(it);
  auto detail = panellightgrid::detailFor(capsOf(it), known);
  uint32_t glow = ((uint32_t)it.r << 16) | ((uint32_t)it.g << 8) | (uint32_t)it.b;
  drawButton(area.x, area.y, 152, 50, "Voltar", C_PANEL2, C_TEXT,
             [cb]() { if (cb.onBack) cb.onBack(); }, F_S);
  text(it.name, area.x + 170, area.y + 5, F_L, C_TEXT, area.w - 360);
  text(statusText(it), area.x + 170, area.y + 52, F_S,
       known || it.busy ? C_DIM : C_ALERT, area.w - 360);
  Rect sw{area.x + area.w - 118, area.y, 108, 56};
  drawSwitch(sw, it);
  addButton(sw.x, sw.y, sw.w, sw.h, [it, cb]() { if (cb.onToggle) cb.onToggle(it); });

  int y = area.y + 110;
  if (!known) {
    text("Sem leitura desta luz. Nada é comandado até o estado voltar.",
         area.x, y, F_M, C_ALERT, area.w);
    y += 56;
  }
  if (detail.bri) {
    text("Brilho  " + String(it.bri < 0 ? 0 : it.bri) + "%", area.x, y, F_M, C_TEXT, area.w);
    int sx = area.x + 16, swd = area.w - 32, sy = y + 44;
    int val = constrain(it.bri < 0 ? 50 : it.bri, 0, 100);
    cv->fillRoundRect(sx, sy + 14, swd, 14, 7, C_PANEL2);
    int fw = max(14, swd * val / 100);
    cv->fillRoundRect(sx, sy + 14, fw, 14, 7, glow);
    cv->fillCircle(sx + fw, sy + 21, 15, 0xFFFFFFu);
    cv->fillCircle(sx + fw, sy + 21, 7, glow);
    addButton(sx - 10, sy - 10, swd + 20, 62, [it, cb, sx, swd]() {
      if (cb.onBri) cb.onBri(it, constrain((tapX - sx) * 100 / max(1, swd), 5, 100));
    });
    y += 130;
  }
  if (detail.color) {
    text("Cores", area.x, y, F_M, C_TEXT, area.w);
    int n = (int)colors.size(), r = 26;
    int cx = area.x + 30 + r;
    int pitch = n > 1 ? (area.w - 60 - 2 * r) / (n - 1) : 90;
    for (auto& c : colors) {
      bool sel = it.on && c.r == it.r && c.g == it.g && c.b == it.b;
      cv->fillCircle(cx, y + 70, r, ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | (uint32_t)c.b);
      if (sel) for (int k = r + 4; k <= r + 6; k++) cv->drawCircle(cx, y + 70, k, C_TEXT);
      String key = c.key;
      int cr = c.r, cg = c.g, cbl = c.b;
      int hw = max(pitch, 2 * r + 8);
      addButton(cx - hw / 2, y + 40, hw, 60, [it, cb, key, cr, cg, cbl]() {
        if (cb.onColor) cb.onColor(it, key, cr, cg, cbl);
      });
      cx += pitch;
    }
    y += 150;
  } else {
    text(it.kind == "ceiling" ? "Branco" : "Branco quente", area.x, y, F_S, C_FAINT, area.w);
    y += 44;
  }
  if (detail.effects) {
    drawButton(area.x, y, 340, 56, "Efeitos e mais controles", C_PANEL2, C_TEXT,
               [cb]() { if (cb.onEffects) cb.onEffects(); }, F_S);
  }
}

}  // namespace panellights
