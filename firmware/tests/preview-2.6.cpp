// SIMULAÇÃO 1280x800 da Guition 2.6 executando o código real de PanelHome26.h,
// PanelGfx26.h e PanelAssets26.h (carregador do cartão com SHA-256) sobre um
// framebuffer RGB565 no host. Não é captura física. Sem rede, SD real ou SPI.
// Uso: preview-2.6 <saida-dir> <raiz-do-cartao|-> <cenario>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cctype>
#include <cstdint>
#include <cstring>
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
  String(char c):s(1,c){}
  String(int x):s(std::to_string(x)){} String(unsigned int x):s(std::to_string(x)){}
  String(long x):s(std::to_string(x)){} String(unsigned long x):s(std::to_string(x)){}
  String(long long x):s(std::to_string(x)){} String(unsigned long long x):s(std::to_string(x)){}
  size_t length()const{return s.size();} const char* c_str()const{return s.c_str();}
  char operator[](size_t i)const{return i<s.size()?s[i]:0;}
  void remove(size_t i){if(i<s.size())s.erase(i);}
  void reserve(size_t n){s.reserve(n);}
  void toLowerCase(){for(char &x:s)x=std::tolower(static_cast<unsigned char>(x));}
  void toUpperCase(){for(char &x:s)x=std::toupper(static_cast<unsigned char>(x));}
  void trim(){auto a=s.find_first_not_of(" \t\r\n");if(a==std::string::npos){s.clear();return;}s=s.substr(a,s.find_last_not_of(" \t\r\n")-a+1);}
  int indexOf(const char* x)const{auto a=s.find(x);return a==std::string::npos?-1:(int)a;}
  int indexOf(const String& x)const{return indexOf(x.c_str());}
  String substring(size_t a)const{return a>=s.size()?String():String(s.substr(a));}
  String substring(size_t a,size_t b)const{return a>=s.size()?String():String(s.substr(a,b-a));}
  bool startsWith(const char* x)const{return s.rfind(x,0)==0;}
  bool endsWith(const char* x)const{size_t n=strlen(x);return s.size()>=n&&s.compare(s.size()-n,n,x)==0;}
  void replace(const char* a,const char* b){size_t i=0;while((i=s.find(a,i))!=std::string::npos){s.replace(i,std::string(a).size(),b);i+=std::string(b).size();}}
  friend String operator+(String a,const String& b){a.s+=b.s;return a;}
  String& operator+=(const char* b){s+=b;return *this;}
  String& operator+=(const String& b){s+=b.s;return *this;}
  String& operator+=(char c){s+=c;return *this;}
  friend bool operator<(const String& a,const String& b){return a.s<b.s;}
  friend bool operator==(const String& a,const String& b){return a.s==b.s;}
  friend bool operator!=(const String& a,const String& b){return !(a==b);}
  friend std::ostream& operator<<(std::ostream& o,const String& a){return o<<a.s;}
};
struct LGFX_Sprite {};
#define pgm_read_byte(a)  (*(const uint8_t*)(a))
#define pgm_read_word(a)  (*(const uint16_t*)(a))
#define pgm_read_dword(a) (*(const uint32_t*)(a))
#include "ModelForHost.h"
enum textdatum_t { top_left,top_right,top_center,middle_left,middle_right,middle_center,
                   bottom_left,bottom_right,bottom_center };
namespace lgfx{struct IFont{};}
namespace fonts{lgfx::IFont a,b,c,n,m;}
#define F_S (&fonts::a)
#define F_M (&fonts::b)
#define F_L (&fonts::c)
#define F_NUM_L (&fonts::n)
#define F_NUM_M (&fonts::m)

static const int SCREEN_W=1280,H=800,PAGE_W=1206;
static int W=SCREEN_W;

struct Canvas {
  int cw,ch; std::vector<uint16_t> fb; bool swapBytes=false;
  Canvas(int w,int h):cw(w),ch(h),fb((size_t)w*h,0){}
  int width()const{return cw;} int height()const{return ch;}
  void* getBuffer(){return fb.data();}
  static inline uint16_t sw(uint16_t v){return (uint16_t)((v>>8)|(v<<8));}
  inline void put(int x,int y,uint16_t c){if(x>=0&&x<cw&&y>=0&&y<ch)fb[(size_t)y*cw+x]=sw(c);}
  static inline uint16_t to565(uint32_t c){return (uint16_t)((((c>>16)&0xF8)<<8)|(((c>>8)&0xFC)<<3)|((c&0xF8)>>3));}
  uint16_t readPixel(int x,int y){return x>=0&&x<cw&&y>=0&&y<ch?sw(fb[(size_t)y*cw+x]):0;}
  void drawPixel(int x,int y,uint16_t c){put(x,y,c);}
  bool getSwapBytes()const{return swapBytes;} void setSwapBytes(bool v){swapBytes=v;}
  void fillScreen(uint32_t c){uint16_t v=sw(to565(c));std::fill(fb.begin(),fb.end(),v);}
  void fillRect(int x,int y,int w,int h,uint32_t c){uint16_t v=to565(c);for(int py=max(0,y);py<min(ch,y+h);py++)for(int px=max(0,x);px<min(cw,x+w);px++)put(px,py,v);}
  void drawFastHLine(int x,int y,int w,uint32_t c){fillRect(x,y,w,1,c);}
  void drawFastVLine(int x,int y,int h,uint32_t c){fillRect(x,y,1,h,c);}
  void fillCircle(int cx,int cy,int r,uint32_t c){uint16_t v=to565(c);for(int dy=-r;dy<=r;dy++)for(int dx=-r;dx<=r;dx++)if(dx*dx+dy*dy<=r*r)put(cx+dx,cy+dy,v);}
  void drawCircle(int cx,int cy,int r,uint32_t c){uint16_t v=to565(c);for(int dy=-r-1;dy<=r+1;dy++)for(int dx=-r-1;dx<=r+1;dx++){float d=std::sqrt((float)(dx*dx+dy*dy));if(d<=r+0.5f&&d>=r-0.5f)put(cx+dx,cy+dy,v);}}
  void fillRoundRect(int x,int y,int w,int h,int r,uint32_t c){
    if(w<=0||h<=0)return; r=max(0,min(r,min(w,h)/2));uint16_t v=to565(c);
    for(int py=0;py<h;py++){int inset=0;
      if(py<r){float dy=r-py-0.5f;inset=r-(int)std::sqrt(max(0.0f,(float)(r*r)-dy*dy));}
      else if(py>=h-r){float dy=py-(h-r)+0.5f;inset=r-(int)std::sqrt(max(0.0f,(float)(r*r)-dy*dy));}
      for(int px=inset;px<w-inset;px++)put(x+px,y+py,v);}
  }
  void drawRoundRect(int x,int y,int w,int h,int r,uint32_t c){
    uint16_t v=to565(c);for(int px=r;px<w-r;px++){put(x+px,y,v);put(x+px,y+h-1,v);}for(int py=r;py<h-r;py++){put(x,y+py,v);put(x+w-1,y+py,v);}
  }
  void drawWideLine(int x,int y,int X,int Y,float w,uint32_t c){
    uint16_t v=to565(c);float hw=max(0.5f,w);
    for(int py=min(y,Y)-(int)hw-1;py<=max(y,Y)+(int)hw+1;py++)for(int px=min(x,X)-(int)hw-1;px<=max(x,X)+(int)hw+1;px++){
      float dx=(float)(X-x),dy=(float)(Y-y),l2=dx*dx+dy*dy;float t=l2>0?((px-x)*dx+(py-y)*dy)/l2:0;t=max(0.0f,min(1.0f,t));
      float ex=x+t*dx-px,ey=y+t*dy-py;if(ex*ex+ey*ey<=hw*hw)put(px,py,v);}
  }
  void fillTriangle(int x,int y,int X,int Y,int z,int Z,uint32_t c){
    uint16_t v=to565(c);
    auto sg=[](int ax,int ay,int bx,int by,int cx,int cy){return (ax-cx)*(by-cy)-(bx-cx)*(ay-cy);};
    for(int py=min(y,min(Y,Z));py<=max(y,max(Y,Z));py++)for(int px=min(x,min(X,z));px<=max(x,max(X,z));px++){
      int d1=sg(px,py,x,y,X,Y),d2=sg(px,py,X,Y,z,Z),d3=sg(px,py,z,Z,x,y);
      bool n=(d1<0)||(d2<0)||(d3<0),p=(d1>0)||(d2>0)||(d3>0);if(!(n&&p))put(px,py,v);}
  }
  void pushImage(int x,int y,int w,int h,const uint16_t* data){
    for(int py=0;py<h;py++)for(int px=0;px<w;px++){uint16_t v=data[py*w+px];if(swapBytes)v=sw(v);
      int X=x+px,Y=y+py;if(X>=0&&X<cw&&Y>=0&&Y<ch)fb[(size_t)Y*cw+X]=v;}
  }
  void setPivot(int,int){}
  void pushRotateZoom(Canvas* dst,float cx,float cy,float,float zx,float zy){
    // Epsilon antes do truncamento: bordas que matematicamente caem num
    // inteiro (ex.: topo da pagina legada Persona em y=84, x=300) podem
    // virar 83,99999 com FMA/contracao de ponto flutuante conforme o
    // compilador, deslocando a pagina inteira 1 px e quebrando a
    // regressao visual so na CI. 0,001 e muito menor que o passo da
    // escala (0,776) e que a menor fracao legitima (1/67), entao so
    // corrige o erro de arredondamento, sem mover pixel legitimo.
    for(int py=0;py<ch;py++)for(int px=0;px<cw;px++){
      int X=(int)std::floor(cx+(px-cw/2)*zx+0.001f),Y=(int)std::floor(cy+(py-ch/2)*zy+0.001f);
      if(X>=0&&X<dst->cw&&Y>=0&&Y<dst->ch)dst->fb[(size_t)Y*dst->cw+X]=fb[(size_t)py*cw+px];}
  }
  void pushSprite(Canvas* dst,int x,int y){
    for(int py=0;py<ch;py++)for(int px=0;px<cw;px++){int X=x+px,Y=y+py;if(X>=0&&X<dst->cw&&Y>=0&&Y<dst->ch)dst->fb[(size_t)Y*dst->cw+X]=fb[(size_t)py*cw+px];}
  }
};
Canvas frame(SCREEN_W,H),pageCanvas(PAGE_W,H),*cv=&frame;

