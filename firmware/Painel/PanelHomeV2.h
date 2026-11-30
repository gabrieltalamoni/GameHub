#pragma once
// GameHub Guition 2.3 — layout 1280x720 aprovado em 30/11/2026.
// Incluído em Painel.ino depois de PanelScreens.h: reutiliza o canvas, fontes,
// PanelData, navegação, callbacks e comandos existentes. Sem novas chamadas
// de rede, bitmaps externos, sprites extras, credenciais ou ações físicas.
// SPDX-License-Identifier: GPL-3.0-or-later

static constexpr uint32_t G2_BG=0x0B101Bu, G2_HEADER=0x0D1422u;
static constexpr uint32_t G2_SURFACE=0x151E2Du, G2_TILE=0x1C283Bu, G2_BORDER=0x29374Au;
static constexpr uint32_t G2_TEXT=0xF1F5FAu, G2_DIM=0xA9B6C8u, G2_SOFT=0x7F91A8u;
static constexpr uint32_t G2_BLUE=0x4B9CFFu, G2_CYAN=0x67D9D0u, G2_GREEN=0x68D89Du;
static constexpr uint32_t G2_AMBER=0xFFC578u, G2_RED=0xFF8B91u, G2_VIOLET=0xC1A0FFu;
static constexpr int G2_TOP=80;

enum G2Icon { G2_THERMO, G2_BOLT, G2_SHIELD, G2_LIGHT, G2_MONITOR, G2_TV,
              G2_PS5, G2_XBOX, G2_GEAR, G2_ARROW, G2_POWER, G2_WINDOW, G2_DOOR,
              G2_MOTION, G2_CAMERA };

