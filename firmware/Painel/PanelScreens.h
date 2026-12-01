#pragma once

static void showIdleClock() {
  confirmKey=""; idleClock=true; lastInteractionAt=millis()-IDLE_CLOCK_MS; dirty=true;
}

static void drawIdleClock() {
  cv->fillScreen(0x080D19u);
  const long now=nowPi();
  const bool hasTime=now>1700000000;
  time_t value=now; struct tm local={}; localtime_r(&value,&local);
  const char* weekdays[]={"domingo","segunda-feira","terça-feira","quarta-feira","quinta-feira","sexta-feira","sábado"};
  const char* months[]={"janeiro","fevereiro","março","abril","maio","junho","julho","agosto","setembro","outubro","novembro","dezembro"};
  text("GameHub",70,66,F_M,C_DIM);
  String date=hasTime ? String(weekdays[local.tm_wday])+", "+String(local.tm_mday)+" de "+months[local.tm_mon] : "Sincronizando o horário...";
  text(date,70,145,F_L,C_TEXT,730);
  text(hasTime ? hhmm(now) : "--:--",425,400,F_NUM_L,0xEDF4FFu,720,middle_center,2.8f);
  text("Toque para voltar ao painel",W/2,H-58,F_M,C_DIM,0,middle_center);
  card(835,175,375,430);
  const bool weatherFresh=D.wOk && D.wAt && now-D.wAt<3600;
  text(D.city.length()?D.city:"Clima da sua cidade",1022,208,F_M,C_DIM,325,top_center);
  if(weatherFresh) {
    weatherIcon(D.wText,1022,320,local.tm_hour<6 || local.tm_hour>=18);
    bigNum(num(D.wTemp,0),950,385,F_NUM_L,C_TEXT,true);
    text(D.wText,1022,490,F_M,C_TEXT,325,top_center);
    if(!D.days.empty())text(num(D.days[0].min,0)+"° / "+num(D.days[0].max,0)+"°",1022,545,F_S,C_DIM,325,top_center);
  } else {
    text("Clima indisponível",1022,370,F_M,C_DIM,325,middle_center);
    text("Aguardando atualização do Pi",1022,425,F_S,C_DIM,325,top_center);
  }
}

static void drawCameras() {
  text("Quadro de câmeras",PAD,TOP_H+6,F_L,C_TEXT);
  text("Atualização automática · 30 segundos",W-PAD,TOP_H+24,F_S,C_DIM,440,middle_right);
  if(!D.cameraConfigured || D.cameraChannels.empty()) {
    text("Cadastre o acesso ao DVR na aba Câmeras do site GameHub.",W/2,H/2,F_M,C_DIM,W-120,middle_center);
    return;
  }
  const int x=(W-992)/2,y=TOP_H+70;
  if(cameraSprite)cameraSprite->pushSprite(cv,x,y);
  else {cv->fillRoundRect(x,y,992,558,12,C_PANEL);text("Preparando as quatro capturas...",W/2,y+279,F_M,C_DIM,900,middle_center);}
  String message=cameraMessage.length()?cameraMessage:cameraSnapshotAt?"Quadro das "+hhmm(cameraSnapshotAt)+(cameraPreparing?" · atualizando...":""):"Buscando imagens do DVR...";
  text(message,W/2,H-12,F_S,C_DIM,W-80,middle_center);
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
  bool ready=netOk && millis()-D.gotAt<15000 && D.piRebootReady && !commandBusy;
  bool asking=confirmKey=="pi-reboot" && millis()-confirmAt<5000;String token=D.piToken;
  drawButton(left+26,top+220,width-52,80,asking?"Confirmar reinício do Pi?":"Reiniciar Pi",asking?C_ALERT:C_ACCENT,ready?C_TEXT:C_FAINT,[token,ready](){
    if(ready && confirmed("pi-reboot"))sendCommand("/api/system/reboot","{\"confirmed\":true,\"token\":"+jsonStr(token)+"}");
  },F_M);
  text(D.piRebootPending?"Reinício solicitado...":D.piError,left+26,top+332,F_S,C_DIM,width-52);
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
  drawButton(PAD,H-76,W-PAD*2,52,"Ver relógio com clima · entra sozinho após 15 min sem toque",C_PANEL2,C_TEXT,[](){showIdleClock();},F_S);
}
