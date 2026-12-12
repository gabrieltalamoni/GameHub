#pragma once
#include "PanelIdleAlert.h"
// GameHub Guition 2.5 — tela cheia 1280x800, layout de 03-LAYOUT.json.
// Incluído em Painel.ino depois de PanelScreens.h: reutiliza o canvas,
// PanelData, navegação, callbacks e comandos existentes. Sem novas chamadas
// de rede, sprites extras, credenciais ou ações físicas não solicitadas.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PanelGfx25.h"

// Paleta exata de 03-LAYOUT.json (palette) — tema grafite da referência.
static constexpr uint32_t G2_BG=0x08090Au, G2_HEADER=0x08090Au;
static constexpr uint32_t G2_SURFACE=0x1E2022u, G2_TILE=0x1E2022u, G2_BORDER=0x303235u;
static constexpr uint32_t G2_TEXT=0xF1F2F3u, G2_DIM=0xB8BABEu, G2_SOFT=0x8A8C90u;
static constexpr uint32_t G2_BLUE=0x76B7FFu, G2_CYAN=0x59C6DBu, G2_GREEN=0x8DDD9Fu;
static constexpr uint32_t G2_AMBER=0xFFBC73u, G2_RED=0xFF929Fu, G2_VIOLET=0xC3A6EDu;
static constexpr uint32_t G2_PILL=0x303236u, G2_BADGE=0x2A2C2Fu;
static constexpr int G2_TOP=76;

enum G2Icon { G2_THERMO, G2_BOLT, G2_SHIELD, G2_LIGHT, G2_MONITOR, G2_TV,
              G2_PS5, G2_XBOX, G2_GEAR, G2_ARROW, G2_POWER, G2_WINDOW, G2_DOOR,
              G2_MOTION, G2_CAMERA };

static inline uint16_t g2C565(uint32_t c) {
  return (uint16_t)((((c >> 16) & 0xF8) << 8) | (((c >> 8) & 0xFC) << 3) | ((c & 0xF8) >> 3));
}
// Badge/trilho: tom do próprio acento sobre o cartão, como na referência.
static inline uint32_t g2Tint(uint32_t accent,uint8_t a) {
  uint16_t v = gh25Blend565(g2C565(G2_TILE), g2C565(accent), a);
  unsigned r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
  return ((r * 255u / 31u) << 16) | ((g * 255u / 63u) << 8) | (b * 255u / 31u);
}
// Fundo já composto do cartão em que o texto será desenhado; usado no blend
// das bordas antialiasadas. Cada cartão define antes de escrever.
static uint16_t g2TextBg = 0x10E5;

// Dado atual: /api/panel recente OU eventos provando "sem mudança" desde a
// última leitura. Idade do painel sozinha não é offline (reserva de 45 s).
static bool g2Fresh() { return dataCurrentNow(); }
// Seletor de cenas de exibição (PanelScenes26.h). Fica aqui porque o cabeçalho
// desenha o botão de acesso antes da inclusão daquele arquivo.
static bool scenePicker = false;
// Título da cena em exibição; vazio usa o título normal da aba.
static String sceneTitleOverride;
// Definidos em PanelScenes26.h, incluído depois deste arquivo.
static void sceneSelect(const String& id);
static bool g2Ready() { return g2Fresh() && !commandBusy; }
static void g2Go(Tab target, bool screens=false) {
  tab=target;
  if(target==T_PC) pcScreensView=screens;
  if(target==T_SHUTDOWN) shutdownResult=D.shutdownJob.length() && !D.shutdownDone;
  confirmKey=""; dirty=true;
}

