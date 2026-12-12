// Prévia 1280x800 do candidato 2.5 executando o código real de PanelHomeV2.h
// sobre um framebuffer RGB565 no host. Não é captura física: prova geometria,
// textos, máscaras alfa e cores do código compilado. Sem rede, SPI ou hardware.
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
  String(int x):s(std::to_string(x)){} String(unsigned int x):s(std::to_string(x)){}
  String(long x):s(std::to_string(x)){} String(unsigned long x):s(std::to_string(x)){}
  size_t length()const{return s.size();} const char* c_str()const{return s.c_str();}
  void remove(size_t i){if(i<s.size())s.erase(i);}
  void toLowerCase(){for(char &x:s)x=std::tolower(static_cast<unsigned char>(x));}
  void trim(){auto a=s.find_first_not_of(" \t\r\n");if(a==std::string::npos){s.clear();return;}s=s.substr(a,s.find_last_not_of(" \t\r\n")-a+1);}
  int indexOf(const char* x)const{auto a=s.find(x);return a==std::string::npos?-1:(int)a;}
  String substring(size_t a)const{return a>=s.size()?String():String(s.substr(a));}
  String substring(size_t a,size_t b)const{return a>=s.size()?String():String(s.substr(a,b==std::string::npos?std::string::npos:b-a));}
  bool startsWith(const char* x)const{return s.rfind(x,0)==0;}
  void replace(const char* a,const char* b){size_t i=0;while((i=s.find(a,i))!=std::string::npos){s.replace(i,std::string(a).size(),b);i+=std::string(b).size();}}
  friend String operator+(String a,const String& b){a.s+=b.s;return a;}
  String& operator+=(const char* b){s+=b;return *this;}
  String& operator+=(const String& b){s+=b.s;return *this;}
  friend bool operator<(const String& a,const String& b){return a.s<b.s;}
  friend bool operator==(const String& a,const String& b){return a.s==b.s;}
  friend bool operator!=(const String& a,const String& b){return !(a==b);}
  friend std::ostream& operator<<(std::ostream& o,const String& a){return o<<a.s;}
};
struct LGFX_Sprite {};
// Shim de leitura de flash: no host os arrays já estão na memória.
#define pgm_read_byte(a)  (*(const uint8_t*)(a))
#define pgm_read_word(a)  (*(const uint16_t*)(a))
#define pgm_read_dword(a) (*(const uint32_t*)(a))
#include "ModelForHost.h"
enum textdatum_t { top_left,top_right,top_center,middle_left,middle_right,middle_center,
                   bottom_left,bottom_right,bottom_center };
namespace lgfx{struct IFont{};}
namespace fonts{lgfx::IFont a,b,c,n;}
#define F_S (&fonts::a)
#define F_M (&fonts::b)
#define F_L (&fonts::c)
#define F_NUM_L (&fonts::n)

static const int W=1280,H=800;
static uint16_t fb[W*H];