PanelData D;
bool netOk=true,commandBusy=false,dirty=true,pcScreensView=false,shutdownResult=false,historyEnergy=false;
int historySensor=0,historyDay=14;
Tab tab=T_HOME;
String confirmKey;uint32_t confirmAt=0,mockMillis=200000;
int tapX=0;
uint32_t millis(){return mockMillis;}
#include "PanelOffline.h"
static volatile bool eventsHealthy=false;
static volatile uint32_t eventsAliveAt=0,eventsLastOkAt=0;
static bool serverAliveNow(){return paneloffline::serverAlive(D.gotAt,eventsLastOkAt,millis());}
static bool dataCurrentNow(){return D.ok&&paneloffline::dataCurrent(D.gotAt,eventsAliveAt,millis());}
static bool dataCacheNow(){return D.ok&&serverAliveNow()&&!dataCurrentNow();}
long nowPi(){return 1796226120L;}
#if !defined(__linux__)  // no Linux a libc ja tem localtime_r
static inline struct tm* localtime_r(const time_t* t,struct tm* out){const struct tm* g=gmtime(t);if(!g)return nullptr;*out=*g;return out;}
#endif
String hhmm(long){return "09:54";}
String ago(long){return "há 57 min";}
String num(float f,int n=1){char buf[64];std::snprintf(buf,sizeof(buf),"%.*f",n,(double)f);String s(buf);s.replace(".",",");return s;}
String metric(float f,const String& u,bool fresh){return fresh&&isfinite(f)?num(f,0)+u:String("--");}
String consolePower(const Console& c){return c.power=="on"?"Ligado":c.power=="standby"?"Em repouso":c.power=="off"?"Desligado":"Estado desconhecido";}
bool consoleFresh(const Console& c){return dataCurrentNow()&&c.at>0&&nowPi()-c.at<=120;}
static String jsonStr(const String& s){return String("\"")+s+"\"";}
String toastMsg;uint32_t toastAt=0;
void toast(const String& m){toastMsg=m;dirty=true;}
void weatherIcon(const String&,int,int,bool,uint32_t=0){}
bool confirmed(const String& k){if(confirmKey==k&&millis()-confirmAt<5000){confirmKey="";return true;}confirmKey=k;confirmAt=millis();return false;}
struct Action{String path,body;};
std::vector<Action> sent;std::vector<Button> buttons;
bool sendCommand(const String& p,const String& b){sent.push_back({p,b});return true;}
void addButton(int x,int y,int w,int h,std::function<void()> fn,int skew=0){buttons.push_back({x,y,w,h,fn,0,skew});}

#include "assets/GH25Icons.h"
#include "PanelGfx26.h"
#include "PanelFeedbackDraw.h"
#include "PanelOffline.h"
#include "PanelIdleAlert.h"
#include "PanelHealth.h"
#include "PanelOfflineDraw.h"
static paneloffline::Tracker offlineTracker;
static bool updateDoorIndicator(){
  panelidlealert::Sample samples[16];int n=0;
  for(const auto& d:D.doors){if(n>=16)break;samples[n++]={d.online,d.open,d.gate};}
  bool fresh=dataCurrentNow()&&D.homeFresh;
  return panelidlealert::indicatorUpdate(panelidlealert::doorIndicator,panelidlealert::countSamples(samples,n),fresh,millis());
}
static panelhealth::Tracker health;
static uint32_t bootCount=42;
static volatile uint32_t panelFetchFailCount=0;
static const gh26font::Font& legacyFont(const lgfx::IFont* f,float size){
  const float px=(f==F_S?20:f==F_M?28:40)*size;
  static const struct{int px;const gh26font::Font* font;} opts[]={{16,&gh26font::r16},{18,&gh26font::r18},{20,&gh26font::r20},{28,&gh26font::r28},{40,&gh26font::r40},{46,&gh26font::b46}};
  const gh26font::Font* best=opts[0].font;float diff=1e9f;
  for(auto& o:opts)if(std::fabs(o.px-px)<diff){diff=std::fabs(o.px-px);best=o.font;}
  return *best;
}
void text(const String& s,int x,int y,const lgfx::IFont* f,uint32_t c,int w=0,textdatum_t d=top_left,float size=1,float=1){
  if(f==F_NUM_L||f==F_NUM_M){g26TextF(gh26font::b46,s,x,y,c,w,d);return;}
  g26TextF(legacyFont(f,size),s,x,y,c,w,d);
}
static constexpr uint32_t C_BG=0x090B0Cu,C_PANEL=0x1C1E20u,C_PANEL2=0x2A2C2Fu,C_LINE=0x34363Au,
  C_TEXT=0xF5F5F5u,C_DIM=0xA4A6A8u,C_FAINT=0x6A6C6Eu,C_ACCENT=0x2B8FA3u,C_OK=0x557F00u,
  C_OPEN=0x7FE3D0u,C_ALERT=0xFF5D5Du,C_GOLD=0xFFCC00u,C_ORANGE=0xFF9A3Cu;
static const int PAD=24,TOP_H=76;
static const uint32_t IDLE_CLOCK_MS=900000;
bool idleClock=false;uint32_t lastInteractionAt=0;int idleStyleSim=0;bool personaSim=false;
uint32_t mix(uint32_t a,uint32_t,float){return a;}
void bigNum(const String& s,int x,int y,const lgfx::IFont* f,uint32_t c,bool=false){text(s,x,y,f,c);}
void card(int x,int y,int w,int h,const char* label=nullptr,uint32_t border=C_LINE){
  cv->fillRoundRect(x,y,w,h,18,C_PANEL);cv->drawRoundRect(x,y,w,h,18,border);if(label)text(label,x+20,y+16,F_S,C_DIM);
}
void drawButton(int x,int y,int w,int h,const String& label,uint32_t fill,uint32_t fg,std::function<void()> fn,const lgfx::IFont* f){
  cv->fillRoundRect(x,y,w,h,12,fill);text(label,x+w/2,y+h/2,f,fg,w-16,middle_center);addButton(x,y,w,h,fn);
}
struct PanelOtaMock{bool uploading=false;int progress=0;bool on=false;
  bool active()const{return on;}String code()const{return "123456";}int secondsLeft()const{return 120;}
  void enable(){on=true;}void close(){on=false;}} panelOta;
