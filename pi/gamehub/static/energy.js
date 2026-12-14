"use strict";
let historyMode="temp", energyDevice="", energyDrawKey="";
const energyValue=v=>v.toLocaleString("pt-BR",{minimumFractionDigits:2,maximumFractionDigits:2})+" kWh";
const energyMoney=v=>"R$ "+v.toLocaleString("pt-BR",{minimumFractionDigits:2,maximumFractionDigits:2});
function historySwitchHTML() {
  return '<div class="seg history" role="tablist">'+[["temp","Temperaturas"],["energy","Consumo"]].map(([mode,label])=>
    '<button role="tab" data-mode="'+mode+'" class="'+(historyMode===mode?'on':'')+'" aria-selected="'+(historyMode===mode)+'">'+label+'</button>').join("")+'</div>';
}
function bindHistorySwitch(root) {
  root.querySelectorAll(".seg button").forEach(button=>button.onclick=()=>{
    if (historyMode===button.dataset.mode) return;
    historyMode=button.dataset.mode;
    temperatureDrawKey=energyDrawKey="";
    drawHistory(true);
  });
}
function drawHistory(force=false) {
  if (historyMode==="energy") drawEnergyHistory(force);
  else drawTemperatureHistory(force);
}
function energySeries(data) {
  const devices=data.devices||[], chosen=devices.find(d=>d.id===energyDevice);
  if (chosen) return {name:chosen.name,days:chosen.days};
  const base=devices[0]?.days||[];
  return {name:"Todas as tomadas",days:base.map((day,i)=>({date:day.date,kwh:devices.reduce((sum,d)=>sum+(d.days[i]?.kwh||0),0),has_data:devices.some(d=>d.days[i]?.has_data)}))};
}
function energyChart(days) {
  const max=Math.max(0.001,...days.map(d=>d.kwh)), x=i=>60+i*62, base=230, height=200, marks=[];
  for (let i=0;i<=4;i++) {
    const value=max*i/4, py=base-value/max*height;
    marks.push('<line x1="60" x2="928" y1="'+py+'" y2="'+py+'" stroke="#ffffff15"/><text x="48" y="'+(py+5)+'" text-anchor="end">'+value.toFixed(2).replace(".",",")+'</text>');
  }
  days.forEach((day,i)=>{
    const bar=Math.max(day.kwh>0?3:0,day.kwh/max*height), top=base-bar;
    if (day.has_data) marks.push('<rect x="'+(x(i)-17)+'" y="'+top+'" width="34" height="'+bar+'" rx="5" fill="#ffb45a"><title>'+esc(day.date)+' · '+energyValue(day.kwh)+'</title></rect>');
    else marks.push('<text x="'+x(i)+'" y="225" text-anchor="middle"><title>Sem registro</title>—</text>');
    marks.push('<text x="'+x(i)+'" y="265" text-anchor="middle">'+temperatureDate(day.date)+'</text>');
  });
  return '<div class="energy-plot"><svg class="energy-chart" viewBox="0 0 1000 285" role="img" aria-label="Consumo diário em kWh dos últimos quinze dias">'+marks.join("")+'</svg></div>';
}
function drawEnergyHistory(force=false) {
  const root=document.querySelector("#temperatures"), data=S.energy_history;
  fetchEstimate();
  if (!force && root.querySelector("#estimate-form")?.contains(document.activeElement)) return;
  if (!data) {root.innerHTML="<h2>Histórico</h2>"+historySwitchHTML()+"<p>Aguardando as leituras das tomadas...</p>";bindHistorySwitch(root);return;}
  const devices=data.devices||[];
  if (!devices.some(d=>d.id===energyDevice)) energyDevice="";
  const key=JSON.stringify(data)+energyDevice+JSON.stringify(estimateData)+estimateMsg;
  if (!force && key===energyDrawKey) return;
  energyDrawKey=key;
  const series=energySeries(data), days=series.days, total=days.reduce((sum,d)=>sum+d.kwh,0), todayKwh=days[days.length-1]?.kwh||0;
  const recorded=days.some(d=>d.has_data), todayRecorded=days[days.length-1]?.has_data;
  const scroll=root.scrollTop, plotScroll=root.querySelector('.energy-plot')?.scrollLeft;
  const html=['<h2>Histórico</h2>'+historySwitchHTML()+'<div class="card temp-history-card">'];
  if (devices.length>1) html.push('<div class="chips">'+[["","Todas as tomadas"]].concat(devices.map(d=>[d.id,d.name])).map(([id,name])=>
    '<button data-device="'+esc(id)+'" style="border-color:var(--accent);'+(id===energyDevice?'background:var(--accent);color:var(--bg)':'color:var(--accent)')+'">'+esc(name)+'</button>').join("")+'</div>');
  html.push('<p class="dim">Últimos 15 dias · Dias de São Paulo · Somado pelo GameHub a cada leitura da Tuya</p>');
  html.push('<div class="temperature-extremes"><div><small>Hoje</small><b>'+(todayRecorded?energyValue(todayKwh):'—')+'</b><span>'+(todayRecorded?(data.tarifa?energyMoney(todayKwh*data.tarifa):'Sem tarifa configurada'):'Sem registro')+'</span></div>');
  html.push('<div><small>'+esc(series.name)+' · 15 dias</small><b>'+(recorded?energyValue(total):'—')+'</b><span>'+(recorded?(data.tarifa?energyMoney(total*data.tarifa):'Sem tarifa configurada'):'Sem registro')+'</span></div></div>');
  html.push(energyChart(days));
  html.push('<div class="temperature-table"><table><thead><tr><th>Dia</th><th>Consumo</th><th>Custo</th></tr></thead><tbody>');
  days.slice().reverse().forEach(day=>html.push('<tr><td>'+(day.date===data.today?'Hoje · ':'')+temperatureDate(day.date)+'</td>'+(day.has_data?'<td>'+energyValue(day.kwh)+'</td><td>'+(data.tarifa?energyMoney(day.kwh*data.tarifa):'—')+'</td>':'<td colspan="2" class="dim">Sem registro</td>')+'</tr>'));
  html.push('</tbody></table></div>');
  if (!recorded) html.push('<p>Sem registros neste período. As próximas leituras serão somadas automaticamente.</p>');
  html.push('<p class="dim">Totais estimados das leituras disponíveis; dias sem registro não indicam consumo zero.</p>');
  html.push('<p class="dim">'+esc(data.message)+'</p></div>');
  html.push(estimateHTML());
  root.innerHTML=html.join("");
  bindHistorySwitch(root);
  root.querySelectorAll("[data-device]").forEach(button=>button.onclick=()=>{energyDevice=button.dataset.device;drawEnergyHistory(true);});
  bindEstimate(root);
  root.scrollTop=scroll;
  const plot=root.querySelector('.energy-plot');
  if (plot) plot.scrollLeft=force||plotScroll===undefined?plot.scrollWidth:plotScroll;
}