struct Canvas {
  float scale=1,high=1;int font=72;uint32_t color=0;int datum=0;
  void setFont(const lgfx::IFont* f){font=f==F_S?20:f==F_M?28:f==F_L?40:72;}
  void setTextSize(float s){scale=high=s;} void setTextSize(float x,float y){scale=x;high=y;}
  void setTextColor(uint32_t c){color=c;} void setTextDatum(textdatum_t d){datum=d;}
  void drawString(const String&,int,int){}
  int textWidth(const String& s){return (int)(s.length()*8*scale);}
  static inline uint16_t sw(uint16_t v){return (uint16_t)((v>>8)|(v<<8));}
  static inline void put(int x,int y,uint16_t c){if(x>=0&&x<W&&y>=0&&y<H)fb[y*W+x]=sw(c);}
  bool swapBytes=true;
  bool getSwapBytes()const{return swapBytes;}
  void setSwapBytes(bool v){swapBytes=v;}
  static inline uint16_t to565(uint32_t c){
    return (uint16_t)((((c>>16)&0xF8)<<8)|(((c>>8)&0xFC)<<3)|((c&0xF8)>>3));
  }
  void fillScreen(uint32_t c){uint16_t v=to565(c);for(int i=0;i<W*H;i++)fb[i]=v;}
  void fillRect(int x,int y,int w,int h,uint32_t c){
    uint16_t v=to565(c);int x0=max(0,x),y0=max(0,y),x1=min(W,x+w),y1=min(H,y+h);
    for(int py=y0;py<y1;py++)for(int px=x0;px<x1;px++)fb[py*W+px]=v;
  }
  void drawFastHLine(int x,int y,int w,uint32_t c){fillRect(x,y,w,1,c);}
  void drawFastVLine(int x,int y,int h,uint32_t c){fillRect(x,y,1,h,c);}
  void fillCircle(int cx,int cy,int r,uint32_t c){
    uint16_t v=to565(c);int r2=r*r;
    for(int dy=-r;dy<=r;dy++)for(int dx=-r;dx<=r;dx++)if(dx*dx+dy*dy<=r2)put(cx+dx,cy+dy,v);
  }
  void drawCircle(int cx,int cy,int r,uint32_t c){
    uint16_t v=to565(c);float ro=r+0.5f,ri=r-0.5f;
    for(int dy=-r-1;dy<=r+1;dy++)for(int dx=-r-1;dx<=r+1;dx++){
      float d=std::sqrt((float)(dx*dx+dy*dy));
      if(d<=ro&&d>=ri)put(cx+dx,cy+dy,v);
    }
  }
  void fillRoundRect(int x,int y,int w,int h,int r,uint32_t c){
    if(w<=0||h<=0)return;
    r=max(0,min(r,min(w,h)/2));uint16_t v=to565(c);
    for(int py=0;py<h;py++){
      int inset=0;
      if(py<r){float dy=r-py-0.5f;inset=r-(int)std::sqrt(max(0.0f,(float)(r*r)-dy*dy));}
      else if(py>=h-r){float dy=py-(h-r)+0.5f;inset=r-(int)std::sqrt(max(0.0f,(float)(r*r)-dy*dy));}
      for(int px=inset;px<w-inset;px++)put(x+px,y+py,v);
    }
  }
  void drawRoundRect(int x,int y,int w,int h,int r,uint32_t c){
    if(w<=0||h<=0)return;
    r=max(0,min(r,min(w,h)/2));uint16_t v=to565(c);
    for(int py=0;py<h;py++)for(int px=0;px<w;px++){
      bool edge=false;
      if(px==0||px==w-1||py==0||py==h-1)edge=true;
      else {
        int cx=-1,cy=-1;
        if(px<r&&py<r){cx=r;cy=r;}
        else if(px>=w-r&&py<r){cx=w-r-1;cy=r;}
        else if(px<r&&py>=h-r){cx=r;cy=h-r-1;}
        else if(px>=w-r&&py>=h-r){cx=w-r-1;cy=h-r-1;}
        if(cx>=0){float d=std::sqrt((float)((px-cx)*(px-cx)+(py-cy)*(py-cy)));edge=d>=r-1.0f&&d<=r+0.2f;}
      }
      if(edge)put(x+px,y+py,v);
    }
  }
  void drawWideLine(int x,int y,int X,int Y,int w,uint32_t c){
    uint16_t v=to565(c);float hw=max(0.5f,w/2.0f);
    int x0=max(0,min(x,X)-(int)hw-1),x1=min(W-1,max(x,X)+(int)hw+1);
    int y0=max(0,min(y,Y)-(int)hw-1),y1=min(H-1,max(y,Y)+(int)hw+1);
    float dx=(float)(X-x),dy=(float)(Y-y);float len2=dx*dx+dy*dy;
    for(int py=y0;py<=y1;py++)for(int px=x0;px<=x1;px++){
      float t=len2>0?((px-x)*dx+(py-y)*dy)/len2:0;t=max(0.0f,min(1.0f,t));
      float ex=x+t*dx-px,ey=y+t*dy-py;
      if(ex*ex+ey*ey<=hw*hw)put(px,py,v);
    }
  }
  void fillTriangle(int x,int y,int X,int Y,int z,int Z,uint32_t c){
    uint16_t v=to565(c);
    int x0=max(0,min(x,min(X,z))),x1=min(W-1,max(x,max(X,z)));
    int y0=max(0,min(y,min(Y,Z))),y1=min(H-1,max(y,max(Y,Z)));
    auto sign=[](int ax,int ay,int bx,int by,int cx,int cy){return (ax-cx)*(by-cy)-(bx-cx)*(ay-cy);};
    for(int py=y0;py<=y1;py++)for(int px=x0;px<=x1;px++){
      int d1=sign(px,py,x,Y,X,Y),d2=sign(px,py,X,Y,z,Z),d3=sign(px,py,z,Z,x,y);
      bool neg=(d1<0)||(d2<0)||(d3<0),pos=(d1>0)||(d2>0)||(d3>0);
      if(!(neg&&pos))put(px,py,v);
    }
  }
  void pushImage(int x,int y,int w,int h,const uint16_t* data){
    for(int py=0;py<h;py++)for(int px=0;px<w;px++){
      uint16_t v=data[py*w+px];
      if(swapBytes) v=sw(v);
      int X=x+px,Y=y+py;
      if(X>=0&&X<W&&Y>=0&&Y<H) fb[Y*W+X]=v;
    }
  }
};
Canvas frame,*cv=&frame;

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

