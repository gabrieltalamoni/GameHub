let cameraData = null, cameraChannel = 0, cameraBusy = false, cameraConfigOpen = false, cameraObjectURL = null;
let cameraViewGeneration = 0;
function clearCameraPreview() {
  cameraViewGeneration++;
  if(cameraObjectURL) URL.revokeObjectURL(cameraObjectURL);
  cameraObjectURL=null;
}
async function drawCameras() {
  if (cameraBusy || cameraConfigOpen) return;
  cameraBusy = true;
  const requestGeneration = cameraViewGeneration;
  try {
    const response = await fetch('/api/camera');
    if (!response.ok) throw Error('Não foi possível consultar o Pi.');
    const data = await response.json();
    if (tab !== 'cameras' || cameraConfigOpen || requestGeneration !== cameraViewGeneration) return;
    cameraData = data;
    if (!cameraData.channels.includes(cameraChannel)) cameraChannel = cameraData.channels[0];
    if (!$('#camera-preview')) renderCameras();
    if (!cameraData.configured || cameraData.paused || document.hidden) return;
    const channel = cameraChannel;
    const generation = cameraViewGeneration;
    const image = await fetch('/api/camera/' + channel + '.jpg', {cache:'no-store'});
    if (!image.ok) {
      const error = await image.json();
      throw Error(error.message || 'Captura indisponível.');
    }
    const blob = await image.blob();
    if (tab !== 'cameras' || cameraConfigOpen || channel !== cameraChannel || generation !== cameraViewGeneration) return;
    const url = URL.createObjectURL(blob), previous = cameraObjectURL;
    cameraObjectURL = url;
    $('#camera-image').src = url;
    if (previous) URL.revokeObjectURL(previous);
    $('#camera-message').textContent = 'Captura de ' + new Date(Number(image.headers.get('X-Snapshot-At'))*1000).toLocaleTimeString('pt-BR');
  } catch (error) {
    if (tab === 'cameras' && requestGeneration === cameraViewGeneration && $('#camera-message')) $('#camera-message').textContent = error.message;
  } finally { cameraBusy = false; }
}
function renderCameras() {
  if (!cameraData) return;
  $('#cameras').innerHTML = `<div class="network-heading"><div><h2>Câmeras da casa</h2><p class="dim">Capturas do DVR Intelbras</p></div><button class="btn" id="camera-settings">${cameraData.configured?'Configurar':'Conectar DVR'}</button></div>
    <div class="card" id="camera-preview"><label for="camera-channel">Câmera</label><select id="camera-channel">${cameraData.channels.map(c=>`<option value="${c}"${c===cameraChannel?' selected':''}>Canal ${c}</option>`).join('')}</select>
    <div class="camera-frame"><img id="camera-image" alt="Captura da câmera selecionada"></div><p class="dim" id="camera-message">${!cameraData.configured?'Cadastre o acesso ao DVR para carregar a imagem.':cameraData.paused?'Coleta pausada. Confira o acesso em Configurar.':'Carregando captura...'}</p><p class="dim">Atualiza a cada 5 segundos enquanto esta aba está visível.</p></div>`;
  $('#camera-settings').onclick = cameraConfig;
  $('#camera-channel').onchange = () => {
    cameraChannel=Number($('#camera-channel').value);
    clearCameraPreview();
    $('#camera-image').removeAttribute('src');
    $('#camera-message').textContent='Carregando captura...';
    setTimeout(drawCameras,200);
  };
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
    <label>Canais, separados por vírgula</label><input name="channels" value="${d.channels.join(', ')}" placeholder="1, 2, 3, 4" required>
    <button class="btn" type="submit">Conectar</button> <button class="btn" type="button" id="camera-back">Voltar</button>
    ${d.configured?'<button class="btn" type="button" id="camera-disconnect">Desconectar</button>':''}<p role="status" id="camera-save-message"></p></div></form>`;
  $('#camera-back').onclick=()=>{cameraConfigOpen=false;renderCameras();drawCameras();};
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
      cameraChannel=cameraData.channels[0];
      renderCameras();
      setTimeout(drawCameras,200);
    } catch(error){msg.textContent=error.message;form.querySelectorAll('button').forEach(button=>button.disabled=false);}
  };
  $('#camera-form').onsubmit=event=>{event.preventDefault();save(false);};
  $('#camera-back').onclick=()=>{cameraConfigOpen=false;renderCameras();setTimeout(drawCameras,200);};
  if($('#camera-disconnect'))$('#camera-disconnect').onclick=()=>save(true);
}
