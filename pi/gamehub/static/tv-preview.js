"use strict";
const el = id => document.getElementById(id);
const titles = {ps5:"Jogar PS5", xbox:"Jogar Xbox", lights:"Iluminação", cameras:"Câmeras"};
let view="", readBusy=false, sending=false, freshAt=0, jobId="", cameraTimer=0, cameraRequest=null, mosaicUrl="";
let artwork="", groups=[], armed="", armedTimer=0;
const messages={};
const formatTime = (date) => date.toLocaleTimeString("pt-BR",{hour:"2-digit",minute:"2-digit"});
function clock(){ el("clock").textContent=formatTime(new Date()); }
function tell(where,text){messages[where]=text;if(view===where) el("message").textContent=text;}
async function api(path, options={}) {
  const controller=new AbortController(), timer=setTimeout(()=>controller.abort(),15000);
  try {
    const response=await fetch(path,{cache:"no-store",...options,signal:controller.signal});
    const result=await response.json();
    if (!response.ok || result.ok===false) throw Error(result.message||"O GameHub recusou o pedido.");
    return result;
  } finally { clearTimeout(timer); }
}
const post=(path,data)=>api(path,{method:"POST",headers:{"Content-Type":"application/json"},body:JSON.stringify(data)});
function paintCover(src) {
  if(artwork===src)return;
  artwork=src;
  const img=el("cover");
  img.hidden=true;
  document.documentElement.style.removeProperty("--accent");
  if(!src){img.removeAttribute("src");return;}
  img.onload=()=>{
    img.hidden=false;
    const canvas=document.createElement("canvas");canvas.width=canvas.height=1;
    const ctx=canvas.getContext("2d");ctx.drawImage(img,0,0,1,1);
    const [r,g,b]=ctx.getImageData(0,0,1,1).data;
    document.documentElement.style.setProperty("--accent", "rgb("+[r,g,b].join(",")+")");
  };
  img.src="/img?w=960&u="+encodeURIComponent(src);
}
function temperature(value){return typeof value==="number"?Math.round(value)+" °C":"—";}
async function poll(){
  if(readBusy || document.hidden)return;
  readBusy=true;
  try {
    const s=await api("/api/state");
    const profile=Object.entries(s.profiles||{}).find(([,p])=>p.ok && p.now_playing);
    const recent=(s.games||[])[0]||{};
    const game=profile?{title:profile[1].now_playing,platform:profile[0],img:profile[1].now_img}:recent;
    el("game-label").textContent=profile?"Jogando agora":game.title?"Último jogo":"Jogos";
    el("title").textContent=game.title||"Sua sala de jogos";
    el("platform").textContent=s.names?.[game.platform]||game.platform||"";
    paintCover(game.img||"");
    const weather=s.weather||{};
    el("city").textContent=weather.city||"Clima";
    el("outside").textContent=temperature(weather.ok?weather.now?.temp:null);
    el("weather").textContent=weather.ok?weather.now?.text||"":"Sem leitura do clima";
    const room=(s.home||[]).find(x=>x.kind==="temp" && /sala.*jog/i.test(x.name));
    el("room").textContent=temperature(room?.online?room.temp:null);
    groups=s.shutdown?.groups||[];
    freshAt=Date.now(); el("connection").textContent="";
    const job=s.shutdown?.job;
    if(jobId && job?.job_id===jobId){
      tell(jobView,job.message||"Cena em andamento.");
      if(job.done)jobId="";
    } else if(jobId && job?.job_id && job.job_id!==jobId){
      tell(jobView,"Outra cena foi iniciada. Confira o resultado no GameHub."); jobId="";
    }
  } catch {el("connection").textContent="Sem conexão com o Pi. Aguardando nova leitura.";}
  finally{readBusy=false;}
}
let jobView="";
function resetArm(){
  clearTimeout(armedTimer);armed="";
  document.querySelector('[data-intent="on"]').textContent="Ligar cena";
  document.querySelector('[data-intent="off"]').textContent="Encerrar cena";
}
async function scene(button){
  if(sending||jobId)return;
  const intent=button.dataset.intent, where=view, id="jogar-"+where;
  const group=groups.find(x=>x.id===id);
  if(Date.now()-freshAt>35000 || !group?.[intent==="on"?"can_on":"can_start"]){tell(where,"Cena indisponível agora. Aguarde o Pi.");return;}
  if(armed!==intent){
    resetArm();armed=intent;button.textContent="Confirmar?";
    armedTimer=setTimeout(resetArm,5000);return;
  }
  resetArm();sending=true;tell(where,"Enviando pedido…");
  try{
    const r=await post("/api/shutdown/jobs",{scene:id,intent,confirmed:true});
    jobId=r.job_id;jobView=where;tell(where,r.message||"Cena em andamento.");poll();
  }catch(e){tell(where,e.message||"Resultado sem confirmação.");}
  finally{sending=false;}
}
function stopCamera(){
  clearTimeout(cameraTimer);
  if(cameraRequest)cameraRequest.abort();
  cameraRequest=null;
}
async function camera(){
  stopCamera();if(view!=="cameras"||document.hidden)return;
  const controller=new AbortController();cameraRequest=controller;
  const timeout=setTimeout(()=>controller.abort(),15000);let delay=30000;
  try {
    const r=await fetch("/api/camera/mosaic.jpg",{cache:"no-store",signal:controller.signal});
    if(!r.ok){const info=await r.json();if(info.loading)delay=2500;throw Error(info.message||"Quadro indisponível.");}
    const blob=await r.blob();
    if(cameraRequest!==controller)return;
    const next=URL.createObjectURL(blob), previous=mosaicUrl;
    el("mosaic").src=next;el("mosaic").hidden=false;mosaicUrl=next;
    if(previous)URL.revokeObjectURL(previous);
    const at=Number(r.headers.get("X-Snapshot-At")),failed=Number(r.headers.get("X-Camera-Failed"));
    el("capture").textContent=(at?"Última captura às "+formatTime(new Date(at*1000)):"Horário indisponível")+
      (failed?" · "+failed+" canal(is) sem nova imagem":"");
  }catch(e){if(cameraRequest===controller)el("capture").textContent=e.name==="AbortError"?"O DVR demorou para responder.":e.message;}
  finally{clearTimeout(timeout);if(cameraRequest===controller)cameraTimer=setTimeout(camera,delay);}
}
let channelList=[], lastChannel=0, cameraVisits=0;
async function listChannels(){
  const visit=++cameraVisits;
  try{
    const config=await api("/api/camera");
    if(view!=="cameras"||visit!==cameraVisits)return;
    channelList=config.configured&&!config.paused?config.channels:[];
    const buttons=channelList.map(channel=>{
      const b=document.createElement("button");
      b.textContent="Canal "+channel+" ao vivo";
      b.onclick=()=>go("canal-"+channel);
      b.dataset.channel=channel;
      return b;
    });
    el("live-channels").replaceChildren(...buttons);
    if(lastChannel && document.activeElement===el("back"))buttons.find(b=>+b.dataset.channel===lastChannel)?.focus();
  }catch{if(view==="cameras")el("capture").textContent="Lista de canais indisponível.";}
}
function closeLive(){
  const player=el("live-video");
  player.onplaying=player.onerror=null;
  if(player.hasAttribute("src")){player.pause();player.removeAttribute("src");player.load();}
}
function playLive(){
  if(document.hidden||view!=="live")return;
  const player=el("live-video");
  el("live-note").textContent="Conectando ao DVR…";
  player.onplaying=()=>{el("live-note").textContent="Ao vivo · canal "+lastChannel;};
  player.onerror=()=>{el("live-note").textContent="Vídeo indisponível. Volte ao quadro para escolher outro canal ou tentar novamente.";};
  player.src="/api/camera/"+lastChannel+"/live.mp4";
  player.play().catch(e=>{if(e.name==="NotAllowedError"){player.controls=true;el("live-note").textContent="Selecione reproduzir para iniciar."; }});
}
function show(page){
  const last=view, match=/^canal-([1-9][0-9]?)$/.exec(page);
  closeLive();stopCamera();resetArm();
  view=match?"live":titles[page]?page:"";
  if(match)lastChannel=Number(match[1]);
  el("live-screen").hidden=!match;
  el("home").hidden=!!view;el("detail").hidden=!view;
  el("scene").hidden=!["ps5","xbox"].includes(view);
  for(const key of ["lights","cameras"])el(key).hidden=view!==key;
  if(view){
    el("page-title").textContent=match?"Canal "+lastChannel:titles[view]; el("message").textContent=messages[view]||"";
    el("back").focus();
    if(view==="lights")loadLights();
    if(match)playLive();
    if(view==="cameras"){if(last!=="live")lastChannel=0;listChannels();if(!mosaicUrl)el("capture").textContent="Preparando as quatro imagens…";camera();}
  }else (document.querySelector('[data-page="'+(last||"ps5")+'"]')||document.querySelector("nav button")).focus();
}
function go(page){history.pushState({preview:page},"","#"+page);show(page);}
function back(){if(history.state?.preview)history.back();else{const dest=view==="live"?"cameras":"";history.replaceState(null,"",location.pathname+(dest?"#"+dest:""));show(dest);}}
document.querySelectorAll("[data-page]").forEach(b=>b.onclick=()=>go(b.dataset.page));
document.querySelectorAll("[data-intent]").forEach(b=>b.onclick=()=>scene(b));