struct SpriteMock{void pushSprite(Canvas*,int,int){}};
SpriteMock* cameraSprite=nullptr;
String cameraMessage,cameraRequestedPath;long cameraSnapshotAt=0;bool cameraPreparing=false,cameraPending=false;
uint32_t cameraRequestedAt=0;uint32_t cameraWaitMs=30000;
std::vector<String> imgWanted;struct{void take(){}void give(){}}dataMutex;int portMAX_DELAY=0;
void xSemaphoreTake(...){}void xSemaphoreGive(...){}
struct IpMock{String toString()const{return "192.168.3.108";}};
struct WifiMock{IpMock localIP()const{return IpMock();}}wifiMock;
#define WiFi wifiMock
#include "PanelLightGrid.h"
#include "PanelLightState.h"
#include "PanelAssetUpdate.h"
static panelasset::Machine assetUpdate;
static volatile bool assetUpdateRequested=false;
static void requestAssetUpdate(){panelasset::beginDownload(assetUpdate);assetUpdateRequested=true;}
static void restartForAssetApply(){}
#include "PanelScreens.h"
#include "PanelHomeV2.h"

// Cartão simulado: uma pasta do host faz o papel de /sdcard.
static std::string sdRoot;
struct G26File {
  FILE* f=nullptr;
  bool open(const String& p){f=fopen((sdRoot+p.c_str()).c_str(),"rb");return f!=nullptr;}
  size_t size(){long c=ftell(f);fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,c,SEEK_SET);return (size_t)n;}
  size_t read(uint8_t* b,size_t n){return fread(b,1,n,f);}
  void close(){if(f)fclose(f);f=nullptr;}
};
static bool g26FsBegin(){return !sdRoot.empty();}
static void g26FsEnd(){}
static uint8_t* g26AllocMem(size_t n){return (uint8_t*)malloc(n);}
static void g26FreeMem(uint8_t* p){free(p);}
static size_t g26FreeMemBytes(){return 24u*1024u*1024u;}
#include "PanelLights26.h"
#include "PanelHome26.h"
#include "PanelScenes26.h"
static panellights::Callbacks lightCallbacks();
static const LightItem* findLight(const String& id);
static int lightPage=0;static String lightDetailId;
static String pfName(const String& pf){return pf=="ps5"?"PlayStation 5":pf=="xbox"?"Xbox":pf;}
static uint32_t pfColor(const String&){return 0x22D3EEu;}
#include "PanelPersona.h"


// Grade de luzes no simulador: mesmos callbacks do firmware, sem rede.
static const LightItem* findLight(const String& id){
  for(auto& it:D.lights)if(it.id==id)return &it;return nullptr;
}
static panellights::Callbacks simLightCallbacks(){
  panellights::Callbacks cb;
  cb.onToggle=[](const LightItem& it){
    if(it.kind=="partylight"){
      if(panellights::knownOf(it))sendCommand("/api/lights",panellights::commandBody(it,String("\"on\":")+(it.on?"false":"true")));
      return;}
    lightToggle(it,millis());};
  cb.onOpen=[](const LightItem& it){lightDetailId=it.id;};
  cb.onBri=[](const LightItem& it,int v){
    if(it.kind=="partylight"){
      if(panellights::knownOf(it))sendCommand("/api/lights",panellights::commandBody(it,"\"bri\":"+String(v)+",\"on\":true"));
      return;}
    lightBri(it,v,millis());};
  cb.onColor=[](const LightItem& it,const String& key,int r,int g,int b){
    if(it.kind=="partylight"){
      if(panellights::knownOf(it))sendCommand("/api/lights",panellights::commandBody(it,"\"color\":"+jsonStr(key)+",\"on\":true"));
      return;}
    lightColor(it,key,r,g,b,millis());};
  cb.onBack=[]{lightDetailId="";};
  cb.onPage=[](int d){lightPage=panellightgrid::clampPage(lightPage+d,(int)D.lights.size());};
  cb.onEffects=[](){};
  return cb;
}
static panellights::Callbacks lightCallbacks(){return simLightCallbacks();}
static void drawLightsSim(){
  buttons.clear();cv=&frame;W=SCREEN_W;
  cv->fillScreen(G6_BG);
  if(lightDetailId.length()){
    for(auto& it:D.lights)if(it.id==lightDetailId){
      panellights::drawDetail({24,92,SCREEN_W-48,H-108},it,D.colors,simLightCallbacks());return;}
  }
  panellights::drawGrid({24,92,SCREEN_W-48,560},D.lights,lightPage,simLightCallbacks());
}

static G26Map frameMap,pageMap;

static void writeBmp(const std::string& path){
  const int rowBytes=(SCREEN_W*3+3)&~3,dataSize=rowBytes*H;
  unsigned char head[54]={0};head[0]='B';head[1]='M';
  auto put32=[&](int off,uint32_t v){for(int i=0;i<4;i++)head[off+i]=(v>>(8*i))&255;};
  put32(2,54+dataSize);put32(10,54);put32(14,40);put32(18,SCREEN_W);put32(22,H);head[26]=1;head[28]=24;put32(34,dataSize);
  FILE* f=fopen(path.c_str(),"wb");if(!f){std::cerr<<"falha "<<path<<"\n";return;}
  fwrite(head,1,54,f);std::vector<unsigned char> row(rowBytes,0);
  for(int y=H-1;y>=0;y--){for(int x=0;x<SCREEN_W;x++){uint16_t v=Canvas::sw(frame.fb[(size_t)y*SCREEN_W+x]);
    row[x*3]=(v&31)*255/31;row[x*3+1]=((v>>5)&63)*255/63;row[x*3+2]=((v>>11)&31)*255/31;}fwrite(row.data(),1,rowBytes,f);}
  fclose(f);
}

static int checkGeometry(const char* name){
  int bad=0;
  for(size_t i=0;i<buttons.size();i++){
    auto& a=buttons[i];
    if(!(a.w>0&&a.h>0&&a.x>=0&&a.y>=0&&a.x+a.w<=SCREEN_W&&a.y+a.h<=H)){std::cerr<<name<<": botão fora da tela "<<a.x<<","<<a.y<<","<<a.w<<","<<a.h<<"\n";bad++;}
    for(size_t j=i+1;j<buttons.size();j++){auto& b=buttons[j];
      if(a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h){std::cerr<<name<<": sobreposição "<<a.x<<","<<a.y<<","<<a.w<<","<<a.h<<" x "<<b.x<<","<<b.y<<","<<b.w<<","<<b.h<<"\n";bad++;}}
  }
  return bad;
}

