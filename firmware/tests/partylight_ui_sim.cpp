
#include <string>
#include <vector>
#include <functional>
#include <cassert>
#include <iostream>
#include <algorithm>
#include <cstdint>
using std::max;
using StringBase = std::string;
struct String : std::string {
  using std::string::string;
  String() = default;
  String(const std::string& s):std::string(s){}
  String(int x):std::string(std::to_string(x)){}
};
String operator+(const String& a,const String& b){return String((std::string)a+(std::string)b);}
String operator+(const char* a,const String& b){return String(std::string(a)+(std::string)b);}
String operator+(const String& a,const char* b){return String((std::string)a+b);}
String& append(String& a,const String& b){a+=b;return a;}
template<class T> T constrain(T v,T lo,T hi){return std::max(lo,std::min(v,hi));}
struct DStruct {bool partyBusy=false,partyOk=true,partyOn=true; int partyControlsVersion=2,partySpeed=40,partyRear=0,partySound=1,partyAuracast=-1,partyVerified=1,partyDetected=4,partyPowerTotal=4,partyPowerOk=3,partyPowerMissing=1,partyR=20,partyG=40,partyB=60,partyBri=50;String partyErr,partyPattern="freeze";} D;
int PAD=24,TOP_H=76,W=1206,tapX=0,tapY=0; bool dirty=false;
constexpr uint32_t C_PANEL2=1,C_TEXT=2,C_DIM=3,C_ALERT=4,C_OK=5;
const int F_L=1,F_M=2,F_S=3;
struct Hit {int x,y,w,h;String label;std::function<void()> fn;};
std::vector<Hit> hits; String lastBody;
struct Canvas {void fillRoundRect(int x,int y,int w,int h,int r,uint32_t){assert(x>=0&&y>=0&&x+w<=W&&y+h<=800);} void fillCircle(int,int,int,uint32_t){} } canvas, *cv=&canvas;
void addButton(int x,int y,int w,int h,std::function<void()> fn){assert(x>=0&&y>=0&&x+w<=W&&y+h<=800);hits.push_back({x,y,w,h,"",fn});}
void drawButton(int x,int y,int w,int h,const String& s,uint32_t bg,uint32_t fg,std::function<void()> fn,int font){addButton(x,y,w,h,fn);hits.back().label=s;}
void text(const String&,int,int,int,uint32_t,int){}
void brightSlider(int x,int y,int w,int,uint32_t,std::function<void(int)> fn){addButton(x-10,y-10,w+20,62,[fn](){fn(50);});}
void toast(const String&){}
bool sendCommand(const char*,const String& b){lastBody=b;return true;}
uint32_t rgb(int r,int g,int b){return (r<<16)|(g<<8)|b;}
uint32_t mix(uint32_t a,uint32_t b,float f){return a;}
String jsonStr(const String& s){return String("\"")+s+"\"";}
static bool partyDetails = false;
static int partyDraft[3] = {255, 140, 40};

static void partyPost(const String& fields) {
  if (D.partyControlsVersion < 2) { toast("Atualize o GameHub do Pi."); return; }
  if (D.partyBusy) { toast("Aguarde o PartyLight."); return; }
  if (sendCommand("/api/lights", String("{\"dev\":\"partylight\",") + fields + "}"))
    toast("PartyLight: comando enviado...");
}

static void partyRgbSlider(int x, int y, int w, int channel, uint32_t col) {
  const char* names[] = {"R", "G", "B"};
  text(String(names[channel]) + "  " + String(partyDraft[channel]), x, y + 9, F_S, C_TEXT, 90);
  int sx = x + 92, sw = w - 106;
  cv->fillRoundRect(sx, y + 12, sw, 12, 6, C_PANEL2);
  int fill = sw * partyDraft[channel] / 255;
  if (fill) cv->fillRoundRect(sx, y + 12, max(6, fill), 12, 6, col);
  cv->fillCircle(sx + fill, y + 18, 12, col);
  addButton(sx - 8, y, sw + 16, 36, [channel, sx, sw]() {
    partyDraft[channel] = constrain((tapX - sx) * 255 / max(1, sw), 0, 255);
    dirty = true;
  });
}