// Texto pelo atlas A4: sem escala fracionária e sem traço duplicado.
static void g2Text(const String& s,int x,int y,int px,uint32_t color=G2_TEXT,
                   int limit=0,textdatum_t datum=top_left,bool strong=false,float horizontal=1.0f) {
  (void)horizontal;
  const gh25font::Font& f = strong ? (px<=19?gh25font::bold_19:gh25font::bold_23)
                                   : (px<=19?gh25font::regular_18:gh25font::regular_20);
  int box=f.ascent+f.descent;
  int baseline=y+f.ascent;
  if(datum==middle_left||datum==middle_center||datum==middle_right) baseline=y-box/2+f.ascent;
  else if(datum==bottom_left||datum==bottom_center||datum==bottom_right) baseline=y-box+f.ascent;
  gh25TextAligned(f,s,x,baseline,g2C565(color),g2TextBg,datum,limit);
}
static int g2Measure(const String& s,int px,bool strong=false) {
  const gh25font::Font& f = strong ? (px<=19?gh25font::bold_19:gh25font::bold_23)
                                   : (px<=19?gh25font::regular_18:gh25font::regular_20);
  return gh25TextWidth(f,s);
}
static int g2Number(const String& s,int x,int y,int px,uint32_t color,int maxW,bool degree=false) {
  const gh25font::Font& f = px>=40?gh25font::numeros_45:gh25font::numeros_36;
  int baseline=y+f.ascent;
  int width=gh25TextWidth(f,s);
  int radius=degree?max(3,px/9):0;
  int extra=degree?radius*2+8:0;
  int limit=maxW>extra?maxW-extra:maxW;
  gh25Text(f,s,x,baseline,g2C565(color),g2TextBg,limit>0?limit:0);
  if(degree) {
    int dx=x+min(width,limit>0?limit:width)+radius+2,dy=y+radius+6;
    cv->drawCircle(dx,dy,radius,color);
    cv->drawCircle(dx,dy,radius-1,color);
  }
  return width+extra;
}
static void g2Panel(int x,int y,int w,int h) {
  cv->fillRoundRect(x,y,w,h,18,G2_SURFACE);
  cv->drawRoundRect(x,y,w,h,18,G2_BORDER);
  g2TextBg=g2C565(G2_SURFACE);
}
static void g2Tile(int x,int y,int w,int h,uint32_t fill=G2_TILE) {
  cv->fillRoundRect(x,y,w,h,18,fill);cv->drawRoundRect(x,y,w,h,18,G2_BORDER);
  g2TextBg=g2C565(fill);
}
static void g2Line(int x,int y,int X,int Y,uint32_t c,int width=2) {
  cv->drawWideLine(x,y,X,Y,width,c);
}
static void g2Icon(G2Icon kind,int x,int y,uint32_t c,float s=1.0f) {
  auto X=[&](int v){return x+(int)roundf(v*s);};
  auto Y=[&](int v){return y+(int)roundf(v*s);};
  auto L=[&](int a,int b,int e,int f,int width=2){g2Line(X(a),Y(b),X(e),Y(f),c,max(1,(int)roundf(width*s)));};
  auto R=[&](int a,int b,int w,int h,int r){cv->drawRoundRect(X(a),Y(b),max(1,(int)roundf(w*s)),max(1,(int)roundf(h*s)),max(1,(int)roundf(r*s)),c);};
  auto C=[&](int a,int b,int r,bool filled=false){if(filled)cv->fillCircle(X(a),Y(b),max(1,(int)roundf(r*s)),c);else cv->drawCircle(X(a),Y(b),max(1,(int)roundf(r*s)),c);};
  switch(kind) {
    case G2_THERMO:
      R(-5,-15,10,23,5);C(0,10,7);L(0,-8,0,10,3);C(0,10,3,true);break;
    case G2_BOLT:
      cv->fillTriangle(X(-1),Y(-15),X(-11),Y(1),X(3),Y(1),c);
      cv->fillTriangle(X(1),Y(15),X(11),Y(-1),X(-3),Y(-1),c);break;
    case G2_SHIELD:
      L(0,-15,13,-9);L(13,-9,11,6);L(11,6,0,15);L(0,15,-11,6);L(-11,6,-13,-9);L(-13,-9,0,-15);
      L(-5,0,-1,4);L(-1,4,6,-4);break;
    case G2_LIGHT:
      C(0,-4,10);L(-5,5,-4,10);L(5,5,4,10);L(-4,11,4,11);L(-3,15,3,15);break;
    case G2_MONITOR: case G2_TV:
      R(-15,-11,30,22,3);L(-5,14,5,14);L(0,11,0,14);
      if(kind==G2_TV)L(-9,8,9,8,1);
      break;
    case G2_PS5:
      R(-7,-16,14,32,4);L(-10,-16,-10,16,4);L(10,-16,10,16,4);L(-4,-8,-4,8,1);break;
    case G2_XBOX:
      R(-10,-15,20,30,3);L(-7,-10,7,-10,1);C(-4,-6,1,true);C(0,-6,1,true);C(4,-6,1,true);C(5,7,3);break;
    case G2_GEAR:
      C(0,0,10);C(0,0,4);
      for(int a=0;a<360;a+=45){float q=a*0.0174533f;L(roundf(cosf(q)*10),roundf(sinf(q)*10),roundf(cosf(q)*15),roundf(sinf(q)*15),3);}break;
    case G2_ARROW:
      L(-4,-7,3,0);L(3,0,-4,7);break;
    case G2_POWER:
      C(0,1,11);L(0,-13,0,-2,3);break;
    case G2_WINDOW:
      R(-12,-12,24,24,3);L(0,-11,0,11);L(-11,0,11,0);break;
    case G2_DOOR:
      R(-10,-13,20,26,2);C(5,1,2,true);break;
    case G2_MOTION:
      C(1,-10,3,true);L(1,-5,-1,3,3);L(-1,3,-8,13,3);L(-1,3,8,12,3);L(0,-4,9,1,3);L(0,-4,-8,2,3);break;
    case G2_CAMERA:
      R(-13,-9,20,18,3);L(7,-4,14,-9);L(14,-9,14,9);L(14,9,7,4);break;
  }
}
static void g2Title(const String& name,G2Icon ic,int x,int y,int w,uint32_t c,bool arrow=true) {
  g2Icon(ic,x+29,y+29,c);g2Text(name,x+54,y+12,23,G2_TEXT,w-90,top_left,true);
  if(arrow)g2Icon(G2_ARROW,x+w-23,y+29,G2_SOFT,0.9f);
}
static int g2Group(Tab t) {
  if(t==T_HOME || t==T_JOGOS) return 0;
  if(t==T_CASA_MENU || t==T_CASA || t==T_LUZES) return 1;
  if(t==T_EQUIP_MENU || t==T_PC || t==T_TV || t==T_CONSOLES || t==T_SHUTDOWN || t==T_LEDS) return 2;
  if(t==T_CAMERAS)return 3;
  if(t==T_HISTORY)return 4;
  return -1;
}
static bool g2FullScreen(Tab t){return t==T_HOME || t==T_CASA_MENU || t==T_EQUIP_MENU || t==T_JOGOS;}