// Réplica do render() 2.6 do Painel.ino para as páginas disponíveis no host.
static void render(){
  updateDoorIndicator();
  buttons.clear();g26Use(frameMap);
  persona::uiStyle=personaSim?1:0;persona::idleStyle=idleStyleSim;
  panelfeedback::setNeutralFeedback(personaSim&&persona::neutral());
  persona::persist=[](){idleStyleSim=persona::idleStyle;};
  persona::previewIdle=[](){idleClock=true;dirty=true;};
  persona::backTo25=[](){};
  persona::drawLegacyScaled=[](){
    pageCanvas.fillScreen(G6_BG);cv=&pageCanvas;W=PAGE_W;g26Use(pageMap);size_t first=buttons.size();
    if(tab==T_CAMERAS)drawCameras();else if(tab==T_PANEL)drawPanelControl();
    cv=&frame;W=SCREEN_W;g26Use(frameMap);
    const float scale=936.0f/PAGE_W;pageCanvas.setPivot(PAGE_W/2,H/2);
    pageCanvas.pushRotateZoom(&frame,768,84+H*scale/2,0,scale,scale);
    for(size_t i=first;i<buttons.size();i++){buttons[i].x=300+(int)(buttons[i].x*scale);buttons[i].y=84+(int)(buttons[i].y*scale);buttons[i].w=max(24,(int)(buttons[i].w*scale));buttons[i].h=max(24,(int)(buttons[i].h*scale));buttons[i].ox=300;}
  };
  if(idleClock){
    if(panelidle::normalize(idleStyleSim)==panelidle::Style::Persona)persona::idle();
    else drawIdleClock26(panelidle::normalize(idleStyleSim));
    paneloffline::drawBadge26(offlineTracker,millis());return;}
  if(personaSim){persona::render();paneloffline::drawBadge26(offlineTracker,millis());return;}
  cv->fillScreen(G6_BG);
  bool full=tab==T_HOME||tab==T_CASA_MENU||tab==T_EQUIP_MENU;
  if(!D.ok){g26Text("Conectando ao Raspberry Pi...",670,H/2,F26_R28,G6_DIM,1100,middle_center);}
  else if(full){if(tab==T_CASA_MENU)drawCasaMenu26();else if(tab==T_EQUIP_MENU)drawEquipMenu26();else if(customEdit.active){sceneTitleOverride="Editar widgets";drawCustomEditor();}else if(sceneLayoutNow()=="custom"){sceneTitleOverride="Minha cena";drawCustom();}else drawHome26();}
  else{
    pageCanvas.fillScreen(G6_BG);cv=&pageCanvas;W=PAGE_W;g26Use(pageMap);size_t first=buttons.size();
    if(tab==T_CAMERAS)drawCameras();else if(tab==T_PANEL)drawPanelControl();
    cv=&frame;W=SCREEN_W;g26Use(frameMap);pageCanvas.pushSprite(&frame,G6_PAGE_X,0);
    for(size_t i=first;i<buttons.size();i++){buttons[i].x+=G6_PAGE_X;buttons[i].ox=G6_PAGE_X;}
    g26Fill(G6_PAGE_X,0,SCREEN_W-G6_PAGE_X,76,G6_BG);
  }
  drawSidebar26();drawHeader26();
  if(D.ok&&tab==T_PANEL){g26Fill(G6_PAGE_X+1,640,SCREEN_W-G6_PAGE_X-1,76,G6_BG);drawAssetStatus26(98,646,830);
    buttons.erase(std::remove_if(buttons.begin(),buttons.end(),[](const Button& b){return b.y>=716;}),buttons.end());
    g26Fill(G6_PAGE_X+1,716,SCREEN_W-G6_PAGE_X-1,84,G6_BG);
    drawIdleStyleSelector26(98,724,1158,panelidle::normalize(idleStyleSim),
      [](panelidle::Style st){idleStyleSim=(int)st;dirty=true;toast(String("Descanso: ")+panelidle::label(st));},
      [](){idleClock=true;dirty=true;});
    g26Round(944,656,312,44,8,G6_SURF);g26Text("Voltar à interface 2.5",1100,678,F26_M18,G6_TEXT,296,middle_center);addButton(944,656,312,44,[](){});}
  paneloffline::drawBadge26(offlineTracker,millis());
  if(toastMsg.length()){int tw=min(760,max(360,g26Width(F26_M22,toastMsg)+60)),tx=(W-tw)/2,ty=H-92;
    g26Round(tx,ty,tw,60,12,0x17191Au,245);g26Stroke(tx,ty,tw,60,12,2,G6_LIME);g26Text(toastMsg,W/2,ty+30,F26_M22,C_TEXT,tw-40,middle_center);}
}

static void baseData(){
  D=PanelData();D.ok=true;D.homeFresh=true;D.motionOnline=true;D.tvPowerKnown=true;D.gotAt=millis();netOk=true;
  D.temps={{"Sala de jogos",true,29.4f,21,30,70,0,0,"eb3b16681c19b099a9jtzm"},{"Cima Fora",true,30.9f,19,31,99,0,0,"eb606b8989e5d3ddc2oe3u"}};
  D.wOk=true;D.wAt=nowPi()-60;D.wTemp=27;D.wText="Garoa";D.city="Tambaú";D.days.push_back({"2026-12-02","Garoa",31,19,60});
  D.plugs={{"PC",true,true,182,2.08f},{"TV",true,true,89,.44f},{"Consoles",true,true,12,.12f}};
  D.energyTodayHasData=true;D.energyToday=1.13f;D.tarifa=1.16f;
  // Fase 1 simulada (só prévia): estimativa e adaptativo em observação.
  D.phase1.energyPresent=true;D.phase1.wattsNow=214;D.phase1.todayKwh=1.87f;
  D.phase1.monthKwh=42.3f;D.phase1.sessionKwh=0.64f;
  D.phase1.adaptivePresent=true;D.phase1.adaptiveEnabled=true;
  D.phase1.adaptiveObserveOnly=true;D.phase1.adaptiveBri=70;D.phase1.adaptiveTempK=4000;
  D.doors={{"Janela 1",true,false,false,0,0},{"Janela 2",true,false,false,0,0},{"Janela 3",true,false,false,0,0},{"Portão",true,false,true,0,0}};
  D.hasMotion=true;D.motionName="Escada";D.lastSeen=nowPi()-3420;
  D.cobOk=D.wsOk=D.ceilingConfigured=D.ceilingOk=true;
  D.cobOn=false;D.cobBri=0;D.wsOn=true;D.wsBri=66;D.wsR=0;D.wsG=207;D.wsB=239;D.ceilingOn=false;D.ceilingBri=89;
  D.pcOnline=D.pcMetricsFresh=true;D.pcMetricsAt=nowPi()-5;D.cpuTemp=57;D.gpuTemp=54;
  D.tvConnected=true;D.tvOn=false;
  D.consoleApi=true;Console ps,xb;ps.id="ps5";ps.power="unknown";ps.at=nowPi()-5;xb.id="xbox";xb.power="standby";xb.at=ps.at;xb.canWake=true;D.consoles={ps,xb};
  D.shutdownApi=D.shutdownCanStart=true;D.cameraConfigured=true;D.cameraChannels={1,5,7,8};
  D.scenesOk=true;D.scenesRev=7;D.sceneCurrent="spatial";D.sceneDefault="spatial";D.sceneMode="auto";
  D.scenes={{"spatial","Spatial","spatial",true,80,{}},{"custom","Personalizado","custom",true,80,
    {{"relogio","clock",0,0,4,2},{"clima","weather",4,0,4,2},{"consumo","power_now",8,0,4,2},
     {"janelas","windows",0,2,6,2},{"luzes","light_consoles",6,2,6,2}}}};
  D.colors={{"teal",0,180,170},{"indigo",30,40,255},{"quente",255,140,40},
            {"magenta",255,0,255},{"ambar",255,90,0},{"roxo",140,0,255}};
  D.lights={
    {"cob","cob","Mesa · consoles",true,true,true,false,70,255,170,90,true,true,false,false},
    {"ws","ws","Mesa · PC",true,true,true,false,45,0,180,170,true,true,true,false},
    {"sala","ws","Sala",true,true,false,false,60,255,140,40,true,true,true,false},
    {"quarto","ws","Quarto",true,false,false,false,0,0,0,0,true,true,true,false},
    {"escritorio","ws","Escritório",true,true,true,false,80,140,0,255,true,true,true,false},
    {"ceiling","ceiling","LED do teto",true,true,false,false,35,255,224,160,true,true,false,false},
    {"partylight","partylight","PartyLight",true,true,true,false,70,255,90,0,true,true,true,true}};
  lightPage=0;lightDetailId="";
  lightPendings.clear();lightLastKnown.clear();lightSeqCounter=0;sent.clear();
  lightDispatch=[](const String& body,const String&,uint32_t){
    sent.push_back({"/api/lights",body});return true;};
  lightNotify=[](const String& m){toast(m);};
  assetUpdate=panelasset::Machine();assetUpdateRequested=false;
  panelcustom::cancel(customEdit);
  tab=T_HOME;idleClock=false;idleStyleSim=0;personaSim=false;persona::intensity=panelpersona::Intensity();persona::night=false;persona::color=0;panelfeedback::setNeutralFeedback(false);persona::footballOpen=false;offlineTracker=paneloffline::Tracker();confirmKey="";toastMsg="";eventsHealthy=true;eventsAliveAt=eventsLastOkAt=millis();
}

