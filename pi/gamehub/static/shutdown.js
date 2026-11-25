"use strict";
let shutdownSending = false, shutdownFeedback = "";
const shutdownSelected = new Set();
const shutdownLabels = {pending: 'Aguardando', running: 'Em andamento', sent: 'Enviado', done: 'Confirmado', scheduled: 'Agendado', canceled: 'Cancelado', failed: 'Pendente'};
function drawShutdown() {
  const state = S.shutdown, root = document.querySelector('#shutdown');
  if (!state) { root.innerHTML = '<h2>Cenas e energia</h2><p>Aguardando conexão com o Pi...</p>'; return; }
  const plan = state.plan || [], groups = state.groups || [], job = state.job;
  for (const key of shutdownSelected) if (!plan.some(item => item.id === key)) shutdownSelected.delete(key);
  const names = targets => targets.map(key => plan.find(item => item.id === key)?.name).filter(Boolean).join(' · ');
  const selected = plan.filter(item => shutdownSelected.has(item.id));
  const ready = selected.length && selected.every(item => item.can_start !== false) && state.can_select !== false;
  const readyOn = selected.length && selected.every(item => item.can_on === true) && state.can_select !== false;
  root.innerHTML = `<h2>Cenas e energia</h2>
    <div class="card"><h3>Cenas · ligar e desligar</h3><p>Escolha a metade Ligar ou Desligar para atuar nos aparelhos da cena.</p>
      <div class="shutdown-scenes">${groups.map(group => `<div class="shutdown-scene">
        <h4>${esc(group.name)}</h4><div class="scene-halves">
        <button data-shutdown-scene-on="${esc(group.id)}" ${shutdownSending || !group.can_on ? 'disabled' : ''}>Ligar</button>
        <button data-shutdown-scene="${esc(group.id)}" ${shutdownSending || !group.can_start ? 'disabled' : ''}>Desligar</button></div>
        <p class="dim">${esc(names(group.targets))}</p></div>`).join('')}</div>
      <p class="dim">PS5: repouso. Xbox: conforme o modo de energia. PC: desligamento completo em 60 s, com cancelamento.</p></div>
    <div class="card"><h3>Escolher aparelhos</h3><p>Combine TV com um único console ou marque outra combinação.</p>
      ${plan.map(item => `<label class="shutdown-choice"><input type="checkbox" data-shutdown-target="${esc(item.id)}"
        ${shutdownSelected.has(item.id) ? 'checked' : ''} ${shutdownSending || (item.can_start === false && !item.can_on) || state.can_select === false ? 'disabled' : ''}>
        <span><b>${esc(item.name)}</b> · ${esc(item.mode)}<br><span class="dim">${esc(item.retry_after ? 'Aguarde ' + item.retry_after + ' s antes de repetir.' : item.reason || 'Pronto')}</span></span></label>`).join('')}
      <div class="scene-halves"><button data-shutdown-selected-on ${shutdownSending || !readyOn ? 'disabled' : ''}>Ligar selecionados</button>
      <button data-shutdown-selected ${shutdownSending || !ready ? 'disabled' : ''}>Desligar selecionados${selected.length ? ' (' + selected.length + ')' : ''}</button></div></div>
    <div class="card"><h3>Desligar tudo</h3><p>Inclui todas as luzes integradas com comando seguro, a TV, os consoles e o PC.</p>
      <button data-shutdown-start ${shutdownSending || !state.can_start ? 'disabled' : ''}>⏻ Desligar tudo</button>
      ${job?.can_cancel_pc ? '<button data-shutdown-cancel>Cancelar desligamento do PC</button>' : ''}
      ${shutdownFeedback ? `<p role="status">${esc(shutdownFeedback)}</p>` : ''}
      ${job ? `<p role="status"><b>${esc(job.name || 'Desligamento')}</b> · ${esc(job.message)}</p>` : ''}</div>
    ${job ? `<div class="card"><h3>Resultado por aparelho</h3>${job.steps.map(item => `<p><b>${esc(item.name)}</b> · ${esc(item.mode)}<br>
      <span class="dim">${esc((shutdownLabels[item.state] || item.state) + ': ' + item.message)}</span></p>`).join('')}</div>` : ''}
    <div class="card"><h3>Fora das cenas de desligamento</h3>${state.excluded.map(item => `<p class="dim">${esc(item)}</p>`).join('')}</div>`;
  root.querySelectorAll('[data-shutdown-target]').forEach(input => input.onchange = () => {
    if (input.checked) shutdownSelected.add(input.dataset.shutdownTarget); else shutdownSelected.delete(input.dataset.shutdownTarget);
    drawShutdown();
  });
  root.querySelectorAll('[data-shutdown-scene]').forEach(button => button.onclick = () => {
    const group = groups.find(item => item.id === button.dataset.shutdownScene);
    if (group) requestShutdown({scene: group.id}, group.name, group.targets);
  });
  root.querySelectorAll('[data-shutdown-scene-on]').forEach(button => button.onclick = () => {
    const group = groups.find(item => item.id === button.dataset.shutdownSceneOn);
    if (group) requestShutdown({scene: group.id}, group.name, group.targets, 'on');
  });
  root.querySelector('[data-shutdown-start]').onclick = () => requestShutdown({}, 'Desligar tudo', plan.map(item => item.id));
  root.querySelector('[data-shutdown-selected]').onclick = () => {
    if (ready) requestShutdown({targets: selected.map(item => item.id)}, 'Aparelhos selecionados', selected.map(item => item.id));
  };
  root.querySelector('[data-shutdown-selected-on]').onclick = () => {
    if (readyOn) requestShutdown({targets: selected.map(item => item.id)}, 'Aparelhos selecionados', selected.map(item => item.id), 'on');
  };
  const cancel = root.querySelector('[data-shutdown-cancel]');
  if (cancel) cancel.onclick = () => sendShutdown('/api/shutdown/cancel-pc', {job_id: job.job_id});
}
async function requestShutdown(selection, name, targets, intent = 'off') {
  if (shutdownSending) return;
  const rows = (S.shutdown.plan || []).filter(item => targets.includes(item.id));
  let message = (intent === 'on' ? 'Ligar: ' : 'Desligar: ') + name + '?\n\n' + rows.map(item => item.name + ' — ' + (intent === 'on' ? item.on_mode || 'Ligar' : item.mode)).join('\n');
  if (intent === 'off' && targets.includes('pc')) message += '\n\nSalve seu trabalho. O PC desligará em 60 segundos após receber o pedido.';
  if (!confirm(message)) return;
  await sendShutdown('/api/shutdown/jobs', {confirmed: true, ...selection, ...(intent === 'on' ? {intent: 'on'} : {})});
}
async function sendShutdown(path, payload) {
  shutdownSending = true;
  shutdownFeedback = "";
  drawShutdown();
  try {
    const response = await fetch(path, {method: 'POST', headers: {'Content-Type': 'application/json'}, body: JSON.stringify(payload)});
    const result = await response.json();
    shutdownFeedback = result.ok && path.endsWith('/jobs') ? "" : result.message || 'Pedido não confirmado.';
    S.shutdown = await (await fetch('/api/shutdown')).json();
  } catch (_) { shutdownFeedback = 'Resultado não confirmado. Confira os aparelhos antes de repetir.'; }
  finally { shutdownSending = false; if (tab === 'shutdown') drawShutdown(); }
}