// Cabeçalho: coordenadas de 03-LAYOUT.json (header).
static void drawTopV2() {
  cv->fillRect(0,0,W,G2_TOP,G2_HEADER);cv->drawFastHLine(0,G2_TOP-1,W,G2_BORDER);
  g2TextBg=g2C565(G2_HEADER);
  const uint32_t logo[]={0x66C0F4u,0x3D8BFFu,0xB98CFFu,0xFF2D3Du,0xF5B400u};
  for(int i=0;i<5;i++)cv->fillRect(18+i*7,27,7,28,logo[i]);
  g2Text("GameHub",62,25,23,G2_TEXT,150,top_left,true);
  const char* titles[]={"Início","Casa","Equipamentos","Câmeras","Histórico"};
  const int nav[5][4]={{213,9,99,58},{317,9,90,58},{412,9,180,58},{597,9,122,58},{724,9,125,58}};
  const Tab targets[]={T_HOME,T_CASA_MENU,T_EQUIP_MENU,T_CAMERAS,T_HISTORY};
  int active=g2Group(tab);
  for(int i=0;i<5;i++){
    int x=nav[i][0],y=nav[i][1],w=nav[i][2],h=nav[i][3];bool on=i==active;
    if(on){cv->fillRoundRect(x,y,w,h,12,G2_PILL);cv->fillRoundRect(x+16,y+h-4,w-32,4,2,G2_BLUE);}
    g2TextBg=g2C565(on?G2_PILL:G2_HEADER);
    g2Text(titles[i],x+w/2,y+29,19,on?G2_TEXT:G2_DIM,w-12,middle_center,on);
    g2TextBg=g2C565(G2_HEADER);
    Tab dest=targets[i];addButton(x,y,w,h,[dest](){g2Go(dest);});
  }
  bool alive=serverAliveNow();cv->fillCircle(878,40,6,alive?G2_GREEN:G2_RED);
  g2Text(alive?(dataCacheNow()?"Pi OK · cache":"Pi OK"):"Pi off",892,40,18,alive?G2_GREEN:G2_RED,78,middle_left,true);
  // Indicador de portão/janela aberta (somente leitura), compacto para
  // caber no cabeçalho 2.5 sem redesenhar: ponto âmbar com a contagem;
  // em cache, cinza. Tocar abre Casa · sensores com os nomes.
  if(panelidlealert::indicatorVisible(panelidlealert::doorIndicator)){
    uint32_t accent=panelidlealert::doorIndicator.stale?G2_SOFT:G2_AMBER;
    cv->fillCircle(992,40,15,accent);
    g2Text(String(panelidlealert::doorIndicator.shown.openTotal()),992,40,18,G2_BG,30,middle_center,true);
    addButton(972,20,40,40,[](){g2Go(T_CASA);});
  }
  long now=nowPi();
  g2Text(now>1700000000?hhmm(now):String("--:--"),1112,40,23,G2_TEXT,96,middle_right,true);
  cv->fillRoundRect(1128,9,62,58,13,0x1A1C1Fu);
  cv->drawRoundRect(1128,9,62,58,13,scenePicker?G2_BLUE:G2_BORDER);
  g2Icon(G2_MONITOR,1159,38,G2_DIM,0.95f);
  addButton(1128,9,62,58,[](){scenePicker=!scenePicker;dirty=true;});
  cv->fillRoundRect(1200,9,62,58,13,0x1A1C1Fu);
  cv->drawRoundRect(1200,9,62,58,13,tab==T_PANEL?G2_BLUE:G2_BORDER);
  g2Icon(G2_GEAR,1231,38,G2_DIM,1.10f);addButton(1200,9,62,58,[](){g2Go(T_PANEL);});
}

static String g2Normalized(String name) {
  name.toLowerCase();name.replace("_"," ");name.replace("-"," ");name.trim();
  while(name.indexOf("  ")>=0)name.replace("  "," ");
  return name;
}
static void g2Sensors(const Temp*& outside,const Temp*& second) {
  // Identidades confirmadas no registro local /api/temperatures dos sensores Tuya.
  outside=nullptr;second=nullptr;int firstCount=0,secondCount=0;
  for(const auto& t:D.temps) {
    if(t.id=="eb606b8989e5d3ddc2oe3u" || (!t.id.length() && g2Normalized(t.name)=="cima fora")){outside=&t;firstCount++;}
    if(t.id=="eb3b16681c19b099a9jtzm" || (!t.id.length() && g2Normalized(t.name)=="sala de jogos")){second=&t;secondCount++;}
  }
  if(firstCount!=1)outside=nullptr;
  if(secondCount!=1)second=nullptr;
}
static bool g2WeatherFresh() {
  // Clima em cache: vale por 1 h do carimbo mesmo com o Pi fora do ar
  // (o selo offline e o "Atualizado há X" dizem que é cache).
  long now=nowPi();
  return D.wOk&&D.wAt>0&&now>=D.wAt&&now-D.wAt<3600&&isfinite(D.wTemp);
}
static String g2TvSource() {
  if(!g2Fresh()||!D.tvConnected||!D.tvPowerKnown||!D.tvOn)return "Entrada indisponível";
  if(D.tvActiveInput.length())return "Entrada "+D.tvActiveInput;
  // app_name permite mostrar o aplicativo, mas "Entrada de TV" não prova HDMI 1/2/3.
  String lower=g2Normalized(D.tvApp);
  if(D.tvApp.length()&&lower!="entrada de tv"&&lower!="tv")return "App: "+D.tvApp;
  return "Entrada não informada";
}
static const ChartSeries* g2TempSeries(const String& id) {
  if(!D.charts.ok)return nullptr;
  for(const auto& item:D.charts.temps)if(item.id==id)return &item.series;
  return nullptr;
}
static void g2OpenSensorHistory(const String& id) {
  historyEnergy=false;
  for(size_t i=0;i<D.temperatureSensors.size();i++)
    if(D.temperatureSensors[i].id==id){historySensor=(int)i;historyDay=14;break;}
  g2Go(T_HISTORY);
}

