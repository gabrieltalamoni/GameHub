"use strict";
const el=id=>document.getElementById(id);
let data;
async function read(){
 const r=await fetch("/api/pixel-display",{cache:"no-store",signal:AbortSignal.timeout(8000)});if(!r.ok)throw Error("Servidor indisponível.");return r.json();
}
async function send(payload){
 try{
  const r=await fetch("/api/pixel-display",{method:"POST",headers:{"Content-Type":"application/json"},body:JSON.stringify(payload)});
  const x=await r.json();if(!r.ok)throw Error(x.message);
  data=await read();paint();el("feedback").textContent="Pedido registrado.";
 }catch(e){el("feedback").textContent=e.message;}
}
function paint(){el("status").textContent=(data.config.power?"Habilitado":"Desligado")+" · "+data.status+(data.error?" · "+data.error:"")+(data.sent?" · "+data.sent:"");}
function field(form,key,label,value,options){
 const box=document.createElement("label");box.textContent=label;
 const input=document.createElement(Array.isArray(options)?"select":"input");input.name=key;
 if(Array.isArray(options)){for(const [id,name] of options)input.add(new Option(name,id));}
 else input.type=options;
 if(input.type==="checkbox")input.checked=value;else input.value=value;
 if(input.type==="number"){input.min=key==="duration"?2:key==="brightness"?1:0;input.max=key==="duration"?300:100;}
 if(key==="message")input.maxLength=80;
 if(input.type!=="checkbox")input.required=true;
 box.append(input);form.append(box);return input;
}
function editor(id,v){
 const form=el(id);form.replaceChildren();
 field(form,"message",id==="rule"?"Mensagem ({evento} e {valor})":"Mensagem",v.message,"text");
 const gif=field(form,"gif","Animação",v.gif,data.gifs.map(x=>[x,x]));
 const preview=document.createElement("img");preview.alt="Prévia da animação";gif.onchange=()=>preview.src="/static/pixel/"+gif.value+".gif";gif.onchange();form.append(preview);
 field(form,"color","Cor",v.color,"color");field(form,"brightness","Brilho (%)",v.brightness,"number");
 if(id==="rule"){
  field(form,"priority","Prioridade (0–100)",v.priority,"number");field(form,"duration","Duração (s)",v.duration,"number");
  field(form,"start","Das",v.start,"time");field(form,"end","Até",v.end,"time");
  field(form,"after","Ao terminar",v.after,[["previous","Restaurar anterior"],["context","Retomar automático"]]);
  field(form,"enabled","Ativada",v.enabled,"checkbox");
 }
 const save=document.createElement("button");save.textContent=id==="rule"?"Salvar automação":"Exibir mensagem";form.append(save);
 form.onsubmit=e=>{
  e.preventDefault();const content={};
  for(const f of form.elements){if(f.name)content[f.name]=f.type==="checkbox"?f.checked:f.type==="number"?Number(f.value):f.value;}
  send(id==="rule"?{action:"rule",event:el("event").value,rule:content}:{action:"manual",content});
 };
}
function listUploads(){
 const list=el("uploaded-list");
 list.replaceChildren();
 for(const [id,gif] of Object.entries(data.config.uploads||{})){
  const button=document.createElement("button"),img=document.createElement("img");
  img.src="/api/pixel-display/uploads/"+id;img.alt="";
  button.append(img,document.createElement("br"),document.createTextNode(gif.name));
  button.onclick=()=>send({action:"visual",mode:id,brightness:Number(el("manual").elements.brightness.value)});
  list.append(button);
 }
}
async function uploadGif(e){
 e.preventDefault();
 const form=e.currentTarget,file=form.elements.file.files[0],button=form.querySelector("button");
 if(!file)return;
 if(file.size>4*1024*1024){el("feedback").textContent="O limite é 4 MB por GIF.";return;}
 button.disabled=true;
 try{
  const params=new URLSearchParams({name:file.name.replace(/\.gif$/i,""),ambient:form.elements.ambient.checked?"1":"0"});
  const r=await fetch("/api/pixel-display/uploads?"+params,{method:"POST",body:file});
  const result=await r.json();if(!r.ok)throw Error(result.message);
  data=await read();listUploads();form.elements.file.value="";
  el("feedback").textContent="GIF salvo. Toque na prévia para exibir.";
 }catch(err){el("feedback").textContent=err.message;}
 finally{button.disabled=false;}
}
async function init(){
 data=await read();paint();for(const [key,name] of Object.entries(data.events))el("event").add(new Option(name,key));
 el("event").onchange=()=>editor("rule",data.config.rules[el("event").value]);el("event").onchange();
 editor("manual",data.config.manual||data.context);
 listUploads();el("gif-upload").onsubmit=uploadGif;
 for(const id of ["on","off","auto"])el(id).onclick=()=>send(id==="auto"?{action:"auto"}:{action:"power",on:id==="on"});
 for(const button of document.querySelectorAll("[data-mode]"))button.onclick=()=>send({action:"visual",mode:button.dataset.mode,brightness:Number(el("manual").elements.brightness.value)});
 const ambient=el("ambient"), selected=data.config.manual;
 if(selected?.visual==="ambient"){
  ambient.elements.minutes.value=selected.minutes;
  ambient.elements.brightness.value=selected.brightness;
 }
 ambient.onsubmit=e=>{
  e.preventDefault();
  send({action:"ambient",minutes:Number(ambient.elements.minutes.value),brightness:Number(ambient.elements.brightness.value)});
 };
 const device=el("device");for(const key of ["address","adapter"])device.elements[key].value=data.config[key];
 device.onsubmit=e=>{e.preventDefault();send({action:"device",...Object.fromEntries(new FormData(device))});};
 const threshold=el("threshold");threshold.elements.value.value=data.config.threshold;
 threshold.onsubmit=e=>{e.preventDefault();send({action:"threshold",value:Number(threshold.elements.value.value)});};
 async function pollStatus(){
  try{if(!document.hidden){data=await read();paint();}}
  catch{el("status").textContent="Sem resposta do Pi. Tentando novamente…";}
  finally{setTimeout(pollStatus,5000);}
 }
 setTimeout(pollStatus,5000);
}
async function connect(){
 try {await init();el("feedback").textContent="";}
 catch {el("feedback").textContent="Aguardando conexão com o Pi…";setTimeout(connect,5000);}
}
connect();
