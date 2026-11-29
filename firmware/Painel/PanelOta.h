#pragma once
#include <Update.h>
#include <WebServer.h>
#include <esp_app_format.h>
#include <esp_ota_ops.h>

// A janela abre somente pelo painel ou pelo cabo USB; nunca por uma rota HTTP.
class PanelOta {
public:
  static constexpr uint32_t WINDOW_MS = 5UL * 60UL * 1000UL;
  bool uploading = false;
  int progress = 0;
  bool active() const { return enabled && (uint32_t)(millis()-openedAt) < WINDOW_MS; }
  int secondsLeft() const { return active() ? (WINDOW_MS-(millis()-openedAt)+999)/1000 : 0; }
  String code() const { return active() ? pin : String(); }
  void close() { if(!uploading) { enabled=false; pin=""; } }
  void enable() {
    char value[7]; snprintf(value,sizeof(value),"%06lu",(unsigned long)(esp_random()%1000000UL));
    pin=value; enabled=true; openedAt=millis(); failures=0; progress=0;
  }
  bool tick() {
    if(rebootAt && (int32_t)(millis()-rebootAt)>=0) ESP.restart();
    if(enabled && !active() && !uploading) { enabled=false; pin=""; return true; }
    return false;
  }
  void setup(WebServer& web, std::function<bool()> allowed, std::function<void()> redraw) {
    const char* headers[]={"X-GameHub-OTA","X-GameHub-Size","X-GameHub-MD5"};
    web.collectHeaders(headers,3);
    web.on("/api/ota",HTTP_GET,[this,&web](){
      const esp_partition_t* running=esp_ota_get_running_partition();
      web.sendHeader("Cache-Control","no-store");
      web.send(200,"application/json",String("{\"active\":")+(active()?"true":"false")+",\"partition\":\""+(running?running->label:"")+"\"}");
    });
    web.on("/ota",HTTP_GET,[&web](){
      web.sendHeader("Cache-Control","no-store");
      web.send(200,"text/html; charset=utf-8",R"OTA(<!doctype html><meta charset=utf-8><meta name=viewport content="width=device-width,initial-scale=1">
<title>Atualizar Guition</title><style>body{font:17px system-ui;background:#0c1020;color:#eceff4;max-width:550px;margin:auto;padding:24px}label{display:block;margin-top:20px}input,button{box-sizing:border-box;width:100%;padding:14px;margin-top:8px;background:#222a40;color:white;border:1px solid #45506b;border-radius:10px;font:inherit}button{background:#3b82f6}progress{width:100%;margin-top:24px}</style>
<h1>Atualizar a Guition</h1><p>Na Guition, abra Painel e toque em Ativar atualização OTA. Digite o código exibido e selecione o arquivo Painel.ino.bin.</p>
<form id=f><label>Código da Guition<input id=code type=password inputmode=numeric pattern="[0-9]{6}" maxlength=6 required autocomplete=off></label><label>Firmware da Guition (.bin)<input id=file type=file accept=.bin required></label><button id=send>Instalar atualização</button></form><progress id=bar max=100 value=0></progress><p id=msg role=status></p>
<script>f.onsubmit=e=>{e.preventDefault();const firmware=file.files[0];if(!firmware||firmware.size<256||firmware.size>3145728){msg.textContent='Selecione o firmware .bin de até 3 MiB.';return;}send.disabled=true;msg.textContent='Enviando firmware...';const xhr=new XMLHttpRequest();xhr.open('POST','/update');xhr.setRequestHeader('X-GameHub-OTA',code.value);xhr.setRequestHeader('X-GameHub-Size',String(firmware.size));xhr.upload.onprogress=e=>{if(e.lengthComputable)bar.value=e.loaded/e.total*100;};xhr.onload=()=>{let r;try{r=JSON.parse(xhr.responseText);}catch(e){r={ok:false,message:'Resposta indisponível. Confira o painel.'};}msg.textContent=r.message;send.disabled=r.ok;code.value='';};xhr.onerror=()=>{msg.textContent='Conexão interrompida. Confira o painel antes de tentar novamente.';send.disabled=false;};const body=new FormData();body.append('firmware',firmware);xhr.send(body);};</script>)OTA");
    });
    web.on("/update",HTTP_POST,[this,&web,redraw](){
      const bool ok = accepted && started && received && Update.end(false);
      if(!ok && started) Update.abort();
      web.sendHeader("Cache-Control","no-store"); web.sendHeader("Connection","close");
      web.send(ok?200:httpError,"application/json; charset=utf-8",ok ? "{\"ok\":true,\"message\":\"Firmware instalado. A Guition vai reiniciar.\"}" : "{\"ok\":false,\"message\":\""+error+"\"}");
      uploading=false;
      if(ok) { enabled=false; pin=""; rebootAt=millis()+1200; }
      seenFile=false; started=false; accepted=false; received=false;
      redraw();
    },[this,&web,allowed,redraw](){
      HTTPUpload& file=web.upload();
      if(file.status==UPLOAD_FILE_START) {
        if(seenFile) { if(started)Update.abort(); accepted=false; received=false; error="Envie apenas um firmware por atualização."; httpError=400; return; }
        seenFile=true;
        accepted=false; started=false; received=false; written=0; progress=0;
        error="Ative a atualização no painel e confira o código."; httpError=403;
        if(!active() || web.header("X-GameHub-OTA")!=pin) {
          if(++failures>=5) { enabled=false; pin=""; }
          return;
        }
        if(!allowed()) { error="Aguarde a operação atual terminar."; httpError=409; return; }
        expected=web.header("X-GameHub-Size").toInt();
        const esp_partition_t* next=esp_ota_get_next_update_partition(nullptr);
        if(!next || expected<256 || expected>next->size) { error="O arquivo não cabe na partição de atualização."; httpError=413; return; }
        accepted=true; uploading=true; error="Arquivo inválido ou envio incompleto."; httpError=400;
        redraw();
      } else if(file.status==UPLOAD_FILE_WRITE && accepted) {
        if(!started) {
          esp_image_header_t header;
          if(file.currentSize<sizeof(header)) { accepted=false; return; }
          memcpy(&header,file.buf,sizeof(header));
          if(header.magic!=ESP_IMAGE_HEADER_MAGIC || header.chip_id!=ESP_CHIP_ID_ESP32P4) { accepted=false; return; }
          if(!Update.begin(expected,U_FLASH)) { accepted=false; return; }
          String md5=web.header("X-GameHub-MD5");
          if(md5.length() && !Update.setMD5(md5.c_str())) { Update.abort(); accepted=false; return; }
          started=true;
        }
        if(written+file.currentSize>expected || Update.write(file.buf,file.currentSize)!=file.currentSize) {
          Update.abort(); accepted=false; return;
        }
        written+=file.currentSize;
        int value=(written*100)/expected;
        if(value/10!=progress/10) { progress=value; redraw(); }
      } else if(file.status==UPLOAD_FILE_END) {
        received=accepted && started && written==expected;
        if(!received && started) Update.abort();
        progress=received?100:0; redraw();
      } else if(file.status==UPLOAD_FILE_ABORTED) {
        if(started)Update.abort(); accepted=false; uploading=false; received=false; seenFile=false;
        error="Envio interrompido. A versão anterior permanece instalada."; redraw();
      }
    });
  }
private:
  bool enabled=false, accepted=false, started=false, received=false, seenFile=false;
  String pin, error="Envie o firmware pelo formulário de atualização.";
  uint32_t openedAt=0,rebootAt=0;
  size_t expected=0,written=0;
  int failures=0,httpError=400;
};
