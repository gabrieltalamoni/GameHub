#pragma once
// GameHub Guition 2.6 — telas de descanso escolhíveis pelo dono.
//
// Reescrita do zero aprovada em protótipo (12/12/2026): Grade modular
// assimétrica, Noite em gradiente e a Fusão das duas. Sem logo, sem cartão
// de clima antigo, sem blocos da faixa antiga e sem atalhos de "segure":
// a tela inteira acorda com um toque (tratado no Painel.ino), porque o
// toque da placa é impreciso e descanso é leitura à distância.
//
// Dados: só campos que o Pi já publica em /api/panel. Estado desconhecido
// ou em cache nunca vira afirmação (ver PanelIdleStyle.h). Portão/janela
// aberto é o único alerta, em âmbar contido; somente leitura, como sempre.
// O descanso redesenha no máximo 1 quadro por minuto (PanelDirty.h); o
// céu da Noite/Fusão é gradiente em faixas de 4 px, ~90 estrelas fixas
// determinísticas e dois círculos de lua — custo desprezível por quadro.

#include "PanelIdleStyle.h"

namespace idle26 {

static constexpr uint32_t BG = 0x05070Du, MODULE = 0x141922u, BORDER = 0x263041u;
static constexpr uint32_t TEXT = 0xF5F7FAu, DIM = 0x8B96A8u, FAINT = 0x5B6577u;
static constexpr uint32_t COBALT = 0x1D4ED8u, COBALT_BRIGHT = 0x3B82F6u;
static constexpr uint32_t CYAN = 0x22D3EEu, AMBER = 0xF59E0Bu;

struct Data {
  bool hasTime = false, fresh = false;
  String clock, date, greeting;
  String roomName, roomTemp, roomDetail;
  String city, weatherMain, weatherDetail, weatherAge;
  String outsideName, outsideTemp;
  String lightsTitle, lightsDetail;
  bool lightsLit = false;
  String powerMain, powerDetail;
  String houseTitle, houseDetail, houseLine1, houseLine2;
  panelidle::House house = panelidle::House::Unknown;
  String equipTitle, equipDetail;
};

static String tempText(const Temp* t, bool fresh) {
  return fresh && D.homeFresh && t && t->online && isfinite(t->temp)
             ? num(t->temp, 1) + "°" : String("--°");
}

static Data gather() {
  Data d;
  const long now = nowPi();
  d.hasTime = now > 1700000000;
  d.fresh = g2Fresh();
  time_t value = now; struct tm local = {}; localtime_r(&value, &local);
  const char* weekdays[] = {"DOMINGO", "SEGUNDA-FEIRA", "TERÇA-FEIRA", "QUARTA-FEIRA",
                            "QUINTA-FEIRA", "SEXTA-FEIRA", "SÁBADO"};
  const char* months[] = {"JANEIRO", "FEVEREIRO", "MARÇO", "ABRIL", "MAIO", "JUNHO",
                          "JULHO", "AGOSTO", "SETEMBRO", "OUTUBRO", "NOVEMBRO", "DEZEMBRO"};
  d.clock = d.hasTime ? hhmm(now) : String("--:--");
  d.date = d.hasTime ? String(weekdays[local.tm_wday]) + " · " + String(local.tm_mday) +
                           " DE " + months[local.tm_mon]
                     : String("SINCRONIZANDO O HORÁRIO");
  d.greeting = d.hasTime ? panelidle::greeting(local.tm_hour) : "";

  const Temp *outside, *room;
  g2Sensors(outside, room);
  d.roomName = room && room->name.length() ? room->name : String("Sala de jogos");
  d.roomTemp = tempText(room, d.fresh);
  d.roomDetail = d.fresh && D.homeFresh && room && room->online && room->hum >= 0
                     ? String(room->hum) + "% de umidade" : String("umidade sem leitura");
  d.outsideName = outside && outside->name.length() ? outside->name : String("Cima fora");
  d.outsideTemp = tempText(outside, d.fresh);

  d.city = D.city.length() ? D.city : String("Clima");
  if (g2WeatherFresh()) {
    d.weatherMain = num(D.wTemp, 0) + "° " + D.wText;
    d.weatherDetail = !D.days.empty() && isfinite(D.days[0].min) && isfinite(D.days[0].max)
        ? "mín. " + num(D.days[0].min, 0) + "° · máx. " + num(D.days[0].max, 0) + "°"
        : String("mín./máx. sem leitura");
    d.weatherAge = "atualizado " + ago(D.wAt);
  } else {
    d.weatherMain = "Clima indisponível";
    d.weatherDetail = "aguardando o Pi";
    d.weatherAge = "";
  }

  int lit = 0, known = 0, total = 0;
  if (!D.lights.empty()) {
    for (const auto& l : D.lights) {
      if (!l.configured) continue;
      total++;
      if (l.ok) { known++; if (l.on) lit++; }
    }
  } else {  // Pi antigo, sem lights.list: as três luzes clássicas
    total = 3;
    if (D.cobOk) { known++; if (D.cobOn) lit++; }
    if (D.wsOk) { known++; if (D.wsOn) lit++; }
    if (D.ceilingConfigured && D.ceilingOk) { known++; if (D.ceilingOn) lit++; }
  }
  char title[64], detail[64];
  panelidle::lightsText(lit, known, total, d.fresh, title, sizeof(title), detail, sizeof(detail));
  d.lightsTitle = title; d.lightsDetail = detail;
  d.lightsLit = d.fresh && lit > 0;

  float watts = 0; int valid = 0;
  if (d.fresh && D.homeFresh)
    for (const auto& p : D.plugs) if (p.online && isfinite(p.w) && p.w >= 0) { watts += p.w; valid++; }
  d.powerMain = valid ? num(watts, 0) + " W" : String("-- W");
  d.powerDetail = d.fresh && D.energyTodayHasData && isfinite(D.energyToday)
      ? num(D.energyToday, 2) + " kWh hoje" +
            (D.tarifa > 0 ? " · R$ " + num(D.energyToday * D.tarifa, 2) : String(""))
      : String("energia do dia sem leitura");

  panelidle::HouseCounts hc;
  for (const auto& door : D.doors) {
    hc.total++;
    if (!door.online) hc.unknown++;
    else if (door.open) { if (door.gate) hc.gatesOpen++; else hc.windowsOpen++; }
  }
  d.house = panelidle::houseState(hc, d.fresh && D.homeFresh);
  panelidle::houseText(hc, d.fresh && D.homeFresh, title, sizeof(title), detail, sizeof(detail));
  d.houseTitle = title; d.houseDetail = detail;
  switch (d.house) {
    case panelidle::House::Open: d.houseLine1 = d.houseTitle; d.houseLine2 = "conferir na casa"; break;
    case panelidle::House::Unknown: d.houseLine1 = "janelas e portão"; d.houseLine2 = "sem leitura"; break;
    case panelidle::House::Stale: d.houseLine1 = "janelas e portão"; d.houseLine2 = "dados em cache"; break;
    default: d.houseLine1 = "janelas e portão"; d.houseLine2 = "fechados"; break;
  }

  bool consoleOn = false, consoleKnown = false;
  String consoleDetail;
  for (const auto& c : D.consoles) {
    if (!consoleFresh(c)) continue;
    consoleKnown = true;
    String name = c.id == "ps5" ? "PS5" : c.id == "xbox" ? "Xbox" : c.name;
    if (c.power == "on") consoleOn = true;
    else if (c.power == "standby") consoleDetail = name + " em repouso";
    else if (c.power != "off" && !consoleDetail.length()) consoleDetail = name + " sem leitura";
  }
  bool pcKnown = d.fresh, tvKnown = d.fresh && D.tvConnected;
  panelidle::equipmentText(d.fresh && D.pcOnline, tvKnown && D.tvPowerKnown && D.tvOn,
                           consoleOn, pcKnown || tvKnown || consoleKnown, d.fresh,
                           title, sizeof(title));
  d.equipTitle = title;
  d.equipDetail = consoleDetail.length() ? consoleDetail
                  : d.fresh && D.tvConnected && !D.tvPowerKnown ? String("TV sem leitura")
                  : String("");
  return d;
}

static void moduleLabel(const String& s, int x, int y, uint32_t color = DIM) {
  String up = s; up.toUpperCase();
  g26Text(up, x, y, F26_M18, color, 420, middle_left, 2);
}

static void moduleBox(int x, int y, int w, int h, bool translucent, bool cobalt = false,
                      bool alert = false) {
  if (cobalt) g26Round(x, y, w, h, 18, COBALT);
  else g26Round(x, y, w, h, 18, MODULE, translucent ? 218 : 255);
  g26Stroke(x, y, w, h, 18, alert ? 2 : 1, alert ? AMBER : BORDER, translucent ? 220 : 255);
}

// Céu da Noite/Fusão: gradiente em faixas, estrelas fixas, lua e horizonte.
static void drawSky(bool moon = true) {
  for (int y = 0; y < H; y += 2) {
    float t = (float)y / H;
    uint32_t top = 0x0A0F24u, mid = 0x120E2Eu, low = 0x190F38u;
    auto mixc = [](uint32_t a, uint32_t b, float k) {
      int r = (int)(((a >> 16) & 255) + (((b >> 16) & 255) - (int)((a >> 16) & 255)) * k);
      int g = (int)(((a >> 8) & 255) + (((b >> 8) & 255) - (int)((a >> 8) & 255)) * k);
      int bl = (int)((a & 255) + ((b & 255) - (int)(a & 255)) * k);
      return (uint32_t)((r << 16) | (g << 8) | bl);
    };
    g26Fill(0, y, W, 2, t < 0.55f ? mixc(top, mid, t / 0.55f) : mixc(mid, low, (t - 0.55f) / 0.45f));
  }
  uint32_t seed = 20261212u;  // determinístico: as estrelas não dançam
  for (int i = 0; i < 110; i++) {
    seed = seed * 1664525u + 1013904223u; int x = (seed >> 8) % W;
    seed = seed * 1664525u + 1013904223u; int y = (seed >> 8) % 520;
    seed = seed * 1664525u + 1013904223u; int a = 60 + (seed >> 8) % 150;
    g26Fill(x, y, (i % 9 == 0) ? 2 : 1, (i % 9 == 0) ? 2 : 1, 0xCBD5E1u, (uint8_t)a);
  }
  if (moon) {
    g26Circle(1146, 104, 44, 0xE2E8F0u);        // lua crescente
    g26Circle(1172, 92, 40, 0x0E1230u);
  }
  g26Circle(640, 1960, 1480, 0x070A18u);        // horizonte curvo
}

static void drawGrid(const Data& d, bool translucent) {
  const int m = 36, gap = 16;
  // Linha 1: relógio, sala, clima.
  moduleBox(m, 36, 560, 300, translucent);
  moduleLabel(d.date, m + 32, 76);
  g26Circle(m + 428, 76, 6, d.fresh ? CYAN : FAINT);
  g26Text(d.fresh ? "online" : "offline · cache", m + 444, 76, F26_R18,
          d.fresh ? DIM : AMBER, 150, middle_left);
  g26Text(d.clock, m + 28, 196, F26_CLOCK, TEXT, 520, middle_left);
  if (d.greeting.length()) g26Text(d.greeting, m + 32, 300, F26_R20, DIM, 300, middle_left);

  moduleBox(612, 36, 300, 300, translucent);
  moduleLabel(d.roomName, 644, 76);
  g26Text(d.roomTemp, 640, 168, F26_B46, TEXT, 260, middle_left);
  g26Text(d.roomDetail, 644, 232, F26_R20, DIM, 260, middle_left);

  moduleBox(928, 36, 316, 300, translucent);
  moduleLabel(d.city, 960, 76);
  g26Text(d.weatherMain, 956, 168, F26_B46, TEXT, 272, middle_left);
  g26Text(d.weatherDetail, 960, 232, F26_R20, DIM, 272, middle_left);
  if (d.weatherAge.length()) g26Text(d.weatherAge, 960, 272, F26_R18, FAINT, 272, middle_left);

  // Linha 2: exterior, luzes (destaque cobalto), consumo.
  moduleBox(m, 352, 300, 190, translucent);
  moduleLabel(d.outsideName, m + 32, 388);
  g26Text(d.outsideTemp, m + 28, 462, F26_B46, TEXT, 260, middle_left);
  g26Text("exterior", m + 32, 510, F26_R20, DIM, 260, middle_left);

  moduleBox(352, 352, 300, 190, translucent, d.lightsLit);
  moduleLabel("Luzes", 384, 388, d.lightsLit ? 0xBFDBFEu : DIM);
  g26Text(d.lightsTitle, 380, 462, F26_B46, TEXT, 260, middle_left);
  g26Text(d.lightsDetail, 384, 510, F26_R20, d.lightsLit ? 0xBFDBFEu : DIM, 260, middle_left);

  moduleBox(668, 352, 576, 190, translucent);
  moduleLabel("Consumo", 700, 388);
  g26Text(d.powerMain, 696, 462, F26_B46, TEXT, 340, middle_left);
  g26Text("agora", 1040, 462, F26_R20, DIM, 120, middle_left);
  g26Text(d.powerDetail, 700, 510, F26_R20, DIM, 520, middle_left);

  // Linha 3: casa, equipamentos, convite ao toque.
  bool alert = d.house == panelidle::House::Open;
  moduleBox(m, 558, 430, 206, translucent, false, alert);
  moduleLabel("Casa", m + 32, 594, alert ? AMBER : DIM);
  g26Text(d.houseTitle, m + 28, 668, F26_B46, alert ? AMBER : TEXT, 390, middle_left);
  g26Text(d.houseDetail, m + 32, 720, F26_R20, DIM, 390, middle_left);

  moduleBox(482, 558, 430, 206, translucent);
  moduleLabel("Equipamentos", 514, 594);
  g26Text(d.equipTitle, 510, 668, F26_B46, TEXT, 390, middle_left);
  if (d.equipDetail.length()) g26Text(d.equipDetail, 514, 720, F26_R20, DIM, 390, middle_left);

  g26Stroke(928, 558, 316, 206, 18, 1, BORDER, translucent ? 220 : 255);
  g26Text("toque em", 1086, 632, F26_R20, DIM, 280, middle_center);
  g26Text("qualquer lugar", 1086, 664, F26_R20, DIM, 280, middle_center);
  g26Text("para acordar", 1086, 696, F26_R20, DIM, 280, middle_center);
}

static void drawNight(const Data& d) {
  drawSky();
  moduleLabel(d.date, 72, 92, 0xA5B4FCu);
  if (!d.fresh) g26Text("offline · dados em cache", 72, 124, F26_R18, AMBER, 420, middle_left);
  g26Text(d.clock, 64, 268, F26_CLOCK, TEXT, 700, middle_left);
  g26Text(d.roomName, 72, 392, F26_R28, 0xC7D2FEu, 320, middle_left);
  g26Text(d.roomTemp, 400, 392, F26_B46, TEXT, 220, middle_left);
  g26Text("· " + d.roomDetail, 560, 392, F26_R28, 0xA5B4FCu, 420, middle_left);
  if (d.greeting.length()) g26Text(d.greeting, 72, 448, F26_R20, DIM, 300, middle_left);

  const int bx = 48, by = 556, bw = 1184, bh = 176;
  g26Round(bx, by, bw, bh, 20, 0x0A0E1Eu, 205);
  g26Stroke(bx, by, bw, bh, 20, 1, 0x2A3358u, 220);
  const int gx[4] = {84, 392, 668, 944};
  for (int i = 1; i < 4; i++) g26Fill(gx[i] - 28, by + 28, 1, bh - 56, 0x2A3358u, 180);
  auto group = [&](int i, const String& name, const String& main, const String& sub,
                   const String& sub2, bool alert = false) {
    moduleLabel(name, gx[i], by + 36, alert ? AMBER : 0xA5B4FCu);
    g26Text(main, gx[i] - 4, by + 88, F26_B30, alert ? AMBER : TEXT, 260, middle_left);
    g26Text(sub, gx[i], by + 126, F26_R18, DIM, 260, middle_left);
    if (sub2.length()) g26Text(sub2, gx[i], by + 152, F26_R18, DIM, 260, middle_left);
  };
  group(0, d.city, d.weatherMain, d.weatherDetail,
        d.outsideName + " " + d.outsideTemp);
  bool alert = d.house == panelidle::House::Open;
  group(1, "Luzes · Casa", d.lightsTitle, d.houseLine1, d.houseLine2, alert);
  group(2, "Consumo", d.powerMain, d.powerDetail, "");
  group(3, "Equipamentos", d.equipTitle, d.equipDetail, "");
  g26Text("toque em qualquer lugar para acordar", W / 2, 764, F26_R18, FAINT, 700, middle_center);
}

}  // namespace idle26