static bool g2Fresh() { return D.ok && netOk && millis()-D.gotAt<15000; }
static bool g2Ready() { return g2Fresh() && !commandBusy; }
static void g2Go(Tab target, bool screens=false) {
  tab=target;
  if(target==T_PC) pcScreensView=screens;
  if(target==T_SHUTDOWN) shutdownResult=D.shutdownJob.length() && !D.shutdownDone;
  confirmKey=""; dirty=true;
}
static void g2Text(const String& s,int x,int y,int px,uint32_t color=G2_TEXT,
                   int limit=0,textdatum_t datum=top_left,bool strong=false,float horizontal=1.15f) {
  const lgfx::IFont* f=px>=34?F_L:px>=23?F_M:F_S;
  const int nominal=px>=34?40:px>=23?28:20;
  const float scale=(float)px/nominal*1.08f,stretch=horizontal/1.08f;
  // As fontes nativas não são DejaVu Sans Bold. Duplo traço horizontal
  // aproxima o peso visual da referência; ajustar após captura física.
  if(strong) {
    text(s,x+1,y,f,color,limit>2?limit-2:limit,datum,scale,stretch);
    text(s,x+2,y,f,color,limit>2?limit-2:limit,datum,scale,stretch);
    text(s,x+1,y+1,f,color,limit>2?limit-2:limit,datum,scale,stretch);
  }
  text(s,x,y,f,color,limit>2?limit-2:limit,datum,scale,stretch);
}
static int g2Number(const String& s,int x,int y,int px,uint32_t color,int maxW,bool degree=false) {
  float scale=(float)px/72.0f,wide=scale*1.12f,high=scale*1.05f;
  cv->setFont(F_NUM_L);cv->setTextSize(wide,high);cv->setTextColor(color);cv->setTextDatum(top_left);
  int radius=degree?max(4,px/8):0;
  int extra=degree?radius*2+9:2;
  int width=cv->textWidth(s);
  if(maxW>extra && width+extra>maxW && width>0) {
    float fit=float(maxW-extra)/width;wide*=fit;high*=fit;cv->setTextSize(wide,high);width=cv->textWidth(s);
  }
  cv->drawString(s,x,y);
  cv->drawString(s,x+1,y);cv->drawString(s,x+2,y);cv->drawString(s,x+1,y+1);
  if(degree) {
    int dx=x+width+radius+3,dy=y+radius+7;
    cv->drawCircle(dx,dy,radius,color);
    cv->drawCircle(dx,dy,radius-1,color);
    cv->drawCircle(dx,dy,radius-2,color);
  }
  cv->setTextSize(1.0f);
  return width+extra;
}
static void g2Panel(int x,int y,int w,int h) {
  cv->fillRoundRect(x,y,w,h,15,G2_SURFACE);
  cv->drawRoundRect(x,y,w,h,15,G2_BORDER);
}
static void g2Tile(int x,int y,int w,int h,uint32_t fill=G2_TILE) {
  cv->fillRoundRect(x,y,w,h,12,fill);cv->drawRoundRect(x,y,w,h,12,G2_BORDER);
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
      cv->fillTriangle(X(-2),Y(-15),X(-12),Y(2),X(7),Y(2),c);
      cv->fillTriangle(X(-5),Y(15),X(12),Y(-5),X(-1),Y(-5),c);break;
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
  g2Icon(ic,x+29,y+29,c);g2Text(name,x+54,y+12,28,G2_TEXT,w-90,top_left,true);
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
static void drawTopV2() {
  cv->fillRect(0,0,W,G2_TOP,G2_HEADER);cv->drawFastHLine(0,G2_TOP-1,W,G2_BORDER);
  const uint32_t logo[]={0x66C0F4u,0x3D8BFFu,0xB98CFFu,0xFF2D3Du,0xF5B400u};
  for(int i=0;i<5;i++)cv->fillRect(22+i*6,27,6,27,logo[i]);
  g2Text("GameHub",62,28,27,G2_TEXT,155,top_left,true);
  const char* titles[]={"Início","Casa","Equipamentos","Câmeras","Histórico"};
  const int widths[]={113,105,188,137,137};
  const Tab targets[]={T_HOME,T_CASA_MENU,T_EQUIP_MENU,T_CAMERAS,T_HISTORY};
  int x=225,active=g2Group(tab);
  for(int i=0;i<5;i++){
    int w=widths[i];bool on=i==active;
    if(on){cv->fillRoundRect(x,7,w,65,12,0x223A57u);cv->fillRoundRect(x+16,68,w-32,4,2,G2_BLUE);}
    g2Text(titles[i],x+w/2,40,23,on?G2_TEXT:G2_DIM,w-12,middle_center,on,1.10f);
    Tab dest=targets[i];addButton(x,7,w,65,[dest](){g2Go(dest);});x+=w+6;
  }
  bool fresh=g2Fresh();cv->fillCircle(952,40,6,fresh?G2_GREEN:G2_RED);
  g2Text(fresh?"Pi OK":"Pi off",966,40,20,fresh?G2_GREEN:G2_RED,78,middle_left,true);
  long now=nowPi();
  g2Text(now>1700000000?hhmm(now):String("--:--"),1178,40,42,G2_TEXT,132,middle_right,true,1.10f);
  cv->fillRoundRect(1195,7,66,66,13,G2_TILE);
  cv->drawRoundRect(1195,7,66,66,13,tab==T_PANEL?G2_BLUE:G2_BORDER);
  g2Icon(G2_GEAR,1228,40,G2_DIM,1.12f);addButton(1195,7,66,66,[](){g2Go(T_PANEL);});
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
static void g2DrawSensor(const Temp* sensor,const char* fallback,int x,int y,int w,uint32_t accent) {
  bool available=g2Fresh()&&D.homeFresh&&sensor&&sensor->online;
  bool ok=available&&isfinite(sensor->temp);
  String name=String(fallback)=="Cima Fora"?String("Cima Fora"):sensor?sensor->name:String(fallback);
  g2Text(name,x,y+64,23,G2_DIM,w,top_left);
  if(ok)g2Number(num(sensor->temp),x,y+95,51,accent,w,true);
  else g2Text("--",x,y+95,51,G2_SOFT,w,top_left,true);
  String humidity=available&&sensor->hum>=0&&sensor->hum<=100?String(sensor->hum)+"% umid.":String("Sem leitura");
  g2Text(humidity,x,y+154,22,G2_DIM,w);
}
static bool g2WeatherFresh() {
  long now=nowPi();
  return g2Fresh()&&D.wOk&&D.wAt>0&&now>=D.wAt&&now-D.wAt<3600&&isfinite(D.wTemp);
}
static void g2DrawTemps(int x,int y,int w,int h) {
  g2Panel(x,y,w,h);g2Title("Temperaturas",G2_THERMO,x,y,w,G2_AMBER);
  const Temp *outside,*other;g2Sensors(outside,other);
  cv->drawFastVLine(x+203,y+64,110,G2_BORDER);
  g2DrawSensor(outside,"Cima Fora",x+19,y,177,G2_AMBER);
  g2DrawSensor(other,"Sala de jogos",x+215,y,174,G2_GREEN);
  cv->drawFastHLine(x+19,y+188,w-38,G2_BORDER);
  g2Text("Clima · internet",x+19,y+195,17,G2_DIM,225);
  g2Text("Mín. / Máx.",x+w-19,y+195,17,G2_DIM,130,top_right);
  bool weather=g2WeatherFresh();
  String current=weather?num(D.wTemp,0)+"° · "+D.wText:String("Indisponível");
  String mm="-- / --";
  // days[0] é o dia local retornado pelo provedor. Não reutilizar previsão vencida.
  if(weather&&!D.days.empty()&&isfinite(D.days[0].min)&&isfinite(D.days[0].max)) {
    time_t now=nowPi();struct tm lt={};localtime_r(&now,&lt);char today[16]={};
    strftime(today,sizeof(today),"%Y-%m-%d",&lt);
    if(D.days[0].date==today)mm=num(D.days[0].min,0)+"° / "+num(D.days[0].max,0)+"°";
  }
  g2Text(current,x+19,y+219,21,G2_TEXT,230,top_left,true);
  g2Text(mm,x+w-19,y+218,23,G2_TEXT,133,top_right,true);
  addButton(x,y,w,h,[](){g2Go(T_CASA);});
}
static void g2DrawEnergy(int x,int y,int w,int h) {
  g2Panel(x,y,w,h);g2Title("Consumo",G2_BOLT,x,y,w,G2_AMBER);
  float watts=0;int valid=0;
  if(g2Fresh()&&D.homeFresh)for(const auto& p:D.plugs)if(p.online&&isfinite(p.w)&&p.w>=0){watts+=p.w;valid++;}
  bool partial=valid>0&&(size_t)valid<D.plugs.size();
  g2Text(partial?"Agora · parcial":"Agora",x+19,y+65,23,G2_DIM,w-38);
  if(valid) {
    int nw=g2Number(num(watts,0),x+19,y+93,62,G2_AMBER,w-100);
    g2Text("W",x+26+nw,y+117,34,G2_AMBER,50,top_left,true);
  } else g2Text("-- W",x+19,y+93,54,G2_SOFT,w-38,top_left,true);
  cv->drawFastHLine(x+19,y+169,w-38,G2_BORDER);
  const bool hasToday=g2Fresh()&&D.energyTodayHasData&&isfinite(D.energyToday);
  bool dayPartial=!D.homeFresh;
  for(const auto& item:D.energyDevices)if(item.present&&!item.todayHasData)dayPartial=true;
  g2Text(hasToday&&dayPartial?"Hoje · parcial":"Hoje",x+19,y+178,22,G2_DIM,w-38);
  g2Text(hasToday?num(D.energyToday,2)+" kWh":String("-- kWh"),x+19,y+211,25,G2_TEXT,151,top_left,true);
  g2Text(hasToday&&D.tarifa>0?"R$ "+num(D.energyToday*D.tarifa,2):String("R$ --"),
         x+w-19,y+211,25,G2_TEXT,143,top_right,true);
  addButton(x,y,w,h,[](){historyEnergy=true;g2Go(T_HISTORY);});
}
static void g2SecurityRow(int x,int y,int w,G2Icon ic,const String& a,const String& detail,uint32_t c) {
  cv->fillRoundRect(x+18,y+6,42,43,10,0x253549u);g2Icon(ic,x+39,y+27,c,0.8f);
  int maxA=detail.length()?w-215:w-92;
  g2Text(a,x+72,y+8,25,c,maxA,top_left,true);
  if(detail.length())g2Text(detail,x+w-20,y+13,22,G2_DIM,130,top_right);
}
static void g2DrawSecurity(int x,int y,int w,int h) {
  g2Panel(x,y,w,h);g2Title("Segurança",G2_SHIELD,x,y,w,G2_CYAN);
  for(int gate=0;gate<2;gate++){
    int total=0,known=0,open=0;String last;
    if(g2Fresh()&&D.homeFresh)for(const auto& d:D.doors)if(d.gate==(bool)gate){
      total++;if(d.online){known++;if(d.open){open++;last=d.name;}}
    }
    String name;
    uint32_t col=G2_DIM;String detail;
    if(!known)name=gate?"Portões · sem leitura":"Janelas · sem leitura";
    else if(open){
      name=String(open)+(gate?(open==1?" portão aberto":" portões abertos"):(open==1?" janela aberta":" janelas abertas"));
      col=G2_AMBER;if(total>known)detail=String(total-known)+" sem leitura";else if(open==1)detail=last;
    }else if(known==total){
      name=String(known)+(gate?(known==1?" portão fechado":" portões fechados"):(known==1?" janela fechada":" janelas fechadas"));col=G2_GREEN;
    }else {
      name=gate?"Portões · parcial":"Janelas · parcial";detail=String(total-known)+" sem leitura";
    }
    int yy=y+63+gate*59;
    if(gate)cv->drawFastHLine(x+19,yy-2,w-38,G2_BORDER);
    g2SecurityRow(x,yy,w,gate?G2_DOOR:G2_WINDOW,name,detail,col);
  }
  int yy=y+181;cv->drawFastHLine(x+19,yy-2,w-38,G2_BORDER);
  bool motion=g2Fresh()&&D.homeFresh&&D.hasMotion&&D.motionOnline&&D.lastSeen>0;
  String seen=motion?ago(D.lastSeen):String("Sem leitura");
  cv->fillRoundRect(x+18,yy+6,42,43,10,0x253549u);g2Icon(G2_MOTION,x+39,yy+27,G2_CYAN,0.8f);
  g2Text(D.motionName.length()?D.motionName:String("Movimento"),x+72,yy+8,25,G2_TEXT,w-240,top_left,true);
  g2Text(seen,x+w-20,yy+12,23,G2_TEXT,154,top_right,true);
  addButton(x,y,w,h,[](){g2Go(T_CASA);}); // Apenas navegação, nunca comando para portões.
}
static void g2DrawLightTile(int x,int y,int w,int h,const String& name,const String& dev,
                           bool configured,bool ok,bool on,int bri,uint32_t accent) {
  bool known=g2Fresh()&&configured&&ok;
  bool active=known&&on;
  g2Tile(x,y,w,h,active?0x203044u:G2_TILE);
  g2Text(name,x+12,y+11,20,G2_TEXT,w-24,top_left,true);
  if(known)g2Text(String(active?constrain(bri,0,100):0)+"%",x+12,y+42,40,active?accent:G2_SOFT,w-24,top_left,true);
  else g2Text("--",x+12,y+42,40,G2_SOFT,w-24,top_left,true);
  String status=!configured?"Indisponível":!known?"Sem leitura":active?"Acesa":"Apagada";
  g2Text(status,x+12,y+92,19,active?G2_GREEN:G2_DIM,known?w-87:w-24,top_left,true);
  if(known){
    cv->fillRoundRect(x+w-77,y+88,64,32,16,active?0x28614Fu:0x344256u);
    cv->fillCircle(active?x+w-29:x+w-61,y+104,12,active?G2_GREEN:G2_DIM);
  }
  addButton(x,y,w,h,[dev,known,on](){
    if(!known||!g2Ready()){toast("Controle indisponível. Aguarde a atualização.");return;}
    sendCommand("/api/lights","{\"dev\":"+jsonStr(dev)+",\"on\":"+String(on?"false":"true")+"}");
  });
}
static void g2SceneButton(int x,int y,int w,int h,const String& label,const String& key,uint32_t c,uint32_t fill) {
  bool ready=g2Ready();cv->fillRoundRect(x,y,w,h,12,ready?fill:G2_TILE);
  cv->fillCircle(x+17,y+h/2,6,ready?c:G2_SOFT);
  g2Text(label,x+30,y+h/2,23,ready?G2_TEXT:G2_SOFT,w-38,middle_left,true);
  addButton(x,y,w,h,[key,label](){if(g2Ready()) {if(sendCommand("/api/lights","{\"scene\":"+jsonStr(key)+"}"))toast("Cena "+label+"...");}else toast("Controle indisponível.");});
}
static void g2DrawLighting(int x,int y,int w,int h) {
  g2Panel(x,y,w,h);g2Title("Iluminação",G2_LIGHT,x,y,w,G2_AMBER);
  addButton(x,y,w,58,[](){g2Go(T_LUZES);});
  int tw=(w-48)/3,ty=y+64;
  g2DrawLightTile(x+16,ty,tw,126,"Consoles","cob",true,D.cobOk,D.cobOn,D.cobBri,G2_AMBER);
  g2DrawLightTile(x+16+tw+8,ty,tw,126,"Mesa PC","ws",true,D.wsOk,D.wsOn,D.wsBri,G2_VIOLET);
  g2DrawLightTile(x+16+2*(tw+8),ty,tw,126,"LED teto","ceiling",D.ceilingConfigured,D.ceilingOk,D.ceilingOn,D.ceilingBri,G2_AMBER);
  g2Text("Cenas de luz",x+18,y+207,24,G2_DIM,w-36,top_left,true);
  int sw=(w-32-24)/4,sy=y+248;
  const char* labels[]={"Setup","Filme","Noite","Apagar"};const char* keys[]={"jogar","filme","noite","apagar"};
  const uint32_t colors[]={G2_CYAN,G2_VIOLET,G2_AMBER,G2_DIM};
  const uint32_t fills[]={0x254748u,0x34324Du,0x4D3B31u,0x273447u};
  for(int i=0;i<4;i++)g2SceneButton(x+16+i*(sw+8),sy,sw,72,labels[i],keys[i],colors[i],fills[i]);
}
static String g2TvSource() {
  if(!g2Fresh()||!D.tvConnected||!D.tvPowerKnown||!D.tvOn)return "Entrada indisponível";
  if(D.tvActiveInput.length())return "Entrada "+D.tvActiveInput;
  // app_name permite mostrar o aplicativo, mas "Entrada de TV" não prova HDMI 1/2/3.
  String lower=g2Normalized(D.tvApp);
  // Nome de aplicativo, mesmo começando por HDMI, não comprova a entrada ativa.
  if(D.tvApp.length()&&lower!="entrada de tv"&&lower!="tv")return "App: "+D.tvApp;
  return "Entrada não informada";
}
static void g2EquipTile(int x,int y,int w,int h,const String& name,const String& status,
                        const String& detail,G2Icon icon,uint32_t state,uint32_t accent,Tab dest) {
  g2Tile(x,y,w,h);bool extra=detail.length();int iy=y+(extra?6:17);
  cv->fillRoundRect(x+11,iy,54,54,12,0x283649u);g2Icon(icon,x+38,iy+27,accent,1.05f);
  g2Text(name,x+78,y+(extra?6:12),25,G2_TEXT,w-110,top_left,true);
  cv->fillCircle(x+83,y+(extra?43:58),5,state);
  g2Text(status,x+96,y+(extra?32:46),22,state,w-120,top_left,true);
  if(extra)g2Text(detail,x+13,y+63,20,G2_DIM,w-26,top_left,true);
  g2Icon(G2_ARROW,x+w-19,y+44,G2_SOFT,0.9f);
  addButton(x,y,w,h,[dest](){g2Go(dest);});
}
static void g2Shortcut(int x,int y,int w,int h,const String& title,uint32_t fill,std::function<void()> cb,bool monitor=false) {
  cv->fillRoundRect(x,y,w,h,11,fill);
  if(monitor) {
    g2Icon(G2_MONITOR,x+21,y+h/2,G2_BLUE,.7f);
    g2Text(title,x+38,y+h/2,22,G2_TEXT,w-46,middle_left,true);
  } else g2Text(title,x+w/2,y+h/2,22,G2_TEXT,w-20,middle_center,true);
  addButton(x,y,w,h,cb);
}
static void g2DrawEquipment(int x,int y,int w,int h) {
  g2Panel(x,y,w,h);g2Title("Equipamentos",G2_MONITOR,x,y,w,G2_BLUE);
  addButton(x,y,w,58,[](){g2Go(T_EQUIP_MENU);});
  int tw=(w-40)/2,tx=x+16,ty=y+64;
  bool fresh=g2Fresh();
  bool pcMetrics=fresh&&D.pcOnline&&D.pcMetricsFresh&&D.pcMetricsAt>0&&nowPi()-D.pcMetricsAt<=30&&nowPi()>=D.pcMetricsAt;
  String pc=fresh?(D.pcOnline?String("Ligado"):D.pcWaking?String("Ligando..."):String("Sem conexão")):String("Sem leitura");
  String pcDetail="CPU "+metric(D.cpuTemp,"°",pcMetrics)+" · GPU "+metric(D.gpuTemp,"°",pcMetrics);
  g2EquipTile(tx,ty,tw,88,"PC",pc,pcDetail,G2_MONITOR,fresh&&D.pcOnline?G2_GREEN:G2_DIM,G2_BLUE,T_PC);
  String tv=!fresh||!D.tvConnected||!D.tvPowerKnown?"Sem leitura":D.tvOn?"Ligada":"Desligada";
  g2EquipTile(tx+tw+8,ty,tw,88,"TV",tv,g2TvSource(),G2_TV,fresh&&D.tvConnected&&D.tvOn?G2_GREEN:G2_DIM,G2_BLUE,T_TV);
  for(int i=0;i<2;i++){
    String id=i?"xbox":"ps5";const Console* con=nullptr;
    for(const auto& c:D.consoles)if(c.id==id){con=&c;break;}
    bool available=con&&D.consoleApi&&consoleFresh(*con);
    String status=available?consolePower(*con):String("Sem leitura");
    uint32_t col=available&&con->power=="on"?G2_GREEN:available&&con->power=="standby"?G2_AMBER:G2_DIM;
    g2EquipTile(tx+i*(tw+8),ty+96,tw,88,i?"Xbox":"PS5",status,"",i?G2_XBOX:G2_PS5,col,i?G2_GREEN:0x82AFFFu,T_CONSOLES);
  }
  int by=y+258;
  g2Shortcut(x+16,by,206,64,"Telas do PC",0x254265u,[](){g2Go(T_PC,true);},true);
  g2Shortcut(x+230,by,130,64,"Cenas",0x27384Eu,[](){g2Go(T_SHUTDOWN);});
  bool ready=g2Ready()&&D.shutdownApi&&D.shutdownCanStart;
  bool asking=confirmKey=="shutdown-all"&&millis()-confirmAt<5000;
  int bx=x+368,bw=w-384;
  cv->fillRoundRect(bx,by,bw,64,11,asking?0x823B46u:ready?0x54323Cu:G2_TILE);
  g2Icon(G2_POWER,bx+22,by+32,ready?G2_RED:G2_SOFT,0.8f);
  g2Text(asking?"Confirmar?":"Desligar tudo",bx+39,by+8,20,ready?G2_TEXT:G2_SOFT,bw-47,top_left,true);
  g2Text(ready?(asking?"Toque novamente":"2 toques"):"Indisponível",bx+39,by+35,18,ready?G2_RED:G2_SOFT,bw-47,top_left,true);
  addButton(bx,by,bw,64,[](){
    if(!g2Ready()||!D.shutdownApi||!D.shutdownCanStart)return;
    if(!confirmed("shutdown-all"))return;
    if(sendCommand("/api/shutdown/jobs","{\"confirmed\":true}")){
      g2Go(T_SHUTDOWN);shutdownResult=true;toast("Desligamento em andamento...");
    }
  });
}
static void drawHomeV2() {
  g2DrawTemps(18,94,407,254);
  g2DrawEnergy(437,94,330,254);
  g2DrawSecurity(779,94,483,254);
  g2DrawLighting(18,362,610,340);
  g2DrawEquipment(640,362,622,340);
}
// Grupos: navegação de cinco abas com páginas internas já existentes.
// As páginas de detalhe conservam as ações testadas do firmware anterior.
static void g2MenuTile(int x,int y,int w,int h,const String& title,const String& sub,G2Icon icon,
                       uint32_t color,std::function<void()> fn) {
  g2Panel(x,y,w,h);cv->fillRoundRect(x+23,y+29,74,74,15,G2_TILE);
  g2Icon(icon,x+60,y+66,color,1.5f);g2Text(title,x+118,y+35,28,G2_TEXT,w-155,top_left,true);
  g2Text(sub,x+118,y+80,22,G2_DIM,w-156);
  g2Icon(G2_ARROW,x+w-26,y+h/2,G2_SOFT);addButton(x,y,w,h,fn);
}
static void drawCasaMenuV2() {
  g2Text("Casa",24,101,40,G2_TEXT,600,top_left,true);
  g2MenuTile(24,167,608,150,"Sensores e segurança","Temperaturas, janelas, portões, movimento",G2_THERMO,G2_AMBER,[](){g2Go(T_CASA);});
  g2MenuTile(648,167,608,150,"Iluminação","Fitas, teto, RGB e Tuya",G2_LIGHT,G2_AMBER,[](){g2Go(T_LUZES);});
  g2MenuTile(24,335,608,150,"Consumo de energia","Leituras e histórico",G2_BOLT,G2_AMBER,[](){historyEnergy=true;g2Go(T_HISTORY);});
  g2MenuTile(648,335,608,150,"Temperaturas","Histórico dos sensores físicos",G2_THERMO,G2_CYAN,[](){historyEnergy=false;g2Go(T_HISTORY);});
  g2MenuTile(24,503,608,150,"Câmeras","Quadro 2 × 2 do DVR",G2_CAMERA,G2_BLUE,[](){g2Go(T_CAMERAS);});
}
static void drawEquipMenuV2() {
  g2Text("Equipamentos",24,101,40,G2_TEXT,650,top_left,true);
  g2MenuTile(24,167,608,150,"PC e telemetria","Temperaturas, uso e energia",G2_MONITOR,G2_BLUE,[](){g2Go(T_PC);});
  g2MenuTile(648,167,608,150,"Telas do PC","Presets dos três monitores físicos",G2_MONITOR,G2_BLUE,[](){g2Go(T_PC,true);});
  g2MenuTile(24,335,608,150,"TV do quarto","Entrada, volume, aplicativos e controle",G2_TV,G2_BLUE,[](){g2Go(T_TV);});
  g2MenuTile(648,335,608,150,"PS5 e Xbox","Ligar, repousar e desligar",G2_PS5,G2_CYAN,[](){g2Go(T_CONSOLES);});
  g2MenuTile(24,503,608,150,"Cenas de energia","Operações com confirmação",G2_POWER,G2_RED,[](){g2Go(T_SHUTDOWN);});
  g2MenuTile(648,503,608,150,"Controle Universal","LEDs e comandos IR/RF permitidos",G2_LIGHT,G2_VIOLET,[](){g2Go(T_LEDS);});
}
