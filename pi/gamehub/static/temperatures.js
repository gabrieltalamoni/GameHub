"use strict";
let temperatureSensor="", temperatureDrawKey="";
const temperatureValue=v=>v.toLocaleString("pt-BR",{maximumFractionDigits:1})+" °C";
const temperatureDate=d=>d.slice(8)+"/"+d.slice(5,7);
function temperatureChart(days) {
  const present=days.filter(d=>d.has_data);
  const low=present.length?Math.floor(Math.min(...present.map(d=>d.min))-1):10;
  const high=present.length?Math.ceil(Math.max(...present.map(d=>d.max))+1):40;
  const x=i=>60+i*62, y=v=>230-(v-low)/Math.max(1,high-low)*200, marks=[];
  for (let i=0;i<=4;i++) {
    const value=low+(high-low)*i/4, py=y(value);
    marks.push('<line x1="60" x2="928" y1="'+py+'" y2="'+py+'" stroke="#ffffff15"/><text x="48" y="'+(py+5)+'" text-anchor="end">'+value.toFixed(1)+'°</text>');
  }
  for (const [key,color] of [["min","#68baff"],["max","#ff8b72"]]) {
    let previous=null;
    days.forEach((day,i)=>{
      if (!day.has_data) {previous=null;return;}
      const point=[x(i),y(day[key])];
      if (previous) marks.push('<line x1="'+previous[0]+'" y1="'+previous[1]+'" x2="'+point[0]+'" y2="'+point[1]+'" stroke="'+color+'" stroke-width="3"/>');
      marks.push('<circle cx="'+point[0]+'" cy="'+point[1]+'" r="5" fill="'+color+'"><title>'+esc(day.date)+' · '+day[key]+' °C</title></circle>');
      previous=point;
    });
  }
  days.forEach((day,i)=>marks.push('<text x="'+x(i)+'" y="265" text-anchor="middle">'+temperatureDate(day.date)+'</text>'));
  return '<div class="temperature-plot"><svg class="temperature-chart" viewBox="0 0 1000 285" role="img" aria-label="Temperaturas mínimas em azul e máximas em coral dos últimos quinze dias">'+marks.join("")+'</svg></div>';
}
function drawTemperatureHistory(force=false) {
  const root=document.querySelector("#temperatures"), data=S.temperature_history;
  if (!data) {root.innerHTML="<h2>Histórico</h2>"+historySwitchHTML()+"<p>Aguardando os registros da casa...</p>";bindHistorySwitch(root);return;}
  const sensors=data.sensors||[];
  if (!sensors.some(s=>s.id===temperatureSensor)) temperatureSensor=sensors[0]?.id||"";
  const key=JSON.stringify(data)+temperatureSensor;
  if (!force && key===temperatureDrawKey) return;
  if (!force && document.activeElement?.tagName==="SELECT" && root.contains(document.activeElement)) return;
  temperatureDrawKey=key;
  const sensor=sensors.find(s=>s.id===temperatureSensor), days=sensor?.days||[], present=days.filter(d=>d.has_data);
  const cold=present.reduce((a,d)=>!a||d.min<a.min?d:a,null), hot=present.reduce((a,d)=>!a||d.max>a.max?d:a,null);
  const scroll=root.scrollTop, plotScroll=root.querySelector('.temperature-plot')?.scrollLeft, html=['<h2>Histórico</h2>'+historySwitchHTML()+'<div class="card temp-history-card">'];
  html.push('<label>Sensor <select id="temperature-sensor">'+sensors.map(s=>'<option value="'+esc(s.id)+'" '+(s.id===temperatureSensor?'selected':'')+'>'+esc(s.name)+'</option>').join("")+'</select></label>');
  html.push('<p class="dim">Últimos 15 dias · Horários de São Paulo · Somente sensores da casa</p>');
  if (sensor) {
    html.push('<div class="temperature-extremes"><div><small>Menor registrada</small><b>'+(cold?temperatureValue(cold.min):'—')+'</b><span>'+(cold?temperatureDate(cold.date)+' às '+cold.min_time:'Sem registro')+'</span></div>');
    html.push('<div><small>Maior registrada</small><b>'+(hot?temperatureValue(hot.max):'—')+'</b><span>'+(hot?temperatureDate(hot.date)+' às '+hot.max_time:'Sem registro')+'</span></div></div>');
    html.push('<div class="temperature-legend"><span>Mínima</span><span>Máxima</span></div>'+temperatureChart(days)+'<small class="temperature-swipe dim">Deslize o gráfico para ver os outros dias.</small>');
    if (!present.length) html.push('<p>Sem registros neste período. As próximas leituras serão salvas automaticamente.</p>');
    html.push('<div class="temperature-table"><table><thead><tr><th>Dia</th><th>Mínima</th><th>Máxima</th></tr></thead><tbody>');
    days.slice().reverse().forEach(day=>html.push('<tr><td>'+(day.date===data.today?'Hoje · ':'')+temperatureDate(day.date)+'</td>'+(day.has_data?'<td>'+temperatureValue(day.min)+'<small>'+day.min_time+'</small></td><td>'+temperatureValue(day.max)+'<small>'+day.max_time+'</small></td>':'<td colspan="2" class="dim">Sem registro</td>')+'</tr>'));
    html.push('</tbody></table></div>');
  } else html.push('<p>Nenhum sensor de temperatura selecionado na Casa.</p>');
  html.push('<p class="dim">'+esc(data.message)+'</p></div>');
  root.innerHTML=html.join("");
  bindHistorySwitch(root);
  root.querySelector("#temperature-sensor").onchange=event=>{temperatureSensor=event.target.value;drawTemperatureHistory(true);};
  root.scrollTop=scroll;
  const plot=root.querySelector('.temperature-plot');
  if (plot) plot.scrollLeft=force||plotScroll===undefined?plot.scrollWidth:plotScroll;
}