// Minigráfico: só liga pontos vizinhos com amostra real. Lacuna não é interpolada.
static void g2Spark(int x,int y,int w,int h,const ChartSeries* series,uint32_t color) {
  if(!series || series->points.size()<2 || series->to<=series->from) {
    g2Text("Sem série",x+w/2,y+h/2,18,G2_SOFT,w,middle_center);return;
  }
  float lo=INFINITY,hi=-INFINITY;int valid=0;
  for(const auto& p:series->points)if(p.has&&isfinite(p.v)){lo=min(lo,p.v);hi=max(hi,p.v);valid++;}
  if(valid<2) {
    if(valid==1)for(const auto& p:series->points)if(p.has&&isfinite(p.v)){
      int px=x+(int)((double)(p.t-series->from)/(series->to-series->from)*w);
      cv->fillCircle(px,y+h/2,3,color);
    }
    g2Text("Sem série",x+w/2,y+h/2,18,G2_SOFT,w,middle_center);return;
  }
  if(hi-lo<0.05f){float mid=(hi+lo)/2;lo=mid-0.5f;hi=mid+0.5f;}
  auto px=[&](long t){return x+(int)((double)(t-series->from)/(series->to-series->from)*w);};
  auto py=[&](float v){return y+h-1-(int)((v-lo)/(hi-lo)*(h-2));};
  const int base=y+h-1;
  bool prev=false;int lx=0,ly=0;
  for(const auto& p:series->points) {
    if(!p.has||!isfinite(p.v)){prev=false;continue;}
    int cx=px(p.t),cy=py(p.v);
    if(prev) {
      cv->fillTriangle(lx,ly,cx,cy,cx,base,color);
      cv->fillTriangle(lx,ly,cx,base,lx,base,color);
      g2Line(lx,ly,cx,cy,color,2);
    }
    prev=true;lx=cx;ly=cy;
  }
}

// Barra de brilho com alvo próprio; o cabeçalho do cartão alterna liga/desliga.
static void g2Slider(int x,int y,int w,int h,int val,uint32_t col,std::function<void(int)> set) {
  int r=h/2;
  // Apagado/zerado usa trilho e cursor neutros, como na referência.
  bool lit=val>0;
  cv->fillRoundRect(x,y,w,h,r,lit?g2Tint(col,58):0x393B3Eu);
  int fw=w*constrain(val,0,100)/100;
  if(fw>0)cv->fillRoundRect(x,y,fw,h,max(1,min(r,fw/2)),col);
  int kx=constrain(x+fw,x+8,x+w-8);
  cv->fillRoundRect(kx-5,y+8,10,h-16,5,lit?0xFFFFFFu:0x54575Bu);
  addButton(x-10,y-8,w+20,h+16,[set,x,w](){set(constrain((tapX-x)*100/max(1,w),5,100));});
}

// ---- Cartões da Home -------------------------------------------------------

static void g2TempTile(int x,int y,int w,int h,const char* fallback,uint32_t accent,const Temp* sensor) {
  g2Panel(x,y,w,h);
  cv->fillCircle(x+36,y+35,22,g2Tint(accent,46));g2Icon(G2_THERMO,x+36,y+35,accent,1.15f);
  String name=sensor&&sensor->name.length()?sensor->name:String(fallback);
  g2Text(name,x+84,y+16,18,G2_DIM,w-110,top_left,true);
  g2Icon(G2_ARROW,x+w-23,y+35,G2_SOFT,0.9f);
  bool ok=g2Fresh()&&D.homeFresh&&sensor&&sensor->online&&isfinite(sensor->temp);
  // O círculo do ícone termina em y+57; o número começa em y+62 para não invadi-lo.
  if(ok)g2Number(num(sensor->temp),x+18,y+62,42,accent,150,true);
  else g2Text("--",x+18,y+62,42,G2_SOFT,150,top_left,true);
  String humidity=ok&&sensor->hum>=0&&sensor->hum<=100?String(sensor->hum)+"% umid.":String("Sem leitura");
  g2Text(humidity,x+18,y+118,18,G2_DIM,150);
  String id=sensor?sensor->id:String("");
  g2Spark(x+174,y+64,104,62,g2TempSeries(id),accent);
  g2Text("24 h",x+226,y+130,18,G2_SOFT,60,top_center);
  addButton(x,y,w,h,[id](){g2OpenSensorHistory(id);});
}
static void g2WeatherTile(int x,int y,int w,int h) {
  g2Panel(x,y,w,h);
  bool weather=g2WeatherFresh();
  if(weather)weatherIcon(D.wText,x+39,y+45,false);
  else g2Icon(G2_THERMO,x+39,y+45,G2_SOFT,1.0f);
  if(weather)g2Number(num(D.wTemp,0),x+82,y+8,42,G2_TEXT,120,true);
  else g2Text("--",x+82,y+8,42,G2_SOFT,120,top_left,true);
  g2Text(weather?D.wText:String("Clima indisponível"),x+82,y+56,18,G2_DIM,150);
  cv->drawFastVLine(x+234,y+14,h-28,G2_BORDER);
  g2Text("Clima · internet",x+250,y+18,18,G2_DIM,200);
  String mm="-- / --";
  // days[0] é o dia local retornado pelo provedor. Não reutilizar previsão vencida.
  if(weather&&!D.days.empty()&&isfinite(D.days[0].min)&&isfinite(D.days[0].max)) {
    time_t now=nowPi();struct tm lt={};localtime_r(&now,&lt);char today[16]={};
    strftime(today,sizeof(today),"%Y-%m-%d",&lt);
    if(D.days[0].date==today)mm=num(D.days[0].min,0)+"° / "+num(D.days[0].max,0)+"°";
  }
  g2Text("Mín. "+mm.substring(0,mm.indexOf(" / ")),x+250,y+48,19,G2_BLUE,150,top_left,true);
  g2Text("Máx. "+mm.substring(mm.indexOf(" / ")+3),x+472,y+48,19,G2_AMBER,120,top_left,true);
  addButton(x,y,w,h,[](){g2Go(T_CASA);});
}
static void g2EnergyTile(int x,int y,int w,int h) {
  g2Panel(x,y,w,h);
  cv->fillCircle(x+36,y+35,22,g2Tint(G2_VIOLET,46));g2Icon(G2_BOLT,x+36,y+35,G2_VIOLET,1.15f);
  g2Text("Consumo",x+66,y+16,18,G2_DIM,w-100,top_left,true);
  g2Icon(G2_ARROW,x+w-23,y+35,G2_SOFT,0.9f);
  float watts=0;int valid=0;
  if(g2Fresh()&&D.homeFresh)for(const auto& p:D.plugs)if(p.online&&isfinite(p.w)&&p.w>=0){watts+=p.w;valid++;}
  bool partial=valid>0&&(size_t)valid<D.plugs.size();
  if(valid) {
    int nw=g2Number(num(watts,0),x+18,y+66,45,G2_AMBER,104);
    g2Text("W",x+24+nw,y+86,23,G2_AMBER,40,top_left,true);
  } else g2Text("-- W",x+18,y+66,45,G2_SOFT,104,top_left,true);
  g2Text(partial?"Agora · parcial":"Agora",x+18,y+132,18,G2_DIM,w-38);
  g2Spark(x+162,y+68,116,70,&D.charts.energy,G2_VIOLET);
  g2Text("Hoje",x+220,y+140,18,G2_SOFT,60,top_center);
  cv->drawFastHLine(x+18,y+166,w-36,G2_BORDER);
  const bool hasToday=g2Fresh()&&D.energyTodayHasData&&isfinite(D.energyToday);
  bool dayPartial=!D.homeFresh;
  for(const auto& item:D.energyDevices)if(item.present&&!item.todayHasData)dayPartial=true;
  g2Text(hasToday&&dayPartial?"Consumo diário · parcial":"Consumo diário",x+18,y+194,18,G2_DIM,w-38);
  g2Text(hasToday?num(D.energyToday,2)+" kWh":String("-- kWh"),x+18,y+224,19,G2_TEXT,151,top_left,true);
  g2Text(hasToday&&D.tarifa>0?"R$ "+num(D.energyToday*D.tarifa,2):String("R$ --"),
         x+w-18,y+224,19,G2_TEXT,143,top_right,true);
  addButton(x,y,w,h,[](){historyEnergy=true;g2Go(T_HISTORY);});
}

