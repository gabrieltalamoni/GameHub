let consoleBusy = false, consoleMessage = "", consoleError = false;
const consoleEscape = value => String(value ?? "").replace(/[&<>"']/g, ch => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[ch]));

async function consoleAction(console, action, extra = {}) {
  if (consoleBusy) return;
  if (action === "sleep" && !confirm(console === "ps5" ? "Colocar o PS5 em repouso? Isso encerra a sessão em andamento." : "Desligar o Xbox? Isso encerra a sessão em andamento.")) return;
  consoleBusy = true;
  consoleMessage = "Aguardando o console...";
  consoleError = false;
  document.querySelectorAll("#consoles button").forEach(b => b.disabled = true);
  document.querySelector("#console-message").textContent = consoleMessage;
  try {
    const response = await fetch("/api/consoles", {method:"POST", headers:{"Content-Type":"application/json"}, body:JSON.stringify({console, action, ...extra})});
    const result = await response.json();
    consoleMessage = result.message || "";
    consoleError = !result.ok;
  } catch (_) {
    consoleMessage = "A conexão caiu. Confira o estado antes de repetir o comando.";
    consoleError = true;
  } finally {
    consoleBusy = false;
    await drawConsoles();
  }
}

async function drawConsoles() {
  const root = document.getElementById("consoles");
  if (consoleBusy || root.contains(document.activeElement) && document.activeElement.tagName === "INPUT") return;
  let data;
  try { data = await (await fetch("/api/consoles")).json(); }
  catch (_) { root.innerHTML = '<div class="ctl"><p>Sem conexão com o Pi.</p></div>'; return; }
  const ps = data.ps5, xb = data.xbox;
  const power = item => ({on:"Ligado",standby:"Em repouso",off:"Desligado",unknown:"Estado desconhecido"}[item.power]);
  root.innerHTML = `<div class="ctl"><h2>Seus consoles</h2>
    <p id="console-message" role="status" style="color:var(${consoleError ? '--err' : '--ok'})">${consoleEscape(consoleMessage)}</p>
    <div class="lamp"><h3>${consoleEscape(ps.name)}</h3><p>${power(ps)}${ps.host ? ' · '+consoleEscape(ps.host) : ''}</p>
      ${ps.err ? `<p class="console-error">${consoleEscape(ps.err)}</p>` : ''}
      <div class="pcbtns"><button data-c="ps5" data-a="discover">Procurar PS5</button><button data-c="ps5" data-a="refresh">Atualizar estado</button>
      ${ps.paired ? `<button data-c="ps5" data-a="wake" ${ps.can_wake ? '' : 'disabled'}>Ligar</button><button data-c="ps5" data-a="sleep" ${ps.can_sleep ? '' : 'disabled'}>Repouso</button>` : ''}</div>
      ${!ps.paired && ps.configured ? `<p>Abra no PS5: <b>Configurações → Sistema → Uso remoto → Vincular dispositivo</b>.</p>
        <div class="console-pair"><input id="ps5-pin" type="password" inputmode="numeric" maxlength="8" autocomplete="off" placeholder="PIN de 8 dígitos" aria-label="PIN do PS5"><button id="ps5-pair">Parear</button></div>
        <small class="dim">Usa a mesma conta PSN já cadastrada. O código fica somente nesta solicitação.</small>` : ''}
      ${ps.paired ? `<details><summary>Código de acesso do usuário</summary><input id="ps5-passcode" type="password" inputmode="numeric" maxlength="4" autocomplete="off" placeholder="Somente se o PS5 exigir"></details>` : ''}
    </div>
    <div class="lamp"><h3>${consoleEscape(xb.name)}</h3><p>${power(xb)}</p>
      ${xb.err ? `<p class="console-error">${consoleEscape(xb.err)}</p>` : ''}
      ${!xb.authenticated ? `<p>Conecte sua conta Microsoft pelo aplicativo GameHub do Windows. O login acontece no site da Microsoft.</p>` : `<p class="dim">Conta Microsoft conectada</p>`}
      ${xb.devices.length > 1 ? `<select id="xbox-select">${xb.devices.map(d=>`<option value="${consoleEscape(d.id)}">${consoleEscape(d.name)} (${consoleEscape(d.type)})</option>`).join('')}</select><button id="xbox-choose">Usar este Xbox</button>` : ''}
      <div class="pcbtns"><button data-c="xbox" data-a="refresh">Atualizar estado</button><button data-c="xbox" data-a="wake" ${xb.can_wake ? '' : 'disabled'}>Ligar</button><button data-c="xbox" data-a="sleep" ${xb.can_sleep ? '' : 'disabled'}>Desligar</button></div>
      <small class="dim">Ative Recursos remotos e use Suspensão. O estado informado pela Microsoft pode demorar a refletir os comandos.</small>
    </div></div>`;
  root.querySelectorAll('[data-c]').forEach(button => button.onclick = () => {
    const passcode = document.getElementById('ps5-passcode')?.value || '';
    consoleAction(button.dataset.c, button.dataset.a, {passcode});
  });
  document.getElementById('ps5-pair')?.addEventListener('click', () => consoleAction('ps5','pair',{pin:document.getElementById('ps5-pin').value}));
  document.getElementById('xbox-choose')?.addEventListener('click', () => consoleAction('xbox','select',{id:document.getElementById('xbox-select').value}));
}
setInterval(() => { if (document.getElementById('consoles').classList.contains('on')) drawConsoles(); }, 5000);
