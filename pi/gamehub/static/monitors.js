"use strict";
let monitorViewKey="";
let monitorServerStamp="",monitorDeadline=0;
function drawPCMonitors(force=false) {
  const root=document.querySelector("#pcmonitors"), data=S.pc?.monitors||{}, change=data.change||{};
  const stamp=[data.server_time||"",change.id||"",change.expires_at||0].join("|");
  if(stamp!==monitorServerStamp){
    monitorServerStamp=stamp;
    const remaining=data.remaining_seconds??Math.max(0,(change.expires_at||0)-Date.now()/1000);
    monitorDeadline=performance.now()+remaining*1000;
  }
  const seconds=Math.max(0,Math.ceil((monitorDeadline-performance.now())/1000));
  const preview=data.ready&&change.state==="preview"&&seconds>0;
  const key=JSON.stringify([data.presets,data.message,change.id,change.message,preview]);
  const timer=root.querySelector("[data-monitor-seconds]");
  if (timer) timer.textContent=seconds;
  if (!force&&key===monitorViewKey)return;
  monitorViewKey=key;
  const scroll=root.scrollTop;
  const presets=data.presets||[];
  root.innerHTML='<h2>Telas do PC</h2><div class="card"><p>Escolha uma combinação. Confirme em até 30 segundos para manter.</p>'+
    '<div class="monitor-presets">'+presets.map(p=>'<button data-monitor-preset="'+esc(p.id)+'" class="'+(p.active?'active':'')+'" '+(!p.can_apply?'disabled':'')+'>'+esc(p.name)+(p.active?' · atual':'')+'</button>').join("")+'</div>'+
    (!presets.length?'<p class="dim">'+esc(data.message||"Aguardando o aplicativo Windows atualizado.")+'</p>':'')+
    '<p aria-live="polite">'+esc(data.message||change.message||"As telas podem piscar durante a troca.")+'</p>'+
    (preview?'<p>Manter esta combinação? <span data-monitor-seconds>'+seconds+'</span> s</p><div class="monitor-presets"><button data-monitor-action="confirm">Manter</button><button data-monitor-action="revert">Voltar à anterior</button></div>':'')+
    '<p class="dim">Sem confirmação, o Windows restaura a configuração anterior automaticamente.</p></div>';
  root.scrollTop=scroll;
  root.querySelectorAll('[data-monitor-preset]').forEach(b=>b.onclick=()=>monitorAction({action:"apply",preset_id:b.dataset.monitorPreset}));
  root.querySelectorAll('[data-monitor-action]').forEach(b=>b.onclick=()=>monitorAction({action:b.dataset.monitorAction,change_id:change.id}));
}
async function monitorAction(data) {
  try {
    const response=await fetch("/api/pc/monitors",{method:"POST",headers:{"Content-Type":"application/json"},body:JSON.stringify(data)});
    const result=await response.json();
    if(!result.ok)alert(result.message||"Não foi possível trocar as telas.");
    if(result.pc)S.pc=result.pc;
    monitorViewKey="";drawPCMonitors(true);setTimeout(poll,700);
  } catch(e) {alert("Sem conexão com o Pi. A mudança não foi confirmada.");}
}
setInterval(()=>{if(typeof tab!=="undefined"&&tab==="pcmonitors")drawPCMonitors();},1000);
