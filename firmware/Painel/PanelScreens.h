#pragma once
#include "PanelIdleAlert.h"

static void showIdleClock() {
  confirmKey=""; idleClock=true; lastInteractionAt=millis()-IDLE_CLOCK_MS; dirty=true;
}

static void drawIdleClock() {
  // Repouso: fundo grafite, relógio grande e faixa de estado da casa.
  const uint32_t BG=0x08090Au, TILE=0x1E2022u, BORDER=0x303235u, TEXT=0xF1F2F3u,
                 DIM=0xB8BABEu, SOFT=0x8A8C90u, BLUE=0x76B7FFu, CYAN=0x59C6DBu,
                 GREEN=0x8DDD9Fu, AMBER=0xFFBC73u, VIOLET=0xC3A6EDu, RED=0xFF929Fu;
  cv->fillScreen(BG);
  const long now=nowPi();
  const bool hasTime=now>1700000000;
  time_t value=now; struct tm local={}; localtime_r(&value,&local);
  const char* weekdays[]={"domingo","segunda-feira","terça-feira","quarta-feira","quinta-feira","sexta-feira","sábado"};
  const char* months[]={"janeiro","fevereiro","março","abril","maio","junho","julho","agosto","setembro","outubro","novembro","dezembro"};

  // Cabeçalho discreto: marca à esquerda, saúde do Pi à direita.
  const uint32_t logo[]={0x66C0F4u,0x3D8BFFu,0xB98CFFu,0xFF2D3Du,0xF5B400u};
  for(int i=0;i<5;i++)cv->fillRect(48+i*7,26,7,28,logo[i]);
  text("GameHub",92,24,F_M,TEXT,180,top_left);
  const bool fresh=serverAliveNow();
  cv->fillCircle(1150,40,6,fresh?GREEN:RED);
  text(fresh?"Pi OK":"Pi off",1164,40,F_S,fresh?GREEN:RED,90,middle_left);
  cv->drawFastHLine(0,75,W,BORDER);

  // Bloco esquerdo: data, relógio e convite ao toque.
  const int cx=404;
  String date=hasTime ? String(weekdays[local.tm_wday])+", "+String(local.tm_mday)+" de "+months[local.tm_mon] : "Sincronizando o horário...";
  text(date,cx,140,F_M,DIM,700,top_center);
  text(hasTime?hhmm(now):String("--:--"),cx,196,F_NUM_L,TEXT,700,top_center,3.2f);
  cv->fillRoundRect(cx-60,466,120,4,2,BLUE);
  text("Toque para voltar ao painel",cx,500,F_S,SOFT,700,top_center);
  // Atalhos do descanso: segurar (toque longo) abre direto, só navegando.
  // Toque simples continua só acordando para o painel.
  auto idleChip=[&](const panelidlealert::Rect& r,const String& name){
    cv->fillRoundRect(r.x,r.y,r.w,r.h,10,TILE);
    cv->drawRoundRect(r.x,r.y,r.w,r.h,10,BORDER);
    text("Segure: "+name,r.x+r.w/2,r.y+r.h/2,F_S,DIM,r.w-20,middle_center);
  };
  idleChip(panelidlealert::LIGHTS_CHIP,"Iluminação");
  idleChip(panelidlealert::CAMERAS_CHIP,"Câmeras");

  // Cartão de clima.
  const int wx=800,wy=140,ww=432,wh=440,wcx=wx+ww/2;
  cv->fillRoundRect(wx,wy,ww,wh,18,TILE);
  cv->drawRoundRect(wx,wy,ww,wh,18,BORDER);
  text(D.city.length()?D.city:"Clima da sua cidade",wcx,wy+32,F_M,DIM,ww-56,top_center);
  const bool weatherFresh=D.wOk&&D.wAt&&now-D.wAt<3600;
  if(weatherFresh) {
    weatherIcon(D.wText,wcx,wy+128,local.tm_hour<6||local.tm_hour>=18,TILE);
    bigNum(num(D.wTemp,0),wcx-59,wy+190,F_NUM_L,TEXT,true);
    text(D.wText,wcx,wy+290,F_M,TEXT,ww-56,top_center);
    cv->drawFastHLine(wx+40,wy+340,ww-80,BORDER);
    if(!D.days.empty())text("Mín. "+num(D.days[0].min,0)+"°   Máx. "+num(D.days[0].max,0)+"°",wcx,wy+362,F_S,DIM,ww-56,top_center);
    text("Atualizado "+ago(D.wAt),wcx,wy+398,F_S,SOFT,ww-56,top_center);
  } else {
    text("Clima indisponível",wcx,wy+190,F_M,DIM,ww-56,top_center);
    text("Aguardando atualização do Pi",wcx,wy+232,F_S,SOFT,ww-56,top_center);
  }

  // Faixa de estado: sensores, luzes e consumo.
  const int cy=616, ch=132, cw=290;
  const int cx0[4]={36,342,648,954};
  auto chip=[&](int i,const String& name,const String& val,uint32_t accent){
    const int x=cx0[i];
    cv->fillRoundRect(x,cy,cw,ch,18,TILE);
    cv->drawRoundRect(x,cy,cw,ch,18,BORDER);
    cv->fillRoundRect(x+20,cy+22,4,20,2,accent);
    text(name,x+34,cy+18,F_S,DIM,cw-54,top_left);
    text(val,x+20,cy+56,F_L,accent,cw-40,top_left,1.3f);
  };
  for(int i=0;i<2;i++){
    const Temp* t = i<(int)D.temps.size() ? &D.temps[i] : nullptr;
    String name = t ? t->name : String(i==0?"Cima fora":"Sala de jogos");
    String val = (t && t->online && isfinite(t->temp)) ? num(t->temp,1)+"°" : String("--");
    chip(i,name,val,i==0?AMBER:CYAN);
  }
  int lit=0;
  if(D.cobOk&&D.cobOn)lit++;
  if(D.wsOk&&D.wsOn)lit++;
  if(D.ceilingConfigured&&D.ceilingOk&&D.ceilingOn)lit++;
  chip(2,"Luzes",lit==0?String("Apagadas"):(lit==1?String("1 acesa"):String(lit)+" acesas"),lit?GREEN:DIM);
  const bool wOk=D.plugs.size()>0&&D.plugs[0].online&&isfinite(D.plugs[0].w);
  chip(3,"Consumo",wOk?String((int)roundf(D.plugs[0].w))+" W":String("-- W"),VIOLET);
}