static void writeBmp(const char* path){
  const int rowBytes=(W*3+3)&~3;
  const int dataSize=rowBytes*H,fileSize=54+dataSize;
  unsigned char head[54]={0};
  head[0]='B';head[1]='M';
  auto put32=[&](int off,uint32_t v){head[off]=v&255;head[off+1]=(v>>8)&255;head[off+2]=(v>>16)&255;head[off+3]=(v>>24)&255;};
  put32(2,fileSize);put32(10,54);put32(14,40);put32(18,W);put32(22,H);
  head[26]=1;head[28]=24;put32(34,dataSize);put32(38,2835);put32(42,2835);
  FILE* f=fopen(path,"wb");if(!f){std::cerr<<"falha ao abrir "<<path<<"\n";return;}
  fwrite(head,1,54,f);
  std::vector<unsigned char> row(rowBytes,0);
  for(int y=H-1;y>=0;y--){
    for(int x=0;x<W;x++){
      uint16_t v=Canvas::sw(fb[y*W+x]);
      unsigned r=((v>>11)&31)*255/31,g=((v>>5)&63)*255/63,b=(v&31)*255/31;
      row[x*3]=b;row[x*3+1]=g;row[x*3+2]=r;
    }
    fwrite(row.data(),1,rowBytes,f);
  }
  fclose(f);
}

static void checkGeometry(){
  for(size_t i=0;i<buttons.size();i++){
    auto& a=buttons[i];
    if(!(a.w>0&&a.h>0&&a.x>=0&&a.y>=0&&a.x+a.w<=W&&a.y+a.h<=H)){
      std::cerr<<"botao fora da tela: "<<a.x<<","<<a.y<<","<<a.w<<","<<a.h<<"\n";assert(false);
    }
    for(size_t j=i+1;j<buttons.size();j++){
      auto& b=buttons[j];
      bool overlap=a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h;
      if(overlap){
        std::cerr<<"hitboxes sobrepostas: "<<a.x<<","<<a.y<<","<<a.w<<","<<a.h
                 <<" x "<<b.x<<","<<b.y<<","<<b.w<<","<<b.h<<"\n";assert(false);
      }
    }
  }
}

int main(int argc,char** argv){
  const char* out=argc>1?argv[1]:"preview-2.5.bmp";
  D.ok=true;D.homeFresh=true;D.motionOnline=true;D.tvPowerKnown=true;D.gotAt=millis();
  D.temps={{"Sala de jogos",true,25.6f,21,27,58,0,0,"eb3b16681c19b099a9jtzm"},{"Cima Fora",true,27.4f,19,30,62,0,0,"eb606b8989e5d3ddc2oe3u"}};
  D.wOk=true;D.wAt=nowPi()-60;D.wTemp=26;D.wText="Quase limpo";D.days.push_back({"2026-11-30","Quase limpo",30,19,10});
  D.plugs={{"PC",true,true,182,2.08},{"TV",true,true,74,.44},{"Consoles",true,true,12,.12}};
  D.energyTodayHasData=true;D.energyToday=2.64;D.tarifa=1.15;
  D.charts.ok=true;D.charts.at=millis();
  auto mk=[&](long from,long to,float base,float amp){
    ChartSeries s;s.from=from;s.to=to;
    for(long t=from;t<=to;t+=1800){float v=base+amp*std::sin((float)(t-from)/9000.0f);s.points.push_back({t,v,true});}
    return s;
  };
  const long t1=nowPi()-86400;
  D.charts.temps.push_back({"eb606b8989e5d3ddc2oe3u",mk(t1,nowPi(),27.0f,1.4f)});
  D.charts.temps.push_back({"eb3b16681c19b099a9jtzm",mk(t1,nowPi(),25.2f,1.1f)});
  D.charts.energy=mk(t1,nowPi(),210.0f,95.0f);
  D.doors={{"Janela 1",true,false,false,0,0},{"Janela 2",true,false,false,0,0},{"Janela 3",true,true,false,0,0},{"Portão",true,false,true,0,0}};
  D.hasMotion=true;D.motionName="Escada";D.lastSeen=nowPi()-240;
  D.cobOk=D.cobOn=D.wsOk=D.wsOn=D.ceilingConfigured=D.ceilingOk=true;D.cobBri=65;D.wsBri=40;D.ceilingBri=0;D.ceilingOn=false;
  D.pcOnline=D.pcMetricsFresh=true;D.pcMetricsAt=nowPi()-5;D.cpuTemp=48;D.gpuTemp=55;
  D.tvConnected=D.tvOn=true;D.tvActiveInput="HDMI 1";
  D.consoleApi=true;Console ps,xbox;ps.id="ps5";ps.power="standby";ps.at=nowPi()-5;xbox.id="xbox";xbox.power="off";xbox.at=ps.at;D.consoles={ps,xbox};
  D.shutdownApi=D.shutdownCanStart=true;
  buttons.clear();labels.clear();
  cv->fillScreen(G2_BG);drawTopV2();drawHomeV2();
  checkGeometry();
  writeBmp(out);
  std::cout<<"ok "<<out<<" botoes="<<buttons.size()<<"\n";
  buttons.clear();labels.clear();
  drawIdleClock();
  String clockOut(out); clockOut.replace(".bmp","-clock.bmp");
  writeBmp(clockOut.c_str());
  std::cout<<"ok "<<clockOut.c_str()<<"\n";
  return 0;
}