// Janelas ilustradas: leitura apenas, sem comando físico. Portões ficam em Casa.
static void g2WindowsTile(int x,int y,int w,int h) {
  g2Panel(x,y,w,h);
  int total=0,known=0,open=0;
  if(g2Fresh()&&D.homeFresh)for(const auto& d:D.doors)if(!d.gate){
    total++;if(d.online){known++;if(d.open)open++;}
  }
  String count;
  uint32_t countCol=G2_DIM;
  if(!total)count="Sem janelas";
  else if(!known)count="Sem leitura";
  else if(open){count=String(open)+(open==1?" aberta":" abertas");countCol=G2_AMBER;}
  else if(known==total){count=String(known)+(known==1?" fechada":" fechadas");countCol=G2_GREEN;}
  else {count=String(total-known)+" sem leitura";countCol=G2_AMBER;}
  g2Text("Janelas",x+16,y+12,19,G2_DIM,120,top_left,true);
  g2Text(count,x+w-16,y+12,19,countCol,180,top_right,true);
  if(!total) {
    g2Text("Nenhuma janela cadastrada",x+w/2,y+96,18,G2_SOFT,w-40,middle_center);
    addButton(x,y,w,h,[](){g2Go(T_CASA);});
    return;
  }
  // Ordem estável por nome; o total real aparece no cabeçalho mesmo com corte.
  std::vector<const Door*> list;
  for(const auto& d:D.doors)if(!d.gate)list.push_back(&d);
  std::sort(list.begin(),list.end(),[](const Door* a,const Door* b){return a->name<b->name;});
  const int centers[3]={996,1102,1208};
  for(int i=0;i<3;i++) {
    int cx=centers[i];
    if(i>=(int)list.size())break;
    const Door* d=list[i];
    bool ok=g2Fresh()&&D.homeFresh&&d->online;
    if(!ok)gh25Color(gh25::window_unknown,cx,y+83,g2TextBg);
    else if(d->open)gh25Color(gh25::window_open,cx,y+83,g2TextBg);
    else gh25Color(gh25::window_closed,cx,y+83,g2TextBg);
    g2Text(d->name,cx,y+130,18,G2_TEXT,96,top_center,true);
    g2Text(ok?(d->open?"Aberta":"Fechada"):String("Sem leitura"),cx,y+152,18,
           ok?(d->open?G2_AMBER:G2_GREEN):G2_SOFT,96,top_center,true);
  }
  if(list.size()>3)g2Text("+"+String((int)list.size()-3),x+w-16,y+152,18,G2_SOFT,60,top_right,true);
  addButton(x,y,w,h,[](){g2Go(T_CASA);});
}
static void g2MotionTile(int x,int y,int w,int h) {
  g2Panel(x,y,w,h);
  bool motion=g2Fresh()&&D.homeFresh&&D.hasMotion&&D.motionOnline&&D.lastSeen>0;
  String seen=motion?ago(D.lastSeen):String("Sem leitura");
  cv->fillRoundRect(x+18,y+12,42,43,10,g2Tint(G2_CYAN,46));g2Icon(G2_MOTION,x+39,y+33,G2_CYAN,0.8f);
  g2Text("Movimento",x+72,y+14,18,G2_DIM,w-92);
  g2Text(D.motionName.length()?D.motionName:String("Sem sensor"),x+72,y+40,19,G2_TEXT,w-200,top_left,true);
  g2Text(seen,x+w-18,y+42,19,motion?G2_CYAN:G2_DIM,132,top_right,true);
  addButton(x,y,w,h,[](){g2Go(T_CASA);});
}

