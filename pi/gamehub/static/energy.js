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
  return {name:"Todas as tomadas",days:base.map((day,i)=>({date:day.date,kwh:devices.reduce((sum,d)=>sum+(d.days[i]?.kwh||0),0)}))};
}
function energyChart(days) {
  const max=Math.max(0.001,...days.map(d=>d.kwh)), x=i=>60+i*62, base=230, height=200, marks=[];
  for (let i=0;i<=4;i++) {
    const value=max*i/4, py=base-value/max*height;
    marks.push('<line x1="60" x2="928" y1="'+py+'" y2="'+py+'" stroke="#ffffff15"/><text x="48" y="'+(py+5)+'" text-anchor="end">'+value.toFixed(2).replace(".",",")+'</text>');
  }
  days.forEach((day,i)=>{
    const bar=Math.max(day.kwh>0?3:0,day.kwh/max*height), top=base-bar;
    marks.push('<rect x="'+(x(i)-17)+'" y="'+top+'" width="34" height="'+bar+'" rx="5" fill="#ffb45a"><title>'+esc(day.date)+' · '+energyValue(day.kwh)+'</title></rect>');
    marks.push('<text x="'+x(i)+'" y="265" text-anchor="middle">'+temperatureDate(day.date)+'</text>');
  });
  return '<div class="energy-plot"><svg class="energy-chart" viewBox="0 0 1000 285" role="img" aria-label="Consumo diário em kWh dos últimos quinze dias">'+marks.join("")+'</svg></div>';
}
function drawEnergyHistory(force=false) {
  const root=document.querySelector("#temperatures"), data=S.energy_history;
  if (!data) {root.innerHTML="<h2>Histórico</h2>"+historySwitchHTML()+"<p>Aguardando as leituras das tomadas...</p>";bindHistorySwitch(root);return;}
  const devices=data.devices||[];
  if (!devices.some(d=>d.id===energyDevice)) energyDevice="";
  const key=JSON.stringify(data)+energyDevice;
  if (!force && key===energyDrawKey) return;
  energyDrawKey=key;
  const series=energySeries(data), days=series.days, total=days.reduce((sum,d)=>sum+d.kwh,0), todayKwh=days[days.length-1]?.kwh||0;
  const scroll=root.scrollTop, plotScroll=root.querySelector('.energy-plot')?.scrollLeft;
  const html=['<h2>Histórico</h2>'+historySwitchHTML()+'<div class="card temp-history-card">'];
  if (devices.length>1) html.push('<div class="chips">'+[["","Todas as tomadas"]].concat(devices.map(d=>[d.id,d.name])).map(([id,name])=>
    '<button data-device="'+esc(id)+'" style="border-color:var(--accent);'+(id===energyDevice?'background:var(--accent);color:var(--bg)':'color:var(--accent)')+'">'+esc(name)+'</button>').join("")+'</div>');
  html.push('<p class="dim">Últimos 15 dias · Dias de São Paulo · Somado pelo GameHub a cada leitura da Tuya</p>');
  html.push('<div class="temperature-extremes"><div><small>Hoje</small><b>'+energyValue(todayKwh)+'</b><span>'+(data.tarifa?energyMoney(todayKwh*data.tarifa):'Sem tarifa configurada')+'</span></div>');
  html.push('<div><small>'+esc(series.name)+' · 15 dias</small><b>'+energyValue(total)+'</b><span>'+(data.tarifa?energyMoney(total*data.tarifa):'Sem tarifa configurada')+'</span></div></div>');
  html.push(energyChart(days));
  html.push('<div class="temperature-table"><table><thead><tr><th>Dia</th><th>Consumo</th><th>Custo</th></tr></thead><tbody>');
  days.slice().reverse().forEach(day=>html.push('<tr><td>'+(day.date===data.today?'Hoje · ':'')+temperatureDate(day.date)+'</td><td>'+energyValue(day.kwh)+'</td><td>'+(data.tarifa?energyMoney(day.kwh*data.tarifa):'—')+'</td></tr>'));
  html.push('</tbody></table></div>');
  if (!total) html.push('<p>Sem consumo registrado neste período. As próximas leituras serão somadas automaticamente.</p>');
  html.push('<p class="dim">'+esc(data.message)+'</p></div>');
  root.innerHTML=html.join("");
  bindHistorySwitch(root);
  root.querySelectorAll("[data-device]").forEach(button=>button.onclick=()=>{energyDevice=button.dataset.device;drawEnergyHistory(true);});
  root.scrollTop=scroll;
  const plot=root.querySelector('.energy-plot');
  if (plot) plot.scrollLeft=force||plotScroll===undefined?plot.scrollWidth:plotScroll;
}
