// Validação de lógica de navegação e comandos em host sem ESP32.
// Mock deliberadamente sem rede, SPI, tela física ou chamadas a dispositivos.
// Este teste não substitui a compilação Arduino nem a captura do painel real.
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cctype>
#include <cstdint>
#include <ctime>
#include <cstdio>
#include <functional>
#include <iostream>
#include <string>
#include <vector>
using std::max; using std::min; using std::isfinite;
template<typename T> T constrain(T v,T lo,T hi){return std::max(lo,std::min(v,hi));}
class String {
  std::string s;
public:
  String()=default; String(const char* x):s(x?x:""){} String(const std::string& x):s(x){}
  String(int x):s(std::to_string(x)){} String(unsigned int x):s(std::to_string(x)){}
  String(long x):s(std::to_string(x)){} String(unsigned long x):s(std::to_string(x)){}
  size_t length()const{return s.size();} const char* c_str()const{return s.c_str();}
  void toLowerCase(){for(char &x:s)x=std::tolower(static_cast<unsigned char>(x));}
  void trim(){auto a=s.find_first_not_of(" \t\r\n");if(a==std::string::npos){s.clear();return;}s=s.substr(a,s.find_last_not_of(" \t\r\n")-a+1);}
  int indexOf(const char* x)const{auto a=s.find(x);return a==std::string::npos?-1:(int)a;}
  String substring(size_t a)const{return a>=s.size()?String():String(s.substr(a));}
  String substring(size_t a,size_t b)const{return a>=s.size()?String():String(s.substr(a,b==std::string::npos?std::string::npos:b-a));}
  bool startsWith(const char* x)const{return s.rfind(x,0)==0;}
  void replace(const char* a,const char* b){size_t i=0;while((i=s.find(a,i))!=std::string::npos){s.replace(i,std::string(a).size(),b);i+=std::string(b).size();}}
  friend String operator+(String a,const String& b){a.s+=b.s;return a;}
  friend bool operator==(const String& a,const String& b){return a.s==b.s;}
  friend bool operator!=(const String& a,const String& b){return !(a==b);}
  friend std::ostream& operator<<(std::ostream& o,const String& a){return o<<a.s;}
};
struct LGFX_Sprite {};
#include "ModelForHost.h"
enum textdatum_t { top_left,top_right,top_center,middle_left,middle_right,middle_center };
namespace lgfx{struct IFont{};}
namespace fonts{lgfx::IFont a,b,c,n;}
#define F_S (&fonts::a)
#define F_M (&fonts::b)
#define F_L (&fonts::c)
#define F_NUM_L (&fonts::n)
struct Canvas {
  float scale=1;
  void setFont(const lgfx::IFont*){}
  void setTextSize(float x){scale=x;}
  void setTextSize(float x,float){scale=x;}
  template<class... A> void setTextColor(A...){}
  template<class... A> void setTextDatum(A...){}
  template<class... A> void drawString(A...){}
  template<class... A> void drawCircle(A...){}
  template<class... A> void fillCircle(A...){}
  template<class... A> void fillRoundRect(A...){}
  template<class... A> void drawRoundRect(A...){}
  template<class... A> void drawWideLine(A...){}
  template<class... A> void fillScreen(A...){}
  template<class... A> void fillTriangle(A...){}
  template<class... A> void fillRect(A...){}
  template<class... A> void drawFastHLine(A...){}
  template<class... A> void drawFastVLine(A...){}
  int textWidth(const String& s){return static_cast<int>(s.length()*40*scale);}
};
Canvas frame,*cv=&frame;
const int W=1280,H=800;
PanelData D;
bool netOk=true,commandBusy=false,dirty=true,pcScreensView=false,shutdownResult=false,historyEnergy=false;
int historySensor=0,historyDay=14;
Tab tab=T_HOME;
String confirmKey;uint32_t confirmAt=0,mockMillis=20000;
int tapX=0;
uint32_t millis(){return mockMillis;}
#include "PanelOffline.h"
static volatile bool eventsHealthy=false;
static volatile uint32_t eventsAliveAt=0,eventsLastOkAt=0;
static bool serverAliveNow(){return paneloffline::serverAlive(D.gotAt,eventsLastOkAt,millis());}
static bool dataCurrentNow(){return D.ok&&paneloffline::dataCurrent(D.gotAt,eventsAliveAt,millis());}
static bool dataCacheNow(){return D.ok&&serverAliveNow()&&!dataCurrentNow();}
long nowPi(){return 1796049120L;}
// O firmware usa localtime_r do newlib; no host basta um shim em UTC.
static inline struct tm* localtime_r(const time_t* t,struct tm* out){
  const struct tm* g=gmtime(t);if(!g)return nullptr;*out=*g;return out;
}
String hhmm(long){return "14:32";}
String ago(long){return "há 4 min";}
String num(float f,int n=1){char buf[64];std::snprintf(buf,sizeof(buf),"%.*f",n,(double)f);String s(buf);s.replace(".",",");return s;}
String metric(float f,const String& u,bool fresh){return fresh&&isfinite(f)?num(f,0)+u:String("--");}
String consolePower(const Console& c){return c.power=="on"?"Ligado":c.power=="standby"?"Em repouso":c.power=="off"?"Desligado":"Estado desconhecido";}
bool consoleFresh(const Console& c){return dataCurrentNow()&&c.at>0&&nowPi()-c.at<=120;}
String jsonStr(const String& s){return String("\"")+s+"\"";}
void toast(const String&){dirty=true;}
void weatherIcon(const String&,int,int,bool,uint32_t=0){}
bool confirmed(const String& k){
 if(confirmKey==k&&millis()-confirmAt<5000){confirmKey="";return true;}
 confirmKey=k;confirmAt=millis();return false;
}
struct Action{String path,body;};
std::vector<Action> sent;std::vector<Button> buttons;std::vector<String> labels;
bool sendCommand(const String& p,const String& b){sent.push_back({p,b});return true;}
void addButton(int x,int y,int w,int h,std::function<void()> fn){buttons.push_back({x,y,w,h,fn});}
void text(const String& s,int,int,const lgfx::IFont*,uint32_t,int=0,textdatum_t=top_left,float=1,float=1){labels.push_back(s);}
// Constantes e utilitários de Painel.ino usados por PanelScreens.h.
static constexpr uint32_t C_BG=0x0C1020u,C_PANEL=0x151B2Cu,C_PANEL2=0x222A40u,C_LINE=0x262F4Au,
  C_TEXT=0xF2F4F8u,C_DIM=0x8B93A7u,C_FAINT=0x5B6378u,C_ACCENT=0x3B82F6u,C_OK=0x2E9E66u,
  C_OPEN=0x7FE3D0u,C_ALERT=0xFF5D5Du,C_GOLD=0xFFD36Bu,C_ORANGE=0xFF9A3Cu;