// Luzes com símbolo próprio: gamepad, mesa e teto em máscara A8.
static void g2LightTile(int x,int y,int w,int h,const String& name,const String& dev,
                        bool configured,bool ok,bool on,int bri,uint32_t accent,
                        const gh25::AlphaImage& mask) {
  LightItem item; bool hasItem=false;
  for(const auto& li:D.lights) if(li.id==dev){item=lightDisplay(li,millis());hasItem=true;}
  if(hasItem){configured=item.configured;on=item.on;bri=item.bri;}
  bool known=hasItem?(lightKnown(item)||item.pendingPhase>0):(g2Fresh()&&configured&&ok);
  bool active=known&&on;
  g2Tile(x,y,w,h,active?0x203044u:G2_TILE);
  uint32_t badge=active?accent:G2_SOFT;
  uint16_t badgeBg=g2C565(g2Tint(accent,58));
  cv->fillCircle(x+37,y+63,25,g2Tint(accent,58));
  gh25Alpha(mask,x+37,y+63,g2C565(badge),badgeBg);
  g2Text(name,x+74,y+26,19,G2_TEXT,w-90,top_left,true);
  String status=!configured?"Indisponível":!known?"Sem leitura"
    :item.pendingPhase==1?String("Enviando…"):item.pendingPhase==2?String("Aguardando…")
    :active?String(constrain(bri,0,100))+"% · Acesa"+(item.stale?" · cache":""):String("0% · Apagada");
  g2Text(status,x+74,y+62,18,active?G2_GREEN:G2_DIM,w-90,top_left,true);
  g2Slider(x+220,y+35,168,56,active?constrain(bri,0,100):0,accent,[dev,item,hasItem,known](int v){
    if(!known){toast("Sem leitura desta luz. Nada foi comandado.");return;}
    if(hasItem)lightBri(item,v,millis());
    else if(sendCommand("/api/lights","{\"dev\":"+jsonStr(dev)+",\"bri\":"+String(v)+",\"on\":true}"))
      toast("Brilho "+String(v)+"%");
  });
  addButton(x,y,204,h,[dev,known,on,item,hasItem](){
    if(!known){toast("Sem leitura desta luz. Nada foi comandado.");return;}
    if(hasItem)lightToggle(item,millis());
    else sendCommand("/api/lights","{\"dev\":"+jsonStr(dev)+",\"on\":"+String(on?"false":"true")+"}");
  });
}

// Equipamento com dois comandos individuais e área de detalhes separada.
struct G2Power {
  const char* onLabel; const char* offLabel;
  bool canOn, canOff;
  std::function<void()> on, off;
};
static void g2PowerTile(int x,int y,int w,int h,const String& name,const String& status,
                        const String& detail,G2Icon icon,uint32_t state,uint32_t accent,Tab dest,
                        const int* onRect,const int* offRect,const G2Power& p,
                        const gh25::AlphaImage* sym=nullptr,uint32_t symBg=0,uint32_t symFg=0) {
  g2Tile(x,y,w,h);
  if(sym){
    // Símbolo de identidade: fundo e cor fixos, independentes do estado.
    cv->fillCircle(x+37,y+42,24,symBg);
    gh25Alpha(*sym,x+37,y+42,g2C565(symFg),g2C565(symBg));
  } else {
    cv->fillRoundRect(x+11,y+15,48,54,12,g2Tint(accent,46));g2Icon(icon,x+35,y+42,accent,1.05f);
  }
  g2Text(name,x+84,y+38,19,G2_TEXT,w-110,middle_left,true);
  g2Icon(G2_ARROW,x+w-22,y+41,G2_SOFT,0.9f);
  cv->fillCircle(x+90,y+68,5,state);
  g2Text(status,x+102,y+68,19,state,w-124,middle_left,true);
  if(detail.length())g2Text(detail,x+84,y+92,18,G2_DIM,w-104,middle_left);
  auto button=[&](const int* r,const char* label,bool enabled,bool danger,std::function<void()> fn){
    uint32_t fill=enabled?(danger?0x462B33u:0x29463Du):G2_TILE;
    uint32_t fg=enabled?(danger?0xFF929Fu:0x8DDD9Fu):G2_SOFT;
    cv->fillRoundRect(r[0],r[1],r[2],r[3],17,fill);
    g2TextBg=g2C565(fill);
    // Ponto de estado antes do rótulo, como na referência.
    int tw=g2Measure(label,19,true);
    int cx=r[0]+r[2]/2-(tw+12)/2;
    cv->fillCircle(cx+4,r[1]+r[3]/2,4,fg);
    g2Text(label,cx+12,r[1]+r[3]/2,19,fg,tw+2,middle_left,true);
    g2TextBg=g2C565(G2_TILE);
    if(enabled)addButton(r[0],r[1],r[2],r[3],fn);
  };
  button(onRect,p.onLabel,p.canOn,false,p.on);
  button(offRect,p.offLabel,p.canOff,true,p.off);
  addButton(x,y,w-8,99,[dest](){g2Go(dest);});
}
static void g2BottomButton(int x,int y,int w,int h,const String& label,uint32_t fill,uint32_t dot,
                           std::function<void()> cb,bool monitor=false) {
  cv->fillRoundRect(x,y,w,h,17,fill);
  g2TextBg=g2C565(fill);
  if(monitor){g2Icon(G2_MONITOR,x+21,y+h/2,G2_BLUE,0.7f);g2Text(label,x+38,y+h/2,19,G2_TEXT,w-46,middle_left,true);}
  else{cv->fillCircle(x+17,y+h/2,6,dot);g2Text(label,x+30,y+h/2,19,G2_TEXT,w-38,middle_left,true);}
  addButton(x,y,w,h,cb);
}

