#pragma once
// GameHub Guition 2.6 — composição direta no quadro RGB565.
// Texto (atlas A4 da Roboto), ícones A8 e formas com borda suavizada são
// misturados sobre o pixel que já está no sprite, sem cor de fundo presumida.
// O mapeamento lógico -> buffer (rotação e ordem de bytes) é descoberto no
// início por autoteste em cada sprite; se não for reconhecido, usa
// readPixel/drawPixel (lento, mas correto). Sem rede, SD ou alocação no laço.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "assets/GH26Fonts.h"
#include "assets/GH26PersonaFonts.h"  // Noto condensada itálica (identidade Persona)
#include "assets/GH26Icons.h"

struct G26Map {
  uint16_t* buf = nullptr;
  int bw = 0, bh = 0;   // dimensões físicas do buffer
  int lw = 0, lh = 0;   // dimensões lógicas (após rotação)
  int mode = -1;        // 0..7 transformação reconhecida; -1 = via API
  bool swap = true;     // bytes trocados no buffer
};
static G26Map g26M;
static int g26ClipX0 = 0, g26ClipY0 = 0, g26ClipX1 = 0, g26ClipY1 = 0;

static inline void g26ResetClip() { g26ClipX0 = 0; g26ClipY0 = 0; g26ClipX1 = g26M.lw; g26ClipY1 = g26M.lh; }
static inline void g26SetClip(int x, int y, int w, int h) {
  g26ClipX0 = max(0, x); g26ClipY0 = max(0, y);
  g26ClipX1 = min(g26M.lw, x + w); g26ClipY1 = min(g26M.lh, y + h);
}

static inline int g26IndexMode(const G26Map& m, int mode, int x, int y) {
  switch (mode) {
    case 0: return y * m.bw + x;
    case 1: return x * m.bw + (m.bw - 1 - y);
    case 2: return (m.bh - 1 - y) * m.bw + (m.bw - 1 - x);
    case 3: return (m.bh - 1 - x) * m.bw + y;
    case 4: return x * m.bw + y;
    case 5: return (m.bh - 1 - x) * m.bw + (m.bw - 1 - y);
    case 6: return (m.bh - 1 - y) * m.bw + x;
    default: return y * m.bw + (m.bw - 1 - x);
  }
}

// Autoteste: pinta três pixels por drawPixel e procura onde caíram no buffer.
// O sprite é apagado antes e depois. Chamar uma vez, antes do primeiro quadro.
template <class Sprite>
static G26Map g26Probe(Sprite& spr, int bw, int bh) {
  G26Map m;
  m.buf = (uint16_t*)spr.getBuffer();
  m.bw = bw; m.bh = bh; m.lw = spr.width(); m.lh = spr.height();
  if (!m.buf || (long)m.lw * m.lh != (long)bw * bh) return m;
  spr.fillScreen((uint32_t)0);
  const int pts[3][2] = {{5, 3}, {m.lw - 9, m.lh - 4}, {m.lw / 2 + 7, 11}};
  for (auto& p : pts) spr.drawPixel(p[0], p[1], (uint16_t)0xF800);
  long nonzero = 0;
  for (long i = 0; i < (long)bw * bh && nonzero < 8; i++) if (m.buf[i]) nonzero++;
  if (nonzero == 3) {
    for (int mode = 0; mode < 8 && m.mode < 0; mode++) {
      bool okAll = true; uint16_t seen = 0;
      for (auto& p : pts) {
        uint16_t v = m.buf[g26IndexMode(m, mode, p[0], p[1])];
        if (v != 0xF800 && v != 0x00F8) { okAll = false; break; }
        if (seen && v != seen) { okAll = false; break; }
        seen = v;
      }
      if (okAll) { m.mode = mode; m.swap = seen == 0x00F8; }
    }
  }
  spr.fillScreen((uint32_t)0);
  return m;
}

static inline void g26Use(const G26Map& m) { g26M = m; g26ResetClip(); }

static constexpr uint16_t g26C(uint32_t c) {
  return (uint16_t)((((c >> 16) & 0xF8) << 8) | (((c >> 8) & 0xFC) << 3) | ((c & 0xF8) >> 3));
}
static inline uint16_t g26Swap(uint16_t v) { return (uint16_t)((v >> 8) | (v << 8)); }