// Página de detalhes do PartyLight, dentro da aba Iluminação (sem mudar abas ou Home).
static void drawPartyDetails() {
  const int x = PAD, y = TOP_H + 16, w = W - 2 * PAD;
  drawButton(x, y, 152, 50, "Voltar", C_PANEL2, C_TEXT, []() { partyDetails = false; dirty = true; }, F_S);
  text("PartyLight · Grupo", x + 170, y + 5, F_L, C_TEXT, w - 392);
  drawButton(x + w - 210, y, 210, 50, "Buscar barras", C_PANEL2, C_TEXT, []() {
    partyPost("\"refresh\":true");
  }, F_S);
  String status = D.partyBusy ? String("Enviando para o grupo...") : D.partyOk ?
    (D.partyOn ? String("Aceso") : String("Apagado")) : (D.partyErr.length() ? D.partyErr : String("Sem resposta"));
  if (D.partyDetected) status += " · " + String(D.partyDetected) + " detectada(s)";
  text(status, x, y + 62, F_S, D.partyOk || D.partyBusy ? C_DIM : C_ALERT, w);
  if (D.partyControlsVersion < 2) {
    text("Atualize primeiro o GameHub do Raspberry Pi.", x, y + 142, F_M, C_TEXT, w);
    return;
  }
  const int left = (w * 42) / 100, gap = 16, rx = x + left + gap, rw = w - left - gap;
  int cy = y + 104, cw = (left - 12) / 2;
  const uint32_t glow = rgb(D.partyR, D.partyG, D.partyB);
  drawButton(x, cy, cw, 52, "Acender grupo", D.partyOn ? mix(C_PANEL2, glow, .45f) : C_PANEL2, C_TEXT,
    []() { partyPost("\"on\":true"); }, F_S);
  drawButton(x + cw + 12, cy, cw, 52, "Apagar grupo", C_PANEL2, C_TEXT,
    []() { partyPost("\"on\":false"); }, F_S);
  String report;
  if (D.partyPowerTotal) report = String(D.partyPowerOk) + "/" + String(D.partyPowerTotal) + " barras responderam";
  if (D.partyPowerMissing) report += " · " + String(D.partyPowerMissing) + " ausente(s)";
  text(report, x, cy + 60, F_S, C_DIM, left);
  text("Brilho  " + String(D.partyBri) + "%", x, cy + 98, F_M, C_TEXT, left);
  brightSlider(x + 16, cy + 135, left - 32, constrain(D.partyBri, 0, 100), glow, [](int v) {
    partyPost(String("\"bri\":") + String(v) + ",\"on\":true");
  });
  text(D.partySpeed < 0 ? String("Velocidade —") : "Velocidade  " + String(D.partySpeed) + "%", x, cy + 199, F_M, C_TEXT, left);
  brightSlider(x + 16, cy + 234, left - 32, D.partySpeed < 0 ? 50 : constrain(D.partySpeed, 0, 100), 0x78B7FFu, [](int v) {
    partyPost(String("\"speed\":") + String(v) + ",\"on\":true");
  });

  text("Cor RGB personalizada", x, cy + 300, F_M, C_TEXT, left);
  partyRgbSlider(x, cy + 340, left, 0, 0xFF5555u);
  partyRgbSlider(x, cy + 380, left, 1, 0x5DDA80u);
  partyRgbSlider(x, cy + 420, left, 2, 0x659DFFu);
  cv->fillRoundRect(x, cy + 466, 44, 44, 8, rgb(partyDraft[0], partyDraft[1], partyDraft[2]));
  drawButton(x + 56, cy + 466, left - 56, 44, "Aplicar cor", C_PANEL2, C_TEXT, []() {
    partyPost(String("\"color\":[") + String(partyDraft[0]) + "," + String(partyDraft[1]) + "," + String(partyDraft[2]) + "],\"on\":true");
  }, F_S);

  const char* keys[] = {"random","glitch","gravity","lightning","neon","loop","bounce","trim",
    "switch","freeze","campfire","universe","firefly","sea","aurora","bloom","beer","storm","float","sky"};
  const char* labels[] = {"Aleatório","Falha","Gravidade","Relâmpago","Neon","Repetição","Salto","Ajuste",
    "Mudança","Congelar","Fogueira","Universo","Vagalume","Mar","Aurora","Florada","Cerveja","Tempestade","Flutuar","Céu"};
  text("Efeitos de iluminação", rx, cy, F_M, C_TEXT, rw);
  const int ew = (rw - 3 * 8) / 4, eh = 54;
  for (int i = 0; i < 20; i++) {
    String key = keys[i];
    bool sel = D.partyPattern == key;
    drawButton(rx + (i % 4) * (ew + 8), cy + 40 + (i / 4) * (eh + 8), ew, eh, labels[i],
      sel ? mix(C_PANEL2, glow, .50f) : C_PANEL2, C_TEXT,
      [key]() { partyPost(String("\"pattern\":") + jsonStr(key) + ",\"on\":true"); }, F_S);
  }
  const char* flagKeys[] = {"rear", "sound", "auracast"};
  const char* flagNames[] = {"Traseira", "Reagir ao som", "Auracast"};
  const int values[] = {D.partyRear, D.partySound, D.partyAuracast};
  int fw = (rw - 16) / 3;
  for (int i = 0; i < 3; i++) {
    String key = flagKeys[i], name = String(flagNames[i]) + (values[i] < 0 ? " · —" : values[i] ? " · Sim" : " · Não");
    bool enabled = values[i] == 1;
    drawButton(rx + i * (fw + 8), cy + 370, fw, 60, name, enabled ? C_OK : C_PANEL2, C_TEXT,
      [key, enabled]() { partyPost(jsonStr(key) + ":" + String(enabled ? "false" : "true")); }, F_S);
  }
  text(D.partyVerified == 1 ? "Estado confirmado" : D.partyVerified == 0 ? "Estado divergente" : "Sem confirmação de leitura",
       rx, cy + 449, F_S, C_DIM, rw);
  text("Controle em grupo; desligamento visual.", rx, cy + 478, F_S, C_DIM, rw);
}


int main(){
 for(int width:{1206,1280}){
  W=width;hits.clear();drawPartyDetails();
  for(size_t i=0;i<hits.size();i++)for(size_t j=i+1;j<hits.size();j++){
   auto&a=hits[i];auto&b=hits[j];assert(!(a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h));
  }
  for(auto& h:hits){
   if(h.label=="Apagar grupo"){h.fn();assert(lastBody=="{\"dev\":\"partylight\",\"on\":false}");}
   if(h.label=="Congelar"){h.fn();assert(lastBody=="{\"dev\":\"partylight\",\"pattern\":\"freeze\",\"on\":true}");}
   if(h.label=="Aplicar cor"){h.fn();assert(lastBody.find("\"color\":[255,140,40]")!=std::string::npos);}
   if(h.label=="Buscar barras"){h.fn();assert(lastBody=="{\"dev\":\"partylight\",\"refresh\":true}");}
  }
 }
 D.partyControlsVersion=0;lastBody="";partyPost("\"on\":false");assert(lastBody.empty());
 std::cout<<"Controles, hitboxes e JSON simulados: OK\n";
}