static void drawCameras(bool wide = false) {
  const int center = wide ? 772 : W / 2;
  if (!wide) {
  text("Quadro de câmeras",PAD,TOP_H+6,F_L,C_TEXT);
  text("Atualização automática · 30 segundos",W-PAD,TOP_H+24,F_S,C_DIM,440,middle_right);
  }
  if(!D.cameraConfigured || D.cameraChannels.empty()) {
    text("Cadastre o acesso ao DVR na aba Câmeras do site GameHub.",center,H/2,F_M,C_DIM,wide ? 940 : W-120,middle_center);
    return;
  }
  const int x=center-496,y=wide ? 98 : TOP_H+70;
  if(cameraSprite)cameraSprite->pushSprite(cv,x,y);
  else {cv->fillRoundRect(x,y,992,558,12,C_PANEL);text("Preparando as quatro capturas...",center,y+279,F_M,C_DIM,900,middle_center);}
  String message=cameraMessage.length()?cameraMessage:cameraSnapshotAt?"Quadro das "+hhmm(cameraSnapshotAt)+(cameraPreparing?" · atualizando...":""):"Buscando imagens do DVR...";
  text(message,center,wide ? 700 : H-12,F_S,C_DIM,wide ? 960 : W-80,middle_center);
  if(!cameraPending && (!cameraRequestedPath.length() || millis()-cameraRequestedAt>=cameraWaitMs)) {
    cameraRequestedAt=millis();cameraPending=true;cameraRequestedPath="/api/camera/mosaic.jpg";
    xSemaphoreTake(dataMutex,portMAX_DELAY);imgWanted.push_back(cameraRequestedPath);xSemaphoreGive(dataMutex);
  }
}