static inline uint16_t g26Mix(uint16_t bg, uint16_t fg, uint8_t a) {
  if (a == 0) return bg;
  if (a == 255) return fg;
  unsigned r0 = (bg >> 11) & 31, g0 = (bg >> 5) & 63, b0 = bg & 31;
  unsigned r1 = (fg >> 11) & 31, g1 = (fg >> 5) & 63, b1 = fg & 31;
  unsigned inv = 255u - a;
  // x/255 arredondado sem divisão: (x + 128 + ((x + 128) >> 8)) >> 8
  unsigned r = r0 * inv + r1 * a + 128u, g = g0 * inv + g1 * a + 128u, b = b0 * inv + b1 * a + 128u;
  return (uint16_t)((((r + (r >> 8)) >> 8) << 11) | (((g + (g >> 8)) >> 8) << 5) | ((b + (b >> 8)) >> 8));
}

// Mistura um pixel (coordenadas lógicas, respeitando o recorte).
static inline void g26Blend(int x, int y, uint16_t c, uint8_t a) {
  if (!a || x < g26ClipX0 || y < g26ClipY0 || x >= g26ClipX1 || y >= g26ClipY1) return;
  if (g26M.mode >= 0) {
    uint16_t& px = g26M.buf[g26IndexMode(g26M, g26M.mode, x, y)];
    if (a == 255) { px = g26M.swap ? g26Swap(c) : c; return; }
    uint16_t bg = g26M.swap ? g26Swap(px) : px;
    uint16_t v = g26Mix(bg, c, a);
    px = g26M.swap ? g26Swap(v) : v;
  } else {
    uint16_t bg = a == 255 ? 0 : (uint16_t)cv->readPixel(x, y);
    cv->drawPixel(x, y, (uint16_t)g26Mix(bg, c, a));
  }
}

// ---- Formas ---------------------------------------------------------------

// Modos em que pixels vizinhos na vertical lógica ficam contíguos no buffer.
static inline bool g26YContig(int mode) { return mode == 1 || mode == 3 || mode == 4 || mode == 5; }

// Preenche um trecho contíguo do buffer (índices i0..i1, em qualquer ordem).
static inline void g26Span(int i0, int i1, uint16_t c, uint8_t a) {
  if (i0 > i1) { int t = i0; i0 = i1; i1 = t; }
  uint16_t* p = g26M.buf + i0;
  uint16_t* e = g26M.buf + i1 + 1;
  if (a == 255) { uint16_t v = g26M.swap ? g26Swap(c) : c; while (p < e) *p++ = v; return; }
  for (; p < e; p++) {
    uint16_t bg = g26M.swap ? g26Swap(*p) : *p;
    uint16_t v = g26Mix(bg, c, a);
    *p = g26M.swap ? g26Swap(v) : v;
  }
}

// Retângulo percorrido na ordem da memória: com o buffer girado, varrer por linha
// lógica saltava 1,6 KB a cada pixel e era o que mais pesava no desenho.
static void g26FillC(int x, int y, int w, int h, uint16_t c, uint8_t a) {
  int x0 = max(x, g26ClipX0), y0 = max(y, g26ClipY0), x1 = min(x + w, g26ClipX1), y1 = min(y + h, g26ClipY1);
  if (x0 >= x1 || y0 >= y1 || !a) return;
  if (g26M.mode < 0) { for (int py = y0; py < y1; py++) for (int px = x0; px < x1; px++) g26Blend(px, py, c, a); return; }
  const int m = g26M.mode;
  if (g26YContig(m))
    for (int px = x0; px < x1; px++) g26Span(g26IndexMode(g26M, m, px, y0), g26IndexMode(g26M, m, px, y1 - 1), c, a);
  else
    for (int py = y0; py < y1; py++) g26Span(g26IndexMode(g26M, m, x0, py), g26IndexMode(g26M, m, x1 - 1, py), c, a);
}

static void g26Fill(int x, int y, int w, int h, uint32_t color, uint8_t a = 255) {
  if (a == 255 && g26M.mode < 0) { cv->fillRect(x, y, w, h, color); return; }
  g26FillC(x, y, w, h, g26C(color), a);
}