el("back").onclick=back;
addEventListener("popstate",()=>show(location.hash.slice(1)));
addEventListener("keydown",e=>{
  if(["Escape","Backspace","BrowserBack","GoBack"].includes(e.key)||e.keyCode===461){
    if(view){e.preventDefault();back();}return;
  }
  const dirs={ArrowLeft:[-1,0],ArrowRight:[1,0],ArrowUp:[0,-1],ArrowDown:[0,1]};
  if(!dirs[e.key])return;
  e.preventDefault();resetArm();
  const buttons=[...document.querySelectorAll("button")].filter(b=>b.offsetWidth && !b.disabled);
  const current=document.activeElement;
  if(!buttons.includes(current)){buttons[0]?.focus();return;}
  const center=b=>{const r=b.getBoundingClientRect();return [r.x+r.width/2,r.y+r.height/2];};
  const [x,y]=center(current),[dx,dy]=dirs[e.key];
  let best=null,score=Infinity;
  for(const b of buttons){
    const [bx,by]=center(b),forward=(bx-x)*dx+(by-y)*dy,side=Math.abs((bx-x)*dy-(by-y)*dx);
    if(forward>2 && forward+side*3<score){best=b;score=forward+side*3;}
  }
  best?.focus();
});
document.addEventListener("visibilitychange",()=>{if(document.hidden){stopCamera();closeLive();}else{poll();if(view==="cameras")camera();if(view==="live")playLive();}});