// Futebol de exemplo, claramente de simulação (fonte "simulação", times
// fictícios): ao vivo, próximos com favorito, recentes, classificação e
// aviso, como o bloco "football" do /api/panel passará a publicar.
static void seedFootballSim(){
  FootballData f;
  f.present=true;f.ok=true;f.at=nowPi()-120;f.ageS=120;f.source="simulação";
  FootballMatch live;live.league="Liga Exemplo";live.home="Estrela do Norte";
  live.away="Porto Azul";live.homeGoals=2;live.awayGoals=1;live.minute=67;
  live.status="2º tempo";f.live={live};
  FootballMatch n1;n1.league="Liga Exemplo";n1.home="Vale Verde";n1.away="Serra Alta";
  n1.start=nowPi()+3*3600;n1.status="agendado";
  FootballMatch n2;n2.league="Copa Exemplo";n2.home="Estrela do Norte";n2.away="Rio Claro";
  n2.start=nowPi()+26*3600;n2.status="agendado";n2.favorite=true;
  FootballMatch n3;n3.league="Liga Exemplo";n3.home="Porto Azul";n3.away="Monte Belo";
  n3.start=nowPi()+3*86400;n3.status="agendado";
  f.next={n1,n2,n3};
  FootballMatch r1;r1.league="Liga Exemplo";r1.home="Rio Claro";r1.away="Monte Belo";
  r1.homeGoals=0;r1.awayGoals=0;r1.status="Encerrado";
  FootballMatch r2;r2.league="Copa Exemplo";r2.home="Serra Alta";r2.away="Vale Verde";
  r2.homeGoals=3;r2.awayGoals=2;r2.status="Encerrado";
  f.recent={r1,r2};
  f.standingsLeague="Liga Exemplo";
  f.standings={{1,"Estrela do Norte",34,14},{2,"Porto Azul",31,14},
               {3,"Vale Verde",28,14},{4,"Serra Alta",25,14},
               {5,"Rio Claro",21,14},{6,"Monte Belo",18,14}};
  f.notification="Gol do Estrela do Norte: 2 × 1 no Porto Azul";
  f.notificationAt=nowPi()-600;
  D.football=f;
}