static void drawHomeV2() {
  const Temp *outside,*other;g2Sensors(outside,other);
  g2TempTile(18,84,296,166,"Cima Fora",G2_AMBER,outside);
  g2TempTile(326,84,296,166,"Sala de jogos",G2_CYAN,other);
  g2WeatherTile(18,262,604,90);
  g2EnergyTile(634,84,296,268);
  g2WindowsTile(942,84,320,175);
  g2MotionTile(942,270,320,82);
  g2LightTile(18,364,406,126,"Consoles","cob",true,D.cobOk,D.cobOn,D.cobBri,G2_AMBER,gh25::gamepad);
  g2LightTile(437,364,406,126,"Mesa PC","ws",true,D.wsOk,D.wsOn,D.wsBri,G2_VIOLET,gh25::desk);
  g2LightTile(856,364,406,126,"LED teto","ceiling",D.ceilingConfigured,D.ceilingOk,D.ceilingOn,D.ceilingBri,G2_AMBER,gh25::ceiling);

  bool fresh=g2Fresh();
  bool pcMetrics=fresh&&D.pcOnline&&D.pcMetricsFresh&&D.pcMetricsAt>0&&nowPi()-D.pcMetricsAt<=30&&nowPi()>=D.pcMetricsAt;
  String pc=fresh?(D.pcOnline?String("Ligado"):D.pcWaking?String("Ligando..."):String("Sem conexão")):String("Sem leitura");
  String pcDetail=pcMetrics?"CPU "+metric(D.cpuTemp,"°",true)+" · GPU "+metric(D.gpuTemp,"°",true):String("Sem telemetria");
  const int pcOn[4]={30,611,133,44},pcOff[4]={169,611,133,44};
  g2PowerTile(18,502,296,162,"PC",pc,pcDetail,G2_MONITOR,fresh&&D.pcOnline?G2_GREEN:G2_DIM,G2_BLUE,T_PC,
    pcOn,pcOff,G2Power{"Ligar","Desligar",
      g2Ready()&&fresh&&!D.pcOnline&&!D.pcWaking,
      g2Ready()&&fresh&&D.pcOnline,
      [](){if(sendCommand("/api/pc","{\"action\":\"on\"}"))toast("Acordando o PC...");},
      [](){if(!confirmed("pc-off"))return;
           if(sendCommand("/api/pc","{\"action\":\"off\"}"))toast("Desligando o PC...");}});

  String tv=!fresh||!D.tvConnected||!D.tvPowerKnown?"Sem leitura":D.tvOn?"Ligada":"Desligada";
  const int tvOn[4]={338,611,133,44},tvOff[4]={477,611,133,44};
  g2PowerTile(326,502,296,162,"TV",tv,g2TvSource(),G2_TV,fresh&&D.tvConnected&&D.tvOn?G2_GREEN:G2_DIM,G2_BLUE,T_TV,
    tvOn,tvOff,G2Power{"Ligar","Desligar",
      g2Ready()&&fresh&&D.tvConnected&&D.tvPowerKnown&&!D.tvOn,
      g2Ready()&&fresh&&D.tvConnected&&D.tvPowerKnown&&D.tvOn,
      [](){if(sendCommand("/api/tv","{\"action\":\"on\"}"))toast("Ligando a TV...");},
      [](){if(sendCommand("/api/tv","{\"action\":\"off\"}"))toast("Desligando a TV...");}});

  const char* ids[2]={"ps5","xbox"};
  const int rects[2][2][4]={{{646,611,133,44},{785,611,133,44}},{{954,611,145,44},{1105,611,145,44}}};
  const int pos[2][4]={{634,502,296,162},{942,502,320,162}};
  for(int i=0;i<2;i++){
    String id=ids[i];const Console* con=nullptr;
    for(const auto& c:D.consoles)if(c.id==id){con=&c;break;}
    bool available=con&&D.consoleApi&&consoleFresh(*con);
    String status=available?consolePower(*con):String("Sem leitura");
    if(status=="Estado desconhecido")status="Desconhecido";
    uint32_t col=available&&con->power=="on"?G2_GREEN:available&&con->power=="standby"?G2_AMBER:G2_DIM;
    bool canWake=available&&con->canWake&&!con->busy&&con->power!="on";
    bool canSleep=available&&con->canSleep&&!con->busy&&con->power=="on";
    bool isPs5=i==0;
    G2Power power;
    power.onLabel="Ligar";
    power.offLabel=isPs5?"Repouso":"Desligar";
    power.canOn=canWake;
    power.canOff=canSleep;
    power.on=[id](){if(!g2Ready())return;
             if(sendCommand("/api/consoles/jobs","{\"console\":"+jsonStr(id)+",\"action\":\"wake\"}"))toast("Acordando...");};
    power.off=[id,isPs5](){if(!g2Ready())return;
             if(!confirmed(String("console-sleep-")+id))return;
             if(sendCommand("/api/consoles/jobs","{\"console\":"+jsonStr(id)+",\"action\":\"sleep\"}"))
               toast(isPs5?"Colocando em repouso...":"Desligando...");};
    g2PowerTile(pos[i][0],pos[i][1],pos[i][2],pos[i][3],isPs5?"PS5":"Xbox",status,"",
      isPs5?G2_PS5:G2_XBOX,col,isPs5?0x82AFFFu:G2_GREEN,T_CONSOLES,
      rects[i][0],rects[i][1],power,
      isPs5?&gh25::playstation:&gh25::xbox,
      isPs5?0x173A70u:0x165029u,isPs5?0xF0F6FFu:0xF0FFF3u);
  }

  g2TextBg=g2C565(G2_BG);
  g2Text("Cenas de luz",18,679,18,G2_DIM,300);
  g2Text("Atalhos",634,679,18,G2_DIM,300);
  g2BottomButton(18,707,142,75,"Setup",0x1E3A32u,G2_CYAN,[](){
    if(dataCurrentNow()&&sendCommand("/api/lights","{\"scene\":\"jogar\"}"))toast("Cena Setup...");});
  g2BottomButton(172,707,142,75,"Filme",0x2E2440u,G2_VIOLET,[](){
    if(dataCurrentNow()&&sendCommand("/api/lights","{\"scene\":\"filme\"}"))toast("Cena Filme...");});
  g2BottomButton(326,707,142,75,"Noite",0x1F3350u,G2_BLUE,[](){
    if(dataCurrentNow()&&sendCommand("/api/lights","{\"scene\":\"noite\"}"))toast("Cena Noite...");});
  g2BottomButton(480,707,142,75,"Apagar",G2_PILL,G2_SOFT,[](){
    if(dataCurrentNow()&&sendCommand("/api/lights","{\"scene\":\"apagar\"}"))toast("Apagando...");});
  g2BottomButton(634,707,204,75,"Telas do PC",0x1F3350u,G2_BLUE,[](){g2Go(T_PC,true);},true);
  g2BottomButton(850,707,122,75,"Telas",G2_PILL,G2_SOFT,[](){scenePicker=true;dirty=true;});
  bool ready=g2Ready()&&D.shutdownApi&&D.shutdownCanStart;
  bool asking=confirmKey=="shutdown-all"&&millis()-confirmAt<5000;
  cv->fillRoundRect(984,707,278,75,17,asking?0x823B46u:ready?0x4A2730u:G2_TILE);
  g2TextBg=g2C565(asking?0x823B46u:ready?0x4A2730u:G2_TILE);
  g2Icon(G2_POWER,1006,744,ready?G2_RED:G2_SOFT,0.85f);
  g2Text(asking?"Confirmar?":"Desligar tudo",1024,720,19,ready?G2_TEXT:G2_SOFT,230,top_left,true);
  g2Text(ready?(asking?"Toque novamente":"2 toques"):"Indisponível",1024,748,18,ready?G2_RED:G2_SOFT,230,top_left,true);
  addButton(984,707,278,75,[](){
    if(!g2Ready()||!D.shutdownApi||!D.shutdownCanStart)return;
    if(!confirmed("shutdown-all"))return;
    if(sendCommand("/api/shutdown/jobs","{\"confirmed\":true}")){
      g2Go(T_SHUTDOWN);shutdownResult=true;toast("Desligamento em andamento...");
    }
  });
}

