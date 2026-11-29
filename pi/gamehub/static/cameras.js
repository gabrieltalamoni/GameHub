let cameraData=null, cameraBusy=false, cameraConfigOpen=false, cameraObjectURL=null;
let cameraViewGeneration=0, cameraNextAt=0, cameraTimer=null;
function clearCameraPreview() {
  cameraViewGeneration++;
  clearTimeout(cameraTimer);cameraTimer=null;cameraNextAt=0;
  if(cameraObjectURL)URL.revokeObjectURL(cameraObjectURL);
  cameraObjectURL=null;
}
function scheduleCameras(delay) {
  clearTimeout(cameraTimer);
  cameraNextAt=performance.now()+delay;
  cameraTimer=setTimeout(drawCameras,delay);
}
async function drawCameras() {
  if(tab!=='cameras' || document.hidden || cameraConfigOpen) {clearTimeout(cameraTimer);return;}
  if(cameraBusy)return;
  if(performance.now()<cameraNextAt) {clearTimeout(cameraTimer);cameraTimer=setTimeout(drawCameras,cameraNextAt-performance.now());return;}
  cameraBusy=true;
  const generation=cameraViewGeneration;
  const controller=new AbortController(), timeout=setTimeout(()=>controller.abort(),12000);
  let delay=30000;
  try {
    const response=await fetch('/api/camera',{signal:controller.signal});
    if(!response.ok)throw Error('Não foi possível consultar o Pi.');
    const data=await response.json();
    if(tab!=='cameras' || cameraConfigOpen || generation!==cameraViewGeneration)return;
    cameraData=data;
    if(!$('#camera-preview'))renderCameras();
    if(!data.configured || data.paused) {
      $('#camera-message').textContent=data.paused?'Coleta pausada. Confira o acesso em Configurar.':'Cadastre o acesso ao DVR para carregar o quadro.';
      return;
    }
    const responseImage=await fetch('/api/camera/mosaic.jpg',{cache:'no-store',signal:controller.signal});
    if(!responseImage.ok) {
      const result=await responseImage.json();
      if(result.loading)delay=2000;
      throw Error(result.message || 'Não foi possível atualizar. A última imagem foi mantida.');
    }
    const refreshing=responseImage.headers.get('X-Camera-Refreshing')==='1';
    const remaining=Number(responseImage.headers.get('X-Camera-Refresh-In'));
    delay=refreshing?2000:Number.isFinite(remaining)&&remaining>0?Math.min(30000,Math.max(2000,remaining*1000)):30000;
    const blob=await responseImage.blob();
    if(tab!=='cameras' || cameraConfigOpen || generation!==cameraViewGeneration)return;
    const url=URL.createObjectURL(blob), preview=new Image();
    preview.src=url;
    try {await preview.decode();}catch(error){URL.revokeObjectURL(url);throw Error('Não foi possível exibir o quadro. A última imagem foi mantida.');}
    if(tab!=='cameras' || cameraConfigOpen || generation!==cameraViewGeneration){URL.revokeObjectURL(url);return;}
    const previous=cameraObjectURL;cameraObjectURL=url;
    $('#camera-image').src=url;
    if(previous)URL.revokeObjectURL(previous);
    const at=Number(responseImage.headers.get('X-Snapshot-At'));
    const failed=Number(responseImage.headers.get('X-Camera-Failed')) || 0;
    $('#camera-message').textContent='Quadro de '+new Date(at*1000).toLocaleTimeString('pt-BR')+
      (failed?' · '+failed+(failed===1?' canal sem nova captura':' canais sem nova captura'):'')+
      (refreshing?' · atualizando...':'');
  } catch(error) {
    if(tab==='cameras' && generation===cameraViewGeneration && $('#camera-message'))$('#camera-message').textContent=error.name==='AbortError'?'Conexão lenta. A última imagem foi mantida.':error.message;
  } finally {
    cameraBusy=false;
    clearTimeout(timeout);
    if(tab==='cameras' && !cameraConfigOpen && generation===cameraViewGeneration)scheduleCameras(delay);
  }
}
function renderCameras() {
  if(!cameraData)return;
  $('#cameras').innerHTML=`<div class="network-heading"><div><h2>Câmeras da casa</h2><p class="dim">Quadro com os quatro canais selecionados · atualização automática a cada 30 segundos</p></div><button class="btn" id="camera-settings">${cameraData.configured?'Configurar':'Conectar DVR'}</button></div>
    <div class="card" id="camera-preview"><div class="camera-frame"><img id="camera-image" alt="Quadro com os canais ${cameraData.channels.slice(0,4).join(', ')}"></div>
    <p class="dim" id="camera-message">${!cameraData.configured?'Cadastre o acesso ao DVR para carregar o quadro.':cameraData.paused?'Coleta pausada. Confira o acesso em Configurar.':'Preparando as quatro capturas...'}</p>
    <p class="dim">As quatro imagens são publicadas juntas. Quando um canal falha, sua última captura válida é mantida e sinalizada.</p></div>`;
  $('#camera-settings').onclick=cameraConfig;
}
function cameraConfig() {
  clearCameraPreview();
  cameraConfigOpen = true;
  const d = cameraData;
  $('#cameras').innerHTML = `<form class="form" id="camera-form"><div class="card"><h2>Conectar DVR Intelbras</h2>
    <label>IP local do DVR</label><input name="host" value="${esc(d.host)}" required>
    <label>Porta HTTP</label><input name="port" type="number" min="1" max="65535" value="${d.port}" required>
    <label>Usuário</label><input name="username" value="${esc(d.username)}" required autocomplete="off">
    <label>Senha do DVR</label><input name="password" type="password" autocomplete="new-password" placeholder="${d.configured?'Salva — deixe vazio para manter':'Senha usada para acessar o DVR'}"${d.configured?'':' required'}>
    <label>Até quatro canais, separados por vírgula</label><input name="channels" value="${d.channels.join(', ')}" placeholder="1, 2, 3, 4" required>
    <button class="btn" type="submit">Conectar</button> <button class="btn" type="button" id="camera-back">Voltar</button>
    ${d.configured?'<button class="btn" type="button" id="camera-disconnect">Desconectar</button>':''}<p role="status" id="camera-save-message"></p></div></form>`;
  const save=async disconnect=>{
    const form=$('#camera-form'), msg=$('#camera-save-message');
    const payload=Object.fromEntries(new FormData(form));
    if(disconnect)payload.disconnect=true;
    form.querySelectorAll('button').forEach(button=>button.disabled=true);
    msg.textContent='Salvando...';
    try {
      const result=await(await fetch('/api/camera/config',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(payload)})).json();
      if(!result.ok)throw Error(result.message);
      form.elements.password.value='';
      cameraData=result.settings;
      cameraConfigOpen=false;
      renderCameras();
      setTimeout(drawCameras,200);
    } catch(error){msg.textContent=error.message;form.querySelectorAll('button').forEach(button=>button.disabled=false);}
  };
  $('#camera-form').onsubmit=event=>{event.preventDefault();save(false);};
  $('#camera-back').onclick=()=>{cameraConfigOpen=false;renderCameras();setTimeout(drawCameras,200);};
  if($('#camera-disconnect'))$('#camera-disconnect').onclick=()=>save(true);
}