// Cobertura de um retângulo arredondado (distância com sinal, 1 px de borda suave).
static inline float g26Cover(float px, float py, float x, float y, float w, float h, float r) {
  float cx = px + 0.5f, cy = py + 0.5f;
  float qx = fabsf(cx - (x + w * 0.5f)) - (w * 0.5f - r);
  float qy = fabsf(cy - (y + h * 0.5f)) - (h * 0.5f - r);
  float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
  float d = sqrtf(ox * ox + oy * oy) + min(max(qx, qy), 0.0f) - r;
  float cov = 0.5f - d;
  return cov <= 0 ? 0 : cov >= 1 ? 1 : cov;
}

static void g26Round(int x, int y, int w, int h, int r, uint32_t color, uint8_t a = 255) {
  if (w <= 0 || h <= 0) return;
  r = max(0, min(r, min(w, h) / 2));
  uint16_t c = g26C(color);
  // Miolo em blocos contíguos; só os quatro cantos são calculados pixel a pixel.
  g26FillC(x, y + r, w, h - 2 * r, c, a);
  if (r == 0) return;
  g26FillC(x + r, y, w - 2 * r, r, c, a);
  g26FillC(x + r, y + h - r, w - 2 * r, r, c, a);
  const int cx[2] = {x, x + w - r}, cy[2] = {y, y + h - r};
  for (int j = 0; j < 2; j++)
    for (int py = max(cy[j], g26ClipY0); py < min(cy[j] + r, g26ClipY1); py++)
      for (int i = 0; i < 2; i++)
        for (int px = max(cx[i], g26ClipX0); px < min(cx[i] + r, g26ClipX1); px++) {
          float cov = g26Cover(px, py, x, y, w, h, r);
          if (cov > 0) g26Blend(px, py, c, (uint8_t)(cov * a + 0.5f));
        }
}

// Contorno de espessura t (subtração de dois retângulos arredondados).
static void g26Stroke(int x, int y, int w, int h, int r, int t, uint32_t color, uint8_t a = 255) {
  if (w <= 0 || h <= 0 || t <= 0) return;
  r = max(0, min(r, min(w, h) / 2));
  int ri = max(0, r - t);
  uint16_t c = g26C(color);
  int y0 = max(y, g26ClipY0), y1 = min(y + h, g26ClipY1);
  for (int py = y0; py < y1; py++) {
    bool band = py < y + max(r, t) + 1 || py >= y + h - max(r, t) - 1;
    int x0 = max(x, g26ClipX0), x1 = min(x + w, g26ClipX1);
    for (int px = x0; px < x1; px++) {
      if (!band && px >= x + max(r, t) + 1 && px < x + w - max(r, t) - 1) { px = x + w - max(r, t) - 2; continue; }
      float o = g26Cover(px, py, x, y, w, h, r);
      float i = g26Cover(px, py, x + t, y + t, w - 2 * t, h - 2 * t, ri);
      float cov = o - i;
      if (cov > 0.004f) g26Blend(px, py, c, (uint8_t)(min(cov, 1.0f) * a + 0.5f));
    }
  }
}

static void g26Circle(int cx, int cy, int r, uint32_t color, uint8_t a = 255) {
  g26Round(cx - r, cy - r, r * 2 + 1, r * 2 + 1, r, color, a);
}
static void g26Ring(int cx, int cy, int r, int t, uint32_t color, uint8_t a = 255) {
  g26Stroke(cx - r, cy - r, r * 2 + 1, r * 2 + 1, r, t, color, a);
}