// ---- Menus: cinco áreas com as páginas internas existentes ------------------

static void g2MenuTile(int x,int y,int w,int h,const String& title,const String& sub,G2Icon icon,
                       uint32_t color,std::function<void()> fn) {
  g2Panel(x,y,w,h);cv->fillRoundRect(x+23,y+40,74,74,15,G2_TILE);
  g2Icon(icon,x+60,y+77,color,1.5f);g2Text(title,x+118,y+46,23,G2_TEXT,w-155,top_left,true);
  g2Text(sub,x+118,y+96,18,G2_DIM,w-156);
  g2Icon(G2_ARROW,x+w-26,y+h/2,G2_SOFT);addButton(x,y,w,h,fn);
}
static void drawCasaMenuV2() {
  g2TextBg=g2C565(G2_BG);
  g2Text("Casa",24,101,23,G2_TEXT,600,top_left,true);
  g2MenuTile(24,160,608,184,"Sensores e segurança","Sensores, janelas, portões e movimento",G2_THERMO,G2_AMBER,[](){g2Go(T_CASA);});
  g2MenuTile(648,160,608,184,"Iluminação","Fitas, teto, RGB e Tuya",G2_LIGHT,G2_AMBER,[](){g2Go(T_LUZES);});
  g2MenuTile(24,356,608,184,"Consumo de energia","Leituras e histórico",G2_BOLT,G2_AMBER,[](){historyEnergy=true;g2Go(T_HISTORY);});
  g2MenuTile(648,356,608,184,"Temperaturas","Histórico dos sensores físicos",G2_THERMO,G2_CYAN,[](){historyEnergy=false;g2Go(T_HISTORY);});
  g2MenuTile(24,552,608,184,"Câmeras","Quadro 2 × 2 do DVR",G2_CAMERA,G2_BLUE,[](){g2Go(T_CAMERAS);});
}
static void drawEquipMenuV2() {
  g2TextBg=g2C565(G2_BG);
  g2Text("Equipamentos",24,101,23,G2_TEXT,650,top_left,true);
  g2MenuTile(24,160,608,184,"PC e telemetria","Temperaturas, uso e energia",G2_MONITOR,G2_BLUE,[](){g2Go(T_PC);});
  g2MenuTile(648,160,608,184,"Telas do PC","Presets dos três monitores físicos",G2_MONITOR,G2_BLUE,[](){g2Go(T_PC,true);});
  g2MenuTile(24,356,608,184,"TV do quarto","Entrada, volume, aplicativos e controle",G2_TV,G2_BLUE,[](){g2Go(T_TV);});
  g2MenuTile(648,356,608,184,"PS5 e Xbox","Ligar, repousar e desligar",G2_PS5,G2_CYAN,[](){g2Go(T_CONSOLES);});
  g2MenuTile(24,552,608,184,"Cenas de energia","Operações com confirmação",G2_POWER,G2_RED,[](){g2Go(T_SHUTDOWN);});
  g2MenuTile(648,552,608,184,"Controle Universal","LEDs e comandos IR/RF permitidos",G2_LIGHT,G2_VIOLET,[](){g2Go(T_LEDS);});
}