int main(int argc,char** argv){
  if(argc<4){std::cerr<<"uso: preview-2.6 <saida> <raiz|-> <cenario>\n";return 2;}
  std::string out=argv[1],root=argv[2],scene=argv[3];
  sdRoot=root=="-"?"":root;
  frameMap=g26Probe(frame,SCREEN_W,H);pageMap=g26Probe(pageCanvas,PAGE_W,H);
  if(frameMap.mode!=0||!frameMap.swap||pageMap.mode!=0){std::cerr<<"autoteste de mapa falhou\n";return 3;}
  g26Use(frameMap);
  bool loaded=g26LoadAssets();
  std::cout<<"cartao: "<<(loaded?"ok":"falha")<<" | "<<g26Sd.status<<"\n";
  if(scene=="loader")return loaded?0:1;
  baseData();
  if(scene=="home-apagada"){
    D.wsOn=false;D.pcOnline=false;D.pcMetricsFresh=false;D.tvOn=true;D.tvActiveInput="HDMI 2";
    D.doors[1].open=true;D.doors[2].online=false;
    D.consoles[0].power="on";D.consoles[0].canSleep=true;D.consoles[1].power="off";
  } else if(scene=="home-acesa"){
    D.cobOn=true;D.cobBri=100;D.ceilingOn=true;D.ceilingBri=100;D.wsBri=100;D.tvOn=true;D.tvActiveInput="HDMI 1";
  } else if(scene=="home-eventos"||scene=="descanso-eventos"){
    // Oscilacao corrigida: painel de 40 s atras (reserva de 45 s), eventos
    // saudaveis a cada ~10 s provando "sem mudanca": online e dado atual.
    D.gotAt=millis()-40000;eventsHealthy=true;
    eventsAliveAt=eventsLastOkAt=millis()-5000;
    if(scene=="descanso-eventos")idleClock=true;
  } else if(scene=="home-offline"){
    D.gotAt=millis()-60000;eventsHealthy=false;eventsAliveAt=eventsLastOkAt=millis()-60000;
    D.motionName="Escada do andar de cima com nome bem longo";
  } else if(scene=="home-offline-selo"){
    // Pi caiu há 7 min: última tela em cache, selo no rodapé, comandos
    // indisponíveis (interruptores desconhecidos) e navegação livre.
    D.gotAt=millis()-7*60000;netOk=false;eventsHealthy=false;eventsAliveAt=eventsLastOkAt=D.gotAt;
    paneloffline::noteSuccess(offlineTracker,D.gotAt);
    paneloffline::observe(offlineTracker,millis()-60000,true,1);
    paneloffline::observe(offlineTracker,millis(),true,2);
  } else if(scene=="home-indisponivel"){
    D.homeFresh=false;D.temps.clear();D.plugs.clear();D.tvConnected=false;D.pcOnline=false;D.pcMetricsFresh=false;
    D.energyTodayHasData=false;D.consoleApi=false;D.shutdownCanStart=false;D.wOk=false;D.ceilingConfigured=false;
  } else if(scene=="home-confirmar"){
    confirmKey="shutdown-all";confirmAt=millis();
  } else if(scene=="casa")tab=T_CASA_MENU;
  else if(scene=="equipamentos")tab=T_EQUIP_MENU;
  else if(scene=="cameras")tab=T_CAMERAS;
  else if(scene=="configuracoes")tab=T_PANEL;
  else if(scene=="configuracoes-diagnostico"){
    // Telemetria semeada: resumo de diagnóstico nas Configurações.
    tab=T_PANEL;
    panelhealth::observe(health,millis()-3*3600*1000-12*60*1000);
    panelhealth::observe(health,millis());
    for(int i=0;i<120;i++)panelhealth::noteFrameDrawn(health,170+(i%40));
    for(int i=0;i<85;i++)panelhealth::noteFrameSkipped(health);
    for(int i=0;i<37;i++){panelhealth::noteTouchDown(health);panelhealth::noteTouchHit(health);}
    for(int i=0;i<4;i++){panelhealth::noteTouchDown(health);panelhealth::noteTouchMiss(health);}
    health.wifiDrops=2;health.wifiReconnects=2;panelFetchFailCount=9;
  }
  else if(scene=="configuracoes-arte"){
    // Arte nova baixada e validada, esperando o reinício para aplicar.
    tab=T_PANEL;
    panelasset::beginDownload(assetUpdate);
    panelasset::noteDownloaded(assetUpdate,panelasset::packageBytes());
    panelasset::beginValidate(assetUpdate);
    panelasset::markWaitingBoot(assetUpdate);
  }
  else if(scene=="descanso")idleClock=true;
  else if(scene=="descanso-noite"){idleClock=true;idleStyleSim=1;}
  else if(scene=="descanso-fusao"){idleClock=true;idleStyleSim=2;}
  else if(scene=="descanso-aberto"){idleClock=true;D.doors[3].open=true;D.doors[1].open=true;}
  else if(scene=="descanso-offline"){idleClock=true;idleStyleSim=1;D.gotAt=millis()-7*60000;netOk=false;eventsHealthy=false;eventsAliveAt=eventsLastOkAt=D.gotAt;
    paneloffline::noteSuccess(offlineTracker,D.gotAt);
    paneloffline::observe(offlineTracker,millis()-60000,true,1);
    paneloffline::observe(offlineTracker,millis(),true,2);}
  else if(scene=="cabecalho-aberto"){D.doors[3].open=true;D.doors[1].open=true;}
  else if(scene=="cabecalho-cache"){
    // Portão aberto na última leitura; Pi caiu: indicador em cache + selo.
    D.doors[3].open=true;updateDoorIndicator();
    D.gotAt=millis()-7*60000;netOk=false;eventsHealthy=false;eventsAliveAt=eventsLastOkAt=D.gotAt;
    paneloffline::noteSuccess(offlineTracker,D.gotAt);
    paneloffline::observe(offlineTracker,millis()-60000,true,1);
    paneloffline::observe(offlineTracker,millis(),true,2);
  }
  else if(scene=="home-pendente"){}   // destaque e selo desenhados apos o render, abaixo
  else if(scene=="personalizado"){D.sceneCurrent="custom";}
  else if(scene=="personalizado-editar"){
    D.sceneCurrent="custom";
    panelcustom::Box boxes[5]={};
    const SceneItem* item=customSceneItem();
    int n=0;for(const auto&w:item->widgets){auto&b=boxes[n++];snprintf(b.id,sizeof(b.id),"%s",w.id.c_str());
      snprintf(b.kind,sizeof(b.kind),"%s",w.kind.c_str());b.col=w.col;b.row=w.row;b.w=w.w;b.h=w.h;}
    if(!panelcustom::begin(customEdit,item->id.c_str(),D.scenesRev,boxes,n)){std::cerr<<"edicao nao abriu\n";return 2;}
    panelcustom::select(customEdit,2);panelcustom::cycleKind(customEdit,1);  // consumo -> energia hoje, nao salvo
  }
  else if(scene=="iluminacao-7")tab=T_LUZES;
  else if(scene.rfind("persona-",0)==0){
    personaSim=true;
    if(scene=="persona-home"||scene=="persona-toque")tab=T_HOME;
    else if(scene=="persona-neutro-home"){tab=T_HOME;persona::color=1;}
    else if(scene=="persona-neutro-luzes"){tab=T_LUZES;persona::color=1;
      D.tuya={{"tuya-led","led mesa videogame",false,true,""},
              {"tuya-garagem","Garagem",true,false,""},
              {"tuya-sw","Botão 1",true,true,"switch_1"},
              {"tuya-sw","Botão 2",false,true,"switch_2"},
              {"tuya-sw","Botão 3",false,true,"switch_3"},
              {"tuya-sw","Botão 4",false,true,"switch_4"}};}
    else if(scene=="persona-neutro-configuracoes"){tab=T_PANEL;persona::color=1;}
    else if(scene=="persona-intensidade"){tab=T_HOME;panelpersona::intensityTouch(persona::intensity,1,70,millis());}
    else if(scene=="persona-luzes"){tab=T_LUZES;
      // Interruptores Tuya como o Pi publica (regressão: sumiam no Persona).
      D.tuya={{"tuya-led","led mesa videogame",false,true,""},
              {"tuya-garagem","Garagem",true,false,""},
              {"tuya-sw","Botão 1",true,true,"switch_1"},
              {"tuya-sw","Botão 2",false,true,"switch_2"},
              {"tuya-sw","Botão 3",false,true,"switch_3"},
              {"tuya-sw","Botão 4",false,true,"switch_4"}};}
    else if(scene=="persona-detalhe"){tab=T_LUZES;lightDetailId="ws";}
    else if(scene=="persona-casa"){tab=T_CASA;D.doors[1].open=true;}
    else if(scene=="persona-cameras")tab=T_CAMERAS;
    else if(scene=="persona-jogos"){tab=T_JOGOS;Game g;g.title="Elden Ring";g.pf="ps5";g.sub="Explorando";D.playing={g};D.recent={g};seedFootballSim();}
    else if(scene=="persona-futebol"){tab=T_JOGOS;seedFootballSim();persona::footballOpen=true;}
    else if(scene=="persona-configuracoes")tab=T_PANEL;
    else if(scene=="persona-descanso"){idleClock=true;idleStyleSim=3;}
    else if(scene=="persona-luz-lenta"||scene=="persona-luz-aguardando"||
            scene=="persona-luz-falha"||scene=="persona-luz-cache"){
      // Comando de luz lento/falho/cache com o registro otimista real.
      if(scene=="persona-luz-cache"){
        tab=T_LUZES;
        D.lights[1].stale=true;D.lights[1].staleAgeS=30;   // ws em cache recente
        if(!lightCanCommand(D.lights[1])){std::cerr<<"cache recente deveria comandar\n";return 2;}
        if(lightCanCommand(D.lights[3])){std::cerr<<"sem leitura nao deveria comandar\n";return 2;}
      }else{
        tab=T_HOME;
        if(scene=="persona-luz-falha"){
          lightToggle(D.lights[0],millis());               // cob: pretende apagar
          if(lightDisplay(D.lights[0],millis()).on){std::cerr<<"pretendido nao apareceu\n";return 2;}
          mockMillis+=500;lightTick(millis(),{});
          uint32_t seq=lightPendings[0].p.seq;
          lightTick(millis(),{{seq,"cob",3,"Sem resposta do controlador."}});
          if(!lightDisplay(D.lights[0],millis()).on){std::cerr<<"falha nao reverteu\n";return 2;}
          if(toastMsg.indexOf("controlador")<0){std::cerr<<"falha sem aviso: "<<toastMsg<<"\n";return 2;}
        }else{
          // +/+/+ rapidos coalescem num comando final so (75%).
          lightBri(D.lights[1],55,millis());
          mockMillis+=150;lightBri(D.lights[1],65,millis());
          mockMillis+=150;lightBri(D.lights[1],75,millis());
          panelpersona::intensityTouch(persona::intensity,1,75,millis());
          mockMillis+=500;lightTick(millis(),{});
          if(sent.size()!=1||sent[0].body.indexOf("\"bri\":75")<0){
            std::cerr<<"coalescencia falhou: "<<sent.size()<<" comandos\n";return 2;}
          if(scene=="persona-luz-aguardando"){
            uint32_t seq=lightPendings[0].p.seq;
            lightTick(millis(),{{seq,"ws",1,""}});         // aceito, sem confirmar
            mockMillis+=6000;                              // intensidade ja sumiu
            D.gotAt=millis();eventsAliveAt=eventsLastOkAt=millis();
            lightTick(millis(),{});
            if(lightDisplay(D.lights[1],millis()).pendingPhase!=2){
              std::cerr<<"selo deveria ser aguardando\n";return 2;}
            if(panelpersona::intensityAlpha(persona::intensity,millis())!=0){
              std::cerr<<"intensidade deveria ter sumido\n";return 2;}
          }
        }
      }
    }
    else if(scene=="persona-offline"){tab=T_HOME;D.gotAt=millis()-7*60000;netOk=false;eventsHealthy=false;eventsAliveAt=eventsLastOkAt=D.gotAt;
      paneloffline::noteSuccess(offlineTracker,D.gotAt);
      paneloffline::observe(offlineTracker,millis()-60000,true,1);
      paneloffline::observe(offlineTracker,millis(),true,2);}
    else {std::cerr<<"cenario persona desconhecido\n";return 2;}
  }
  else if(scene!="home"){std::cerr<<"cenario desconhecido\n";return 2;}
  if(scene=="iluminacao-7")drawLightsSim();else render();
  if(scene=="persona-toque"){
    // Mesmo desenho do firmware sobre o quadro pronto: destaque de toque
    // numa cena e selo pendente num bloco de luz, os dois seguindo o
    // paralelogramo (skew registrado no botao), sem retangulo reto.
    for(auto& b:buttons)if(b.x==489&&b.y==104)
      panelfeedback::drawPressHighlight({b.x,b.y,b.w,b.h,b.skew});
    for(auto& b:buttons)if(b.x==300&&b.y==182&&b.h>50)
      panelfeedback::drawPendingMark({b.x,b.y,b.w,b.h,b.skew},2);
  }
  if(scene=="home-pendente"){
    // Mesmo desenho do firmware sobre o quadro pronto: borda do toque num
    // interruptor e selo "enviando..." no botao do comando.
    panelfeedback::drawPressHighlight({1196,443,56,30});
    panelfeedback::drawPendingMark({1040,674,224,109},2);
  }
  int bad=checkGeometry(scene.c_str());
  writeBmp(out+"/"+scene+".bmp");
  // Comandos: o toque no interruptor do PS5 desconhecido não pode gerar comando.
  if(scene=="home"){
    sent.clear();
    for(auto& b:buttons)if(b.x==1196&&b.y==443){b.fn();}
    if(!sent.empty()){std::cerr<<"PS5 desconhecido gerou comando\n";bad++;}
    if(tab!=T_CONSOLES){std::cerr<<"PS5 desconhecido deveria abrir a página dos consoles\n";bad++;}
    tab=T_HOME;render();sent.clear();
    for(auto& b:buttons)if(b.x==1040&&b.y==674)b.fn();
    if(!sent.empty()){std::cerr<<"Desligar tudo enviou com um toque\n";bad++;}
    for(auto& b:buttons)if(b.x==1040&&b.y==674)b.fn();
    if(sent.size()!=1||sent[0].path!="/api/shutdown/jobs"){std::cerr<<"Desligar tudo não confirmou no segundo toque\n";bad++;}
  }
  if(scene=="personalizado-editar"){
    sent.clear();
    for(auto&b:buttons)if(b.x==736&&b.y==600)b.fn();  // Cancelar
    if(!sent.empty()||customEdit.active){std::cerr<<"cancelar enviou ou nao fechou\n";bad++;}
    // Reabre e salva: um unico POST com a revisao base da leitura.
    render();
    for(auto&b:buttons)if(b.x==1096&&b.y==97)b.fn();  // Editar
    if(!customEdit.active){std::cerr<<"botao Editar nao abriu\n";bad++;}
    panelcustom::cycleKind(customEdit,1);render();
    for(auto&b:buttons)if(b.x==992&&b.y==600)b.fn();  // Salvar
    if(sent.size()!=1||sent[0].path!="/api/display/scenes/widgets"||
       sent[0].body.indexOf("\"base_revision\":7")<0){
      std::cerr<<"salvar nao enviou a composicao com revisao base\n";bad++;}
  }
  if(scene=="persona-luzes"){
    // Faixa Tuya: 7 luzes (grade compacta) + 6 itens, layout do estilo.
    auto lay=panelpersona::lightsLayout((int)D.lights.size(),(int)D.tuya.size());
    int bw=panelpersona::tuyaBlockW(lay.tuyaCols);
    auto tuyaBtn=[&](int i){
      int x=300+(i%lay.tuyaCols)*(bw+16),y=lay.tuyaY+(i/lay.tuyaCols)*(lay.tuyaBlockH+12);
      for(auto& b:buttons)if(b.x==x&&b.y==y&&b.w==bw&&b.h==lay.tuyaBlockH)return true;
      return false;};
    // Botões 1-4 e led mesa videogame comandáveis; Garagem (sem luz)
    // somente leitura, sem botão.
    if(!tuyaBtn(0)||tuyaBtn(1)||!tuyaBtn(2)||!tuyaBtn(3)||!tuyaBtn(4)||!tuyaBtn(5)){
      std::cerr<<"faixa Tuya sem os botoes esperados\n";bad++;}
    for(auto& b:buttons)if(b.x>=300&&b.y>=lay.tuyaY&&b.y<714&&b.skew!=14){
      std::cerr<<"botao Tuya sem diagonal Persona\n";bad++;break;}
    // Toque no Botão 2 (desligado) comanda com id+code, como no visual atual.
    sent.clear();
    int bx=300+(3%lay.tuyaCols)*(bw+16),by=lay.tuyaY+(3/lay.tuyaCols)*(lay.tuyaBlockH+12);
    for(auto& b:buttons)if(b.x==bx&&b.y==by)b.fn();
    if(sent.size()!=1||sent[0].path!="/api/lights"||
       sent[0].body.indexOf("\"tuya\":\"tuya-sw\"")<0||
       sent[0].body.indexOf("\"code\":\"switch_2\"")<0||
       sent[0].body.indexOf("\"on\":true")<0){
      std::cerr<<"Botao 2 nao enviou o comando Tuya esperado\n";bad++;}
    // Otimista: re-render mostra pretendido pendente sem novo comando.
    render();sent.clear();
    if(!persona::tuyaPendings.empty()&&
       !panelpersona::tuyaStillPending(false,true,true,0)){
      std::cerr<<"pendente Tuya nao ficou registrado\n";bad++;}
  }
  if(scene=="iluminacao-7"){
    if(buttons.size()!=21){std::cerr<<"grade deveria ter 21 botoes (7 blocos x 3), tem "<<buttons.size()<<"\n";bad++;}
    // Interruptor do primeiro bloco (cob acesa): um toque apaga.
    sent.clear();
    panellightgrid::Rect area{24,140,SCREEN_W-48,512};
    panellightgrid::Rect b0=panellightgrid::blockRect(area,0);
    panellightgrid::Rect sw0=panellightgrid::switchRect(b0);
    for(auto& b:buttons)if(b.x==sw0.x&&b.y==sw0.y)b.fn();
    if(!sent.empty()){std::cerr<<"comando saiu antes da coalescencia\n";bad++;}
    mockMillis+=500;lightTick(millis(),{});
    if(sent.size()!=1||sent[0].body.indexOf("\"dev\":\"cob\"")<0||sent[0].body.indexOf("\"on\":false")<0){
      std::cerr<<"interruptor do cob nao enviou o comando esperado\n";bad++;}
    // Luz desconhecida (Quarto, sem leitura): interruptor nao comanda nada.
    panellightgrid::Rect b3=panellightgrid::blockRect(area,3);
    panellightgrid::Rect sw3=panellightgrid::switchRect(b3);
    sent.clear();
    for(auto& b:buttons)if(b.x==sw3.x&&b.y==sw3.y)b.fn();
    mockMillis+=500;lightTick(millis(),{});
    if(!sent.empty()){std::cerr<<"luz desconhecida gerou comando\n";bad++;}
    // Corpo do bloco da Sala abre o detalhe com cores; voltar fecha.
    panellightgrid::Rect b2=panellightgrid::blockRect(area,2);
    for(auto& b:buttons)if(b.x==b2.x&&b.y==b2.y)b.fn();
    if(lightDetailId!="sala"){std::cerr<<"corpo do bloco nao abriu o detalhe\n";bad++;}
    drawLightsSim();
    if(buttons.size()<8){std::cerr<<"detalhe sem controles de brilho/cor\n";bad++;}
    sent.clear();
    for(auto& b:buttons)if(b.w==152&&b.h==50)b.fn();   // Voltar
    if(lightDetailId.length()){std::cerr<<"voltar nao fechou o detalhe\n";bad++;}
    drawLightsSim();
  }
  if(scene=="configuracoes-arte"){
    if(assetUpdate.state!=panelasset::State::WaitingBoot){std::cerr<<"arte nao esta esperando boot\n";bad++;}
    if(buttons.empty()){std::cerr<<"configuracoes sem botoes\n";bad++;}
  }
  if(scene=="configuracoes-diagnostico"){
    if(health.framesDrawn!=120||panelhealth::renderAvgMs(health)==0){
      std::cerr<<"telemetria semeada nao entrou\n";bad++;}
    if(buttons.empty()){std::cerr<<"configuracoes sem botoes\n";bad++;}
  }
  if(scene=="home-offline-selo"){
    char buf[96];paneloffline::label(offlineTracker,millis(),buf,sizeof(buf));
    if(!offlineTracker.offline||std::string(buf)!="Sem conexão com o Pi há 7 min · dados em cache"){
      std::cerr<<"selo offline errado: "<<buf<<"\n";bad++;}
    if(paneloffline::commandsAllowed(offlineTracker,true,netOk,D.gotAt,millis())){
      std::cerr<<"offline liberou comando\n";bad++;}
    if(panellights::knownOf(D.lights[0])){std::cerr<<"luz em cache pareceu conhecida\n";bad++;}
    if(buttons.empty()){std::cerr<<"navegacao sumiu offline\n";bad++;}
  }
  if(scene=="cabecalho-aberto"||scene=="cabecalho-cache"){
    char buf[64];panelidlealert::indicatorLabel(panelidlealert::doorIndicator,buf,sizeof(buf));
    const char* expect=scene=="cabecalho-aberto"?"Portão + 1 janela abertos":"Portão aberto · cache";
    if(std::string(buf)!=expect){std::cerr<<"indicador errado: "<<buf<<"\n";bad++;}
    if(scene=="cabecalho-cache"&&!panelidlealert::doorIndicator.stale){std::cerr<<"cache nao marcado\n";bad++;}
    sent.clear();bool opened=false;
    for(auto& b:buttons)if(b.y==22&&b.h==36){b.fn();opened=true;break;}
    if(!opened||tab!=T_CASA){std::cerr<<"pilula nao abriu Casa\n";bad++;}
    if(!sent.empty()){std::cerr<<"indicador gerou comando (deveria ser so leitura)\n";bad++;}
  }
  if(scene=="home-eventos"||scene=="descanso-eventos"){
    if(!serverAliveNow()||!dataCurrentNow()||dataCacheNow()){
      std::cerr<<"eventos saudaveis deveriam manter online/dado atual\n";bad++;}
    paneloffline::Tracker tr;paneloffline::noteSuccess(tr,D.gotAt);
    if(paneloffline::observe(tr,millis(),true,0,serverAliveNow(),eventsLastOkAt)||tr.offline){
      std::cerr<<"eventos saudaveis declararam offline\n";bad++;}
    if(!panellights::knownOf(D.lights[0])){std::cerr<<"luz conhecida virou desconhecida com eventos saudaveis\n";bad++;}
  }
  if(scene.rfind("descanso",0)==0){
    // Descanso 2.6 novo: sem botoes nem atalhos; qualquer toque acorda.
    if(!buttons.empty()){std::cerr<<"descanso nao deveria registrar botoes\n";bad++;}
    if(!sent.empty()){std::cerr<<"descanso gerou comando\n";bad++;}
  }
  if(scene=="configuracoes"){
    // Seletor do descanso: quatro blocos grandes + Ver descanso, sem o
    // botao antigo de relogio sombreando o toque na faixa inferior.
    int selector=0;for(auto& b:buttons)if(b.y==724&&b.h==60)selector++;
    if(selector!=5){std::cerr<<"seletor do descanso deveria ter 5 blocos, tem "<<selector<<"\n";bad++;}
    for(auto& b:buttons)if(b.x==98+234&&b.y==724)b.fn();  // Descanso: Noite
    if(idleStyleSim!=1){std::cerr<<"seletor nao trocou para Noite\n";bad++;}
    render();
    for(auto& b:buttons)if(b.x==98+4*234&&b.y==724)b.fn();  // Ver descanso
    if(!idleClock){std::cerr<<"Ver descanso nao entrou no descanso\n";bad++;}
  }
  if(scene.rfind("persona-",0)==0&&scene!="persona-descanso"){
    int nav=0;for(auto& b:buttons)if(b.w==216&&b.h==54)nav++;
    if(nav!=12){std::cerr<<"lateral Persona deveria ter 12 destinos, tem "<<nav<<"\n";bad++;}
  }
  if(scene=="persona-toque"){
    // Todo bloco tocavel do Persona carrega a diagonal; lateral 10,
    // cenas/equipamentos/base 14, subareas da luz proporcional (>0).
    int semSkew=0,nav10=0,cenas14=0;
    for(auto& b:buttons){
      if(b.skew<=0)semSkew++;
      if(b.w==216&&b.h==54&&b.skew==10)nav10++;
      if(b.y==104&&b.h==62&&b.skew==14)cenas14++;
    }
    if(semSkew){std::cerr<<"Persona com "<<semSkew<<" botoes sem diagonal\n";bad++;}
    if(nav10!=12||cenas14!=5){std::cerr<<"diagonal lateral/cenas errada: "<<nav10<<"/"<<cenas14<<"\n";bad++;}
  }
  if(scene=="persona-cameras"){
    // Pagina legada emoldurada continua reta; so a lateral inclina.
    int retos=0,inclinados=0;
    for(auto& b:buttons)(b.skew?inclinados:retos)++;
    // A pagina de Cameras nao registra botoes no simulador; o que vale e
    // nenhum botao de conteudo inclinado (legado reto) e a lateral em 10.
    if(inclinados!=12){std::cerr<<"legado Persona deveria ser reto fora a lateral: "<<retos<<"/"<<inclinados<<"\n";bad++;}
  }
  if(scene=="persona-home"){
    sent.clear();
    for(auto& b:buttons)if(b.x==856&&b.y==714)b.fn();
    if(!sent.empty()){std::cerr<<"Persona desligar tudo enviou com um toque\n";bad++;}
    for(auto& b:buttons)if(b.x==856&&b.y==714)b.fn();
    if(sent.size()!=1||sent[0].path!="/api/shutdown/jobs"){std::cerr<<"Persona desligar tudo nao confirmou\n";bad++;}
  }
  if(scene=="persona-intensidade"){
    if(!panelpersona::intensityVisible(persona::intensity,1,millis())){std::cerr<<"intensidade nao visivel\n";bad++;}
    if(panelpersona::fillWidth(459,70)!=321){std::cerr<<"proporcao intensidade errada\n";bad++;}
  }
  if(scene=="persona-offline"){
    sent.clear();
    for(auto& b:buttons)if(b.y==182&&b.h>100)b.fn();
    if(!sent.empty()){std::cerr<<"Persona offline gerou comando\n";bad++;}
  }
  if(scene=="persona-jogos"||scene=="persona-futebol"){
    // Entrada FUTEBOL grande em Jogos e subpágina com voltar, os dois
    // seguindo a diagonal Persona; futebol é somente leitura (nenhum
    // comando sai daqui) e a lateral continua com 12 destinos.
    auto findBtn=[&](int x,int y,int w,int h){
      for(auto& b:buttons)if(b.x==x&&b.y==y&&b.w==w&&b.h==h)return &b;
      return (Button*)nullptr;};
    sent.clear();
    if(scene=="persona-jogos"){
      Button* entry=findBtn(300,542,936,148);
      if(!entry||entry->skew!=14){std::cerr<<"bloco FUTEBOL ausente ou sem diagonal em Jogos\n";bad++;}
      else entry->fn();
      if(!persona::footballOpen){std::cerr<<"bloco FUTEBOL nao abriu a subpagina\n";bad++;}
      render();
    }
    Button* back=findBtn(300,632,300,64);
    if(!back||back->skew!=14){std::cerr<<"voltar do futebol ausente ou sem diagonal\n";bad++;}
    int semSkew=0;for(auto& b:buttons)if(b.skew<=0)semSkew++;
    if(semSkew){std::cerr<<"futebol com "<<semSkew<<" botoes sem diagonal\n";bad++;}
    if(back)back->fn();
    if(persona::footballOpen){std::cerr<<"voltar nao fechou o futebol\n";bad++;}
    render();
    if(!findBtn(300,542,936,148)){std::cerr<<"voltar nao retornou a Jogos\n";bad++;}
    // Sem o bloco football (Pi antigo): entrada e subpágina honestas,
    // navegação e lateral funcionando, sem placar inventado.
    D.football=FootballData();render();
    Button* entry2=findBtn(300,542,936,148);
    if(!entry2){std::cerr<<"sem leitura sumiu a entrada FUTEBOL\n";bad++;}
    else entry2->fn();
    render();
    int nav=0;for(auto& b:buttons)if(b.w==216&&b.h==54)nav++;
    Button* back2=findBtn(300,632,300,64);
    if(nav!=12||!back2||back2->skew!=14){
      std::cerr<<"sem leitura quebrou lateral/voltar: nav="<<nav<<"\n";bad++;}
    if(back2)back2->fn();
    if(persona::footballOpen){std::cerr<<"sem leitura: voltar nao fechou\n";bad++;}
    if(!sent.empty()){std::cerr<<"futebol gerou comando (deveria ser so leitura)\n";bad++;}
  }
  std::cout<<"ok "<<scene<<" botoes="<<buttons.size()<<" erros="<<bad<<" compor="<<g26ComposeMs<<"ms\n";
  return bad?1:0;
}