// Linha suavizada de espessura w (cápsula), por distância ao segmento.
static void g26Line(float x0, float y0, float x1, float y1, float w, uint32_t color, uint8_t a = 255) {
  uint16_t c = g26C(color);
  float hw = w * 0.5f;
  int bx0 = (int)floorf(min(x0, x1) - hw - 1), bx1 = (int)ceilf(max(x0, x1) + hw + 1);
  int by0 = (int)floorf(min(y0, y1) - hw - 1), by1 = (int)ceilf(max(y0, y1) + hw + 1);
  float dx = x1 - x0, dy = y1 - y0, len2 = dx * dx + dy * dy;
  for (int py = max(by0, g26ClipY0); py < min(by1, g26ClipY1); py++)
    for (int px = max(bx0, g26ClipX0); px < min(bx1, g26ClipX1); px++) {
      float cx = px + 0.5f, cy = py + 0.5f;
      float t = len2 > 0 ? ((cx - x0) * dx + (cy - y0) * dy) / len2 : 0;
      t = t < 0 ? 0 : t > 1 ? 1 : t;
      float ex = x0 + t * dx - cx, ey = y0 + t * dy - cy;
      float cov = hw + 0.5f - sqrtf(ex * ex + ey * ey);
      if (cov > 0) g26Blend(px, py, c, (uint8_t)(min(cov, 1.0f) * a + 0.5f));
    }
}

// ---- Ícones ----------------------------------------------------------------

static void g26Icon(const gh26icon::Icon& ic, int cx, int cy, uint32_t color, uint8_t a = 255) {
  uint16_t c = g26C(color);
  int x0 = cx - ic.w / 2, y0 = cy - ic.h / 2;
  for (int row = 0; row < ic.h; row++)
    for (int col = 0; col < ic.w; col++) {
      uint8_t v = pgm_read_byte(&ic.a8[row * ic.w + col]);
      if (v) g26Blend(x0 + col, y0 + row, c, a == 255 ? v : (uint8_t)((v * a + 127) / 255));
    }
}
// Máscaras da 2.5 (logotipos PS/Xbox) com a mesma composição.
static void g26Alpha(const gh25::AlphaImage& img, int cx, int cy, uint32_t color) {
  uint16_t c = g26C(color);
  int x0 = cx - img.w / 2, y0 = cy - img.h / 2;
  for (int row = 0; row < img.h; row++)
    for (int col = 0; col < img.w; col++) {
      uint8_t v = pgm_read_byte(&img.alpha[row * img.w + col]);
      if (v) g26Blend(x0 + col, y0 + row, c, v);
    }
}

// ---- Texto -----------------------------------------------------------------

enum G26Font { F26_R16, F26_R18, F26_R20, F26_R28, F26_R40, F26_M18, F26_M22,
               F26_B22, F26_B28, F26_B30, F26_B46, F26_CLOCK,
               F26_P25, F26_P34, F26_P52 };  // Persona: lateral/cenas, títulos, números

static const gh26font::Font& g26Font(G26Font f) {
  switch (f) {
    case F26_R16: return gh26font::r16;
    case F26_R18: return gh26font::r18;
    case F26_R20: return gh26font::r20;
    case F26_R28: return gh26font::r28;
    case F26_R40: return gh26font::r40;
    case F26_M18: return gh26font::m18;
    case F26_M22: return gh26font::m22;
    case F26_B22: return gh26font::b22;
    case F26_B28: return gh26font::b28;
    case F26_B30: return gh26font::b30;
    case F26_B46: return gh26font::b46;
    case F26_P25: return gh26font::p25;
    case F26_P34: return gh26font::p34;
    case F26_P52: return gh26font::p52;
    default: return gh26font::clock;
  }
}

static uint32_t g26Next(const char*& p) {
  unsigned char c = (unsigned char)*p;
  if (c < 0x80) { p++; return c; }
  int extra = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : 0;
  if (!extra) { p++; return 0xFFFD; }
  uint32_t v = c & (0x3F >> extra);
  for (int i = 0; i < extra; i++) {
    unsigned char n = (unsigned char)p[1 + i];
    if ((n & 0xC0) != 0x80) { p++; return 0xFFFD; }
    v = (v << 6) | (n & 0x3F);
  }
  p += extra + 1;
  return v;
}
static inline bool g26Invisible(uint32_t cp) {
  return (cp >= 0xFE00 && cp <= 0xFE0F) || cp == 0x200D || cp == 0x20E3 || (cp >= 0x1F3FB && cp <= 0x1F3FF) || cp == 0xFEFF;
}
static const gh26font::Glyph* g26Find(const gh26font::Font& f, uint32_t cp) {
  int lo = 0, hi = (int)f.count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    uint32_t v = pgm_read_dword(&f.glyphs[mid].codepoint);
    if (v == cp) return &f.glyphs[mid];
    if (v < cp) lo = mid + 1; else hi = mid - 1;
  }
  return nullptr;
}
// Glifo para exibição: ausente vira "·" (como a 2.5), invisível some.
static const gh26font::Glyph* g26Glyph(const gh26font::Font& f, uint32_t cp) {
  if (g26Invisible(cp)) return nullptr;
  const gh26font::Glyph* g = g26Find(f, cp);
  return g ? g : g26Find(f, 0xB7);
}