static const int PAD=24,TOP_H=76;
static const uint32_t IDLE_CLOCK_MS=900000;
bool idleClock=false;uint32_t lastInteractionAt=0;
uint32_t mix(uint32_t a,uint32_t,float){return a;}
void bigNum(const String& s,int x,int y,const lgfx::IFont* f,uint32_t c,bool=false){text(s,x,y,f,c,0,top_left,1.0f);}
void card(int x,int y,int w,int h,const char* label=nullptr,uint32_t border=C_LINE){
  cv->fillRoundRect(x,y,w,h,18,C_PANEL);cv->drawRoundRect(x,y,w,h,18,border);
  if(label)text(label,x+20,y+16,F_S,C_DIM);
}
void drawButton(int x,int y,int w,int h,const String& label,uint32_t fill,uint32_t fg,
                std::function<void()> fn,const lgfx::IFont* f){
  cv->fillRoundRect(x,y,w,h,12,fill);text(label,x+w/2,y+h/2,f,fg,w-16,middle_center);addButton(x,y,w,h,fn);
}
struct PanelOtaMock{
  bool uploading=false;int progress=0;bool on=false;
  bool active()const{return on;}String code()const{return "123456";}int secondsLeft()const{return 120;}
  void enable(){on=true;}void close(){on=false;}
} panelOta;
struct SpriteMock{void pushSprite(Canvas*,int,int){}};
SpriteMock* cameraSprite=nullptr;
String cameraMessage,cameraRequestedPath;long cameraSnapshotAt=0;bool cameraPreparing=false,cameraPending=false;
uint32_t cameraRequestedAt=0;uint32_t cameraWaitMs=30000;
std::vector<String> imgWanted;struct{void take(){}void give(){}}dataMutex;int portMAX_DELAY=0;
void xSemaphoreTake(...){}void xSemaphoreGive(...){}
struct IpMock{String toString()const{return "192.168.3.108";}};
struct WifiMock{IpMock localIP()const{return IpMock();}}wifiMock;
#define WiFi wifiMock
#include "PanelScreens.h"
#include "PanelHomeV2.h"
static void renderMock(){buttons.clear();labels.clear();drawTopV2();drawHomeV2();}
static bool click(int x,int y){
 for(auto& b:buttons){if(x>=b.x&&x<b.x+b.w&&y>=b.y&&y<b.y+b.h){b.fn();return true;}}
 return false;
}
static void checkGeometry(){
 for(size_t i=0;i<buttons.size();i++){
   auto& a=buttons[i];assert(a.w>0&&a.h>0&&a.x>=0&&a.y>=0&&a.x+a.w<=W&&a.y+a.h<=H);
   for(size_t j=i+1;j<buttons.size();j++){
     auto& b=buttons[j];bool overlap=a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h;assert(!overlap);
   }
 }
}
static bool contains(const char* s){for(const auto& l:labels)if(l==s)return true;return false;}
int main(){
 D.ok=true;D.homeFresh=true;D.motionOnline=true;D.tvPowerKnown=true;D.gotAt=millis();
 D.temps={{"Sala de jogos",true,25.6f,21,27,58,0,0,""},{"Cima Fora",true,27.4f,19,30,62,0,0,""}};
 const Temp *a,*b;g2Sensors(a,b);assert(a&&b&&a->name=="Cima Fora"&&b->name=="Sala de jogos");
 D.wOk=true;D.wAt=nowPi()-60;D.wTemp=26;D.wText="Quase limpo";D.days.push_back({"2026-11-30","Quase limpo",30,19,10});
 D.plugs={{"PC",true,true,182,2.08},{"TV",true,true,74,.44},{"Consoles",true,true,12,.12}};
 D.energyTodayHasData=true;D.energyToday=2.64;D.tarifa=1.15;
 D.doors={{"Sala",true,true,false,0,0},{"Sala de jogos",true,false,false,0,0},{"Eletrônico",true,false,true,0,0},{"Social",true,false,true,0,0}};
 D.hasMotion=true;D.motionName="Escada";D.lastSeen=nowPi()-240;
 D.cobOk=D.cobOn=D.wsOk=D.wsOn=D.ceilingConfigured=D.ceilingOk=true;D.cobBri=65;D.wsBri=40;
 D.pcOnline=D.pcMetricsFresh=true;D.pcMetricsAt=nowPi()-5;D.cpuTemp=48;D.gpuTemp=55;
 D.tvConnected=D.tvOn=true;D.tvApp="Entrada de TV";assert(g2TvSource()=="Entrada não informada");
 D.tvActiveInput="HDMI 1";assert(g2TvSource()=="Entrada HDMI 1");
 D.consoleApi=true;Console ps,xbox;ps.id="ps5";ps.power="standby";ps.at=nowPi()-5;xbox.id="xbox";xbox.power="off";xbox.at=ps.at;D.consoles={ps,xbox};
 D.shutdownApi=D.shutdownCanStart=true;
 renderMock();checkGeometry();assert(buttons.size()==30);
 assert(contains("Cima Fora")&&contains("Sala de jogos")&&contains("Entrada HDMI 1")&&contains("CPU 48° · GPU 55°"));
 assert(contains("2 fechados")&&contains("Portões"));
 assert(contains("26°")&&contains("Quase limpo")&&contains("Mín. 19°")&&contains("Máx. 30°"));
 D.days[0].date="2026-11-29";renderMock();assert(!contains("Mín. 19°")&&contains("Mín. --"));D.days[0].date="2026-11-30";renderMock();
 // A janela/portão é somente leitura: abre Casa sem qualquer POST.
 assert(click(1000,190));assert(tab==T_CASA&&sent.empty());
 g2Go(T_HOME);renderMock();assert(click(95,480));assert(sent.size()==1&&sent.back().path=="/api/lights");
 assert(sent.back().body=="{\"dev\":\"cob\",\"on\":false}");
 sent.clear();g2Go(T_HOME);renderMock();
 // Comando crítico: primeira ação exige confirmação. Segunda efetivamente dispara.
 assert(click(1100,740));assert(sent.empty()&&confirmKey=="shutdown-all");
 mockMillis+=5100;D.gotAt=millis();renderMock();assert(click(1100,740));assert(sent.empty()&&confirmKey=="shutdown-all");
 renderMock();assert(click(1100,740));assert(sent.size()==1&&sent.back().path=="/api/shutdown/jobs"&&tab==T_SHUTDOWN);
 sent.clear();g2Go(T_HOME);renderMock();assert(click(700,740)&&tab==T_PC&&pcScreensView);
 g2Go(T_HOME);renderMock();assert(click(400,560)&&tab==T_TV);
 // Sem conexão: sem comandos, sem estados positivos falsos.
 netOk=false;D.gotAt=millis()-60000;eventsAliveAt=eventsLastOkAt=D.gotAt;g2Go(T_HOME);renderMock();assert(!contains("2 portões fechados"));assert(click(95,480));assert(click(1100,740));assert(sent.empty());
 netOk=true;D.gotAt=millis();eventsAliveAt=eventsLastOkAt=millis();D.doors[2].online=false;g2Go(T_HOME);renderMock();assert(!contains("2 portões fechados"));
 D.tvActiveInput="";D.tvApp="Netflix";assert(g2TvSource()=="App: Netflix");
 D.tvApp="HDMI 1";assert(g2TvSource()=="App: HDMI 1");
 // Não confundir outro sensor com Cima Fora.
 D.temps={{"Sala de jogos",true,25.6f,21,27,58,0,0,""},{"Garagem",true,27.4f,19,30,62,0,0,""}};
 g2Sensors(a,b);assert(a==nullptr&&b&&b->name=="Sala de jogos");
 assert(g2Group(T_JOGOS)==0&&g2Group(T_EQUIP_MENU)==2&&g2Group(T_CASA_MENU)==1);
 buttons.clear();drawTopV2();drawCasaMenuV2();checkGeometry();
 buttons.clear();drawTopV2();drawEquipMenuV2();checkGeometry();
 // Identidade confirmada prevalece sobre renomeação e ordem da API.
 D.temps[0].id="eb3b16681c19b099a9jtzm";D.temps[0].name="Sensor renomeado";
 D.temps[1].id="eb606b8989e5d3ddc2oe3u";D.temps[1].name="Externo renomeado";
 g2Sensors(a,b);assert(a&&b&&a->id=="eb606b8989e5d3ddc2oe3u"&&b->id=="eb3b16681c19b099a9jtzm");
 D.homeFresh=false;renderMock();assert(!contains("2 portões fechados")&&contains("-- W"));
 D.tvPowerKnown=false;renderMock();assert(g2TvSource()=="Entrada indisponível");
 D.homeFresh=true;D.plugs={{"Sem potência",true,true,NAN,NAN}};renderMock();assert(contains("-- W"));
 // Alvos de toque dos dois menus: dentro de 1280x800 e sem sobreposição.
 buttons.clear();tab=T_CASA_MENU;drawTopV2();drawCasaMenuV2();checkGeometry();
 size_t casa=buttons.size();
 buttons.clear();tab=T_EQUIP_MENU;drawTopV2();drawEquipMenuV2();checkGeometry();
 size_t equip=buttons.size();
 assert(casa==11&&equip==12);
 std::cout<<"OK: layout em 1280x800, 30 alvos na Home, "<<casa<<" no menu Casa e "<<equip
          <<" no menu Equipamentos, todos sem sobreposição; seleção de sensores, TV, segurança e comandos simulados.\n";
}