let lightData=null, selectedLight="cob", lightsRead=0;
const colorNames={teal:"Turquesa",indigo:"Índigo",quente:"Quente",magenta:"Magenta",ambar:"Âmbar",roxo:"Roxo"};
async function loadLights(){
  const read=++lightsRead;
  try{
    const data=await api("/api/lights");
    if(read!==lightsRead||view!=="lights")return;
    lightData=data;drawLightList();
  }catch{if(view==="lights")tell("lights","Não foi possível consultar as luzes. Volte e abra Iluminação novamente.");}
}
function lightCatalog(d){
  const items=[
    {id:"cob",name:"Mesa dos consoles",state:d.state.cob,base:{dev:"cob"},brightness:true},
    {id:"ceiling",name:"LED do teto",state:d.state.ceiling,base:{dev:"ceiling"},brightness:true}
  ];
  for(const ws of d.ws_list||[])items.push({id:"ws-"+ws.id,name:ws.name,state:ws,base:{dev:"ws",ws_id:ws.id},brightness:true,color:true});
  if(d.partylight?.configured)items.push({id:"party",name:"JBL PartyLight",state:d.partylight,base:{dev:"partylight"},brightness:true,color:true});
  if(d.pc?.rgb)items.push({id:"pc",name:"RGB do PC",state:d.pc.rgb,online:d.pc.online,base:{action:"rgb"},brightness:true,color:true});
  for(const t of d.tuya?.devices||[]){
    if(t.kind!=="switch")continue;
    if(t.light && t.switch)items.push({id:t.id,name:t.name,state:t,online:t.online,base:{tuya:t.id},brightness:!!t.bri_code});
    else if(/escada/i.test(t.name)&&t.gangs?.length)items.push({id:t.id,name:t.name,online:t.online,base:{tuya:t.id},gangs:t.gangs});
  }
  for(const r of d.remotes?.devices||[]){
    if(!["led total","led hexagonal"].includes(r.name.trim().toLowerCase()))continue;
    items.push({id:"remote-"+r.id,name:r.name,online:r.online && d.remotes.ok,remote:r});
  }
  return items;
}
function drawLightList(){
  const items=lightCatalog(lightData);
  if(!items.some(l=>l.id===selectedLight))selectedLight=items[0].id;
  const list=el("light-list");
  list.replaceChildren();
  for(const l of items){
    const b=document.createElement("button");b.textContent=l.name;b.dataset.light=l.id;
    b.setAttribute("aria-pressed",String(selectedLight===l.id));
    b.onclick=()=>{
      selectedLight=l.id;
      for(const other of list.children)other.setAttribute("aria-pressed",String(other===b));
      tell("lights","");drawLightControls(l);
      el("light-buttons").querySelector("button:not(:disabled)")?.focus();
    };
    list.append(b);
  }
  el("remote-status").textContent=items.some(l=>l.remote)?"":"LED total e hexagonal: aguardando o Controle Universal.";
  drawLightControls(items.find(l=>l.id===selectedLight));
}
function drawLightControls(l){
  el("light-name").textContent=l.name;
  const group=el("light-buttons");group.replaceChildren();
  const state=l.state||{};
  el("light-status").textContent=l.online===false?"Fora do ar":state.busy?"Comando em andamento":state.err||(
      state.on==null?"":(state.on?"Ligado":"Apagado")+(state.on && state.bri!=null?" · "+state.bri+"%":""));
  function section(name){
    const box=document.createElement("div");box.className="light-options";
    if(name){const label=document.createElement("h3");label.textContent=name;group.append(label);}
    group.append(box);return box;
  }
  function button(row,name,fields,rgb){
    const b=document.createElement("button");b.textContent=name;b.disabled=l.online===false;
    if(rgb){b.className="light-color";b.style.setProperty("--swatch","rgb("+rgb.join(",")+")");}
    b.onclick=async()=>{
      if(sending||view!=="lights")return;
      sending=true;tell("lights","Enviando para "+l.name+"…");
      try{
        const result=await post(l.id==="pc"?"/api/pc":"/api/lights",{...l.base,...fields});
        const remote=result.remote_result;
        const msg=remote?.message||(fields.remote && !remote?.ok?"Envio sem confirmação.":"")||
          (l.base?.tuya && result.tuya?.err)||result.message||"Pedido enviado.";
        tell("lights",l.name+" · "+msg);
        // Atualiza a leitura sem substituir o botão que recebeu o toque.
        if(result.state && l.base?.dev && view==="lights" && selectedLight===l.id){
          const st=l.base.dev==="ws"?result.ws_list?.find(w=>w.id===l.base.ws_id):result.state[l.base.dev];
          if(st){Object.assign(state,st);el("light-status").textContent=st.busy?"Comando em andamento":st.err||(st.on?"Ligado":"Apagado");}
        }
      }catch(e){tell("lights",l.name+" · "+(e.message||"Sem confirmação."));}
      finally{sending=false;}
    };
    row.append(b);
  }
  if(l.remote){
    const row=section("");for(const k of l.remote.keys||[])button(row,k.name,{remote:{id:l.remote.id,hub_id:l.remote.hub_id,key:k.id}});
    return;
  }
  if(l.gangs){
    for(const gang of l.gangs){const row=section(gang.name);button(row,"Ligar",{code:gang.code,on:true});button(row,"Apagar",{code:gang.code,on:false});}
    return;
  }
  const power=section("");button(power,"Ligar",{on:true});button(power,"Apagar",{on:false});
  if(l.brightness){const row=section("Brilho");for(const bri of [10,25,40,60,80,100])button(row,bri+"%",{bri,on:true});}
  if(l.color){const row=section("Cor");for(const [color,rgb] of Object.entries(lightData.colors||{}))button(row,colorNames[color]||color,{color,on:true},rgb);}
  if(l.id==="party"){const row=section("Efeito");for(const [pattern,name] of Object.entries(state.patterns||{}))button(row,name,{pattern,on:true});}
}
addEventListener("pagehide",()=>{stopCamera();closeLive();});
clock();setInterval(clock,10000);poll();setInterval(poll,10000);show(location.hash.slice(1));