static int g26Width(const gh26font::Font& f, const String& s, int spacing = 0) {
  int total64 = 0, n = 0;
  const char* p = s.c_str();
  while (*p) {
    const gh26font::Glyph* g = g26Glyph(f, g26Next(p));
    if (g) { total64 += pgm_read_word(&g->advance64); n++; }
  }
  return total64 / 64 + (n > 1 ? (n - 1) * spacing : 0);
}
static int g26Width(G26Font f, const String& s, int spacing = 0) { return g26Width(g26Font(f), s, spacing); }

static String g26Fit(const gh26font::Font& f, const String& s, int limit, int spacing = 0) {
  if (limit <= 0 || g26Width(f, s, spacing) <= limit) return s;
  String t = s;
  while (t.length() && g26Width(f, t + "…", spacing) > limit) {
    int n = t.length() - 1;
    while (n > 0 && ((uint8_t)t[n] & 0xC0) == 0x80) n--;
    t.remove(n);
  }
  t.trim();
  return t + "…";
}

// Desenha na linha de base; devolve a largura.
static int g26Draw(const gh26font::Font& f, const String& s, int x, int baseline, uint32_t color, int spacing = 0) {
  uint16_t c = g26C(color);
  int pen64 = 0;
  const char* p = s.c_str();
  while (*p) {
    const gh26font::Glyph* g = g26Glyph(f, g26Next(p));
    if (!g) continue;
    int gw = pgm_read_byte(&g->w), gh = pgm_read_byte(&g->h);
    int gx = x + pen64 / 64 + (int16_t)pgm_read_word(&g->x);
    int gy = baseline + (int16_t)pgm_read_word(&g->y);
    uint32_t offset = pgm_read_dword(&g->offset);
    if (gx < g26ClipX1 && gx + gw > g26ClipX0 && gy < g26ClipY1 && gy + gh > g26ClipY0) {
      for (int row = 0; row < gh; row++)
        for (int col = 0; col < gw; col++) {
          size_t index = (size_t)row * gw + col;
          uint8_t byte = pgm_read_byte(&f.a4[offset + index / 2]);
          uint8_t cov = (index % 2 == 0 ? byte >> 4 : byte & 15) * 17;
          if (cov) g26Blend(gx + col, gy + row, c, cov);
        }
    }
    pen64 += pgm_read_word(&g->advance64) + spacing * 64;
  }
  return pen64 / 64;
}

// Texto alinhado pela caixa (ascendente + descendente), como textdatum do LGFX.
static int g26TextF(const gh26font::Font& f, const String& s, int x, int y, uint32_t color, int limit = 0,
                    textdatum_t datum = top_left, int spacing = 0) {
  String shown = g26Fit(f, s, limit, spacing);
  int width = g26Width(f, shown, spacing);
  int box = f.ascent + f.descent;
  int baseline = y + f.ascent;
  if (datum == middle_left || datum == middle_center || datum == middle_right) baseline = y - box / 2 + f.ascent;
  else if (datum == bottom_left || datum == bottom_center || datum == bottom_right) baseline = y - box + f.ascent;
  if (datum == top_center || datum == middle_center || datum == bottom_center) x -= width / 2;
  else if (datum == top_right || datum == middle_right || datum == bottom_right) x -= width;
  g26Draw(f, shown, x, baseline, color, spacing);
  return width;
}
static int g26Text(const String& s, int x, int y, G26Font f, uint32_t color, int limit = 0,
                   textdatum_t datum = top_left, int spacing = 0) {
  return g26TextF(g26Font(f), s, x, y, color, limit, datum, spacing);
}