static void drawPanelControl() {
  text("Painel · manutenção",PAD,TOP_H+22,F_L,C_TEXT);
  const int gap=20,width=(W-PAD*2-gap)/2,left=PAD,right=PAD+width+gap,top=TOP_H+96;
  card(left,top,width,470);card(right,top,width,470);
  text("Raspberry Pi",left+26,top+24,F_L,C_TEXT,width-52);
  text("Reiniciar o servidor GameHub",left+26,top+92,F_M,C_DIM,width-52);
  text("O painel se reconecta quando o Pi voltar.",left+26,top+144,F_S,C_DIM,width-52);
  bool ready=dataCurrentNow() && D.piRebootReady && !commandBusy;
  bool asking=confirmKey=="pi-reboot" && millis()-confirmAt<5000;String token=D.piToken;
  drawButton(left+26,top+220,width-52,80,asking?"Confirmar reinício do Pi?":"Reiniciar Pi",asking?C_ALERT:C_ACCENT,ready?C_TEXT:C_FAINT,[token,ready](){
    if(ready && confirmed("pi-reboot"))sendCommand("/api/system/reboot","{\"confirmed\":true,\"token\":"+jsonStr(token)+"}");
  },F_M);
  text(D.piRebootPending?"Reinício solicitado...":D.piError,left+26,top+332,F_S,C_DIM,width-52);
  // Resumo de diagnóstico (telemetria de saúde): só leitura, sem botão novo
  // e sem mudar as áreas de toque existentes. Some antes do primeiro quadro
  // (simulador/Configurações sem Pi continuam como antes).
  if (health.framesDrawn > 0) {
    char up[32];
    panelhealth::formatUptime(panelhealth::uptimeSeconds(health), up, sizeof(up));
    text(String("Diagnóstico · ligado há ") + up + " · boots " + String(bootCount),
         left+26, top+364, F_S, C_TEXT, width-52);
    text("Render médio " + String(panelhealth::renderAvgMs(health)) + " ms · máx. " +
         String(panelhealth::renderMaxWindowMs(health)) + " ms",
         left+26, top+392, F_S, C_DIM, width-52);
    text(String(health.framesDrawn) + " quadros (" + String(health.framesSkipped) +
         " pulados) · toques " + String(health.touches) +
         " (" + String(health.touchesMiss) + " sem botão)",
         left+26, top+420, F_S, C_DIM, width-52);
    text("Quedas de Wi-Fi " + String(health.wifiDrops) +
         " · falhas ao Pi " + String(panelFetchFailCount),
         left+26, top+448, F_S, C_DIM, width-52);
  }
  text("Atualização da Guition",right+26,top+24,F_L,C_TEXT,width-52);
  if(panelOta.uploading) {
    text("Instalando firmware...",right+26,top+115,F_M,C_TEXT,width-52);
    text(String(panelOta.progress)+"%",right+width/2,top+245,F_NUM_L,C_ACCENT,0,middle_center);
  } else if(panelOta.active()) {
    text("Código para autorizar o envio",right+26,top+92,F_S,C_DIM,width-52);
    text(panelOta.code(),right+width/2,top+185,F_NUM_L,C_TEXT,0,middle_center);
    text("http://"+WiFi.localIP().toString()+"/ota",right+26,top+258,F_M,C_ACCENT,width-52);
    text("Expira em "+String(panelOta.secondsLeft())+" segundos",right+26,top+308,F_S,C_DIM,width-52);
    drawButton(right+26,top+350,width-52,52,"Fechar atualização OTA",C_PANEL2,C_TEXT,[](){panelOta.close();dirty=true;},F_S);
  } else {
    text("Instale o próximo .bin pela rede Wi-Fi.",right+26,top+100,F_M,C_DIM,width-52);
    text("Ative aqui e abra o endereço no navegador.",right+26,top+156,F_S,C_DIM,width-52);
    drawButton(right+26,top+220,width-52,80,"Ativar atualização OTA",C_ACCENT,C_TEXT,[](){
      if(commandBusy)toast("Aguarde a operação atual terminar.");else{panelOta.enable();dirty=true;}
    },F_M);
  }
  // Arte do microSD pela rede, em duas fases: baixa e valida agora, aplica
  // no cartão só no próximo boot, antes do Wi-Fi. Dois toques para disparar
  // e dois para reiniciar; nenhuma rota HTTP dispara isto.
  if(!panelOta.active() && !panelOta.uploading) {
    using namespace panelasset;
    text("Arte do cartão (2.6)",right+26,top+322,F_M,C_TEXT,width-52);
    String status = assetUpdate.message[0] ? String(assetUpdate.message)
                    : "Baixa do Pi e aplica ao reiniciar.";
    if(busy(assetUpdate)) status += " " + String(progressPct(assetUpdate)) + "%";
    text(status,right+26,top+356,F_S,C_DIM,width-52);
    if(assetUpdate.state == State::WaitingBoot) {
      bool asking=confirmKey=="art-apply" && millis()-confirmAt<5000;
      drawButton(right+26,top+392,width-52,56,asking?"Confirmar reinício?":"Reiniciar para aplicar a arte",
        asking?C_ALERT:C_ACCENT,C_TEXT,[](){if(confirmed("art-apply"))restartForAssetApply();},F_S);
    } else if(busy(assetUpdate)) {
      drawButton(right+26,top+392,width-52,56,"Atualizando a arte…",C_PANEL2,C_FAINT,[](){},F_S);
    } else {
      bool asking=confirmKey=="art-update" && millis()-confirmAt<5000;
      drawButton(right+26,top+392,width-52,56,asking?"Confirmar download da arte?":"Atualizar arte do cartão",
        asking?C_ALERT:C_PANEL2,C_TEXT,[](){if(confirmed("art-update"))requestAssetUpdate();},F_S);
    }
  }
  drawButton(PAD,H-76,W-PAD*2,52,"Ver relógio com clima · entra sozinho após 15 min sem toque",C_PANEL2,C_TEXT,[](){showIdleClock();},F_S);
}