// Ponto de entrada do descanso 2.6: desenha o estilo escolhido pelo dono.
// Sem botões registrados: qualquer toque acorda (Painel.ino consome).
static void drawIdleClock26(panelidle::Style style) {
  g26ResetClip();
  idle26::Data d = idle26::gather();
  switch (style) {
    case panelidle::Style::Night:
      idle26::drawNight(d);
      break;
    case panelidle::Style::Fusion:
      idle26::drawSky(false);  // sem lua: ela cairia atrás dos módulos
      idle26::drawGrid(d, true);
      break;
    default:
      cv->fillScreen(idle26::BG);
      idle26::drawGrid(d, false);
      break;
  }
}

// Seletor das Configurações: três blocos grandes touch-first mais o
// "Ver descanso". Quem chama persiste a escolha e entra no descanso.
static void drawIdleStyleSelector26(int x, int y, int w, panelidle::Style current,
                                    const std::function<void(panelidle::Style)>& onPick,
                                    const std::function<void()>& onPreview) {
  const int gap = 12, h = 60;
  const int bw = (w - gap * 3) / 4;
  const panelidle::Style styles[3] = {panelidle::Style::Grid, panelidle::Style::Night,
                                      panelidle::Style::Fusion};
  for (int i = 0; i < 3; i++) {
    int bx = x + i * (bw + gap);
    bool on = styles[i] == current;
    g26Round(bx, y, bw, h, 12, on ? idle26::COBALT : G6_SURF);
    if (on) g26Stroke(bx, y, bw, h, 12, 2, idle26::COBALT_BRIGHT);
    g26Text(String("Descanso: ") + panelidle::label(styles[i]), bx + bw / 2, y + h / 2,
            F26_M18, on ? idle26::TEXT : G6_DIM, bw - 16, middle_center);
    panelidle::Style s = styles[i];
    addButton(bx, y, bw, h, [onPick, s]() { onPick(s); });
  }
  int bx = x + 3 * (bw + gap);
  g26Round(bx, y, w - 3 * (bw + gap), h, 12, G6_SURF);
  g26Text("Ver descanso", bx + (w - 3 * (bw + gap)) / 2, y + h / 2, F26_M18, G6_TEXT,
          w - 3 * (bw + gap) - 16, middle_center);
  addButton(bx, y, w - 3 * (bw + gap), h, onPreview);
}