// ---- Medido × estimado (Fase 1): blocos separados, nunca somados sem rótulo.
let estimateData=null, estimateAt=0, estimateMsg="", estimateLoading=false;
async function fetchEstimate(force=false) {
  if (estimateLoading || (!force && Date.now()-estimateAt<15000)) return;
  estimateLoading=true;
  try {
    const r=await fetch("/api/energy/estimate",{cache:"no-store",signal:AbortSignal.timeout(8000)});
    if (!r.ok) throw Error();
    estimateData=await r.json(); estimateAt=Date.now();
    if (historyMode==="energy") drawEnergyHistory();
  } catch { /* mantém o último bloco; o gráfico medido continua */ }
  finally { estimateLoading=false; }
}
function estimateCard(label,kwh,cost,hasData=true) {
  return '<div><small>'+label+'</small><b>'+(hasData?energyValue(kwh):"—")+'</b><span>'+
    (hasData?(estimateData.tarifa?energyMoney(cost):"Sem tarifa configurada"):"Sem registro")+'</span></div>';
}
function estimateHTML() {
  if (!estimateData) return '<div class="card temp-history-card estimate-card"><h3>Medido × estimado</h3><p class="dim">Carregando a estimativa…</p></div>';
  const m=estimateData.measured||{}, e=estimateData.estimated||{}, s=e.session||{};
  const session=s.current?("Jogando agora · "+energyValue(s.current.kwh)+" nesta sessão")
    : s.last?("Última sessão de jogo · "+energyValue(s.last.kwh)+" em "+Math.round(s.last.seconds/60)+" min")
    : "Sem sessão de jogo registrada ainda";
  const plugs=(m.devices||[]).map(d=>'<option value="'+esc(d.id)+'">'+esc(d.name)+'</option>').join("");
  const rows=(e.devices||[]).map(d=>{
    const state=d.excluded_measured?"na tomada medida (fora da estimativa)"
      : !d.enabled?"desativado" : !d.reliable?"sem leitura"
      : d.standby?"em espera" : d.on?("ligado"+(d.gaming?" · jogando":"")):"desligado";
    return '<tr data-estimate-row="'+esc(d.id)+'"><td><b>'+esc(d.name)+'</b>'+
      (d.calibrated?'':' <span class="estimate-badge">a calibrar</span>')+
      '<small>'+esc(state)+(d.watts_now==null?"":" · "+d.watts_now.toLocaleString("pt-BR")+" W agora")+'</small></td>'+
      '<td>'+energyValue(d.today_kwh)+'<small>'+energyValue(d.month_kwh)+' no mês</small></td>'+
      '<td><input type="number" min="0" max="10000" step="1" value="'+esc(d.watts_on)+'" data-est-watts aria-label="Watts de '+esc(d.name)+'"></td>'+
      '<td><input type="text" maxlength="40" value="'+esc(d.room)+'" data-est-room aria-label="Ambiente de '+esc(d.name)+'"></td>'+
      '<td><select data-est-measured aria-label="Tomada medidora de '+esc(d.name)+'"><option value="">Sem medição</option>'+plugs+'</select></td>'+
      '<td><input type="checkbox" data-est-enabled'+(d.enabled?" checked":"")+' aria-label="Estimar '+esc(d.name)+'"></td></tr>';
  }).join("");
  const rooms=(e.rooms||[]).map(r=>'<tr><td>'+esc(r.room)+'</td><td>'+r.watts_now.toLocaleString("pt-BR")+' W</td><td>'+
    energyValue(r.today_kwh)+'</td><td>'+energyValue(r.month_kwh)+'</td></tr>').join("");
  return '<div class="card temp-history-card estimate-card" id="estimate-form"><h3>Medido × estimado</h3>'+
    '<p class="dim">Medido vem das tomadas Tuya. Estimado vem de perfis de potência e estados conhecidos — não é medição, e os dois não são somados.</p>'+
    '<div class="temperature-extremes estimate-measured">'+
      estimateCard("Medido · hoje",m.today_kwh||0,m.today_cost||0,!!m.today_has_data)+
      estimateCard("Medido · mês",m.month_kwh||0,m.month_cost||0,!!m.has_data)+'</div>'+
    '<div class="temperature-extremes estimate-estimated">'+
      estimateCard("Estimado · hoje ("+e.watts_now.toLocaleString("pt-BR")+" W agora)",e.today_kwh,e.today_cost)+
      estimateCard("Estimado · mês",e.month_kwh,e.month_cost)+'</div>'+
    '<p class="dim">'+esc(session)+'</p>'+
    (rooms?'<div class="temperature-table"><table><thead><tr><th>Ambiente (estimado)</th><th>Agora</th><th>Hoje</th><th>Mês</th></tr></thead><tbody>'+rooms+'</tbody></table></div>':"")+
    '<h4>Perfis de estimativa</h4><p class="dim">Ajuste watts e ambiente; marque a tomada medidora quando o aparelho já estiver numa tomada com medição, para não contar duas vezes.</p>'+
    '<div class="temperature-table estimate-table"><table><thead><tr><th>Dispositivo</th><th>Estimado</th><th>W ligado</th><th>Ambiente</th><th>Tomada medidora</th><th>Ativo</th></tr></thead><tbody>'+rows+'</tbody></table></div>'+
    '<button class="btn" id="estimate-save">Salvar perfis</button> <span class="dim" role="status">'+esc(estimateMsg)+'</span>'+
    '<p class="dim">'+esc(e.note||"")+'</p></div>';
}
function bindEstimate(root) {
  const form=root.querySelector("#estimate-form");
  if (!form || !estimateData) return;
  (estimateData.estimated.devices||[]).forEach(d=>{
    const row=form.querySelector('[data-estimate-row="'+CSS.escape(d.id)+'"]');
    const select=row?.querySelector("[data-est-measured]");
    if (select) select.value=d.measured_by||"";
  });
  const save=form.querySelector("#estimate-save");
  if (!save) return;
  save.onclick=async()=>{
    const profiles=[...form.querySelectorAll("[data-estimate-row]")].map(row=>({
      id:row.dataset.estimateRow,
      watts_on:Number(row.querySelector("[data-est-watts]").value),
      room:row.querySelector("[data-est-room]").value,
      measured_by:row.querySelector("[data-est-measured]").value||null,
      enabled:row.querySelector("[data-est-enabled]").checked}));
    save.disabled=true;
    try {
      const r=await fetch("/api/energy/profiles",{method:"POST",headers:{"Content-Type":"application/json"},
        body:JSON.stringify({profiles}),signal:AbortSignal.timeout(10000)});
      const out=await r.json();
      if (!r.ok || !out.ok) throw Error(out.message||"Não foi possível salvar.");
      estimateData=out; estimateAt=Date.now(); estimateMsg=out.message||"Perfis salvos.";
    } catch (err) { estimateMsg=err.message||"Sem conexão com o GameHub."; }
    drawEnergyHistory(true);
  };
}
