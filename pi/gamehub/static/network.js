// GameHub: consulta apenas o cache do Pi; o roteador é lido em segundo plano.
let networkData = null, networkLoading = false, networkConfigOpen = false;
let networkSort = "usage";
try {
  const savedSort = localStorage.getItem("gh_network_sort");
  if (["usage", "traffic"].includes(savedSort)) networkSort = savedSort;
} catch (error) {}
function networkSortValue(device) {
  const valid = value => typeof value === "number" && Number.isFinite(value) && value >= 0;
  if (networkSort === "traffic") return valid(device.traffic_bytes) ? device.traffic_bytes : null;
  const rates = [device.download_bytes_per_second, device.upload_bytes_per_second].filter(valid);
  return rates.length ? rates.reduce((sum, rate) => sum + rate, 0) : null;
}
function networkSortedDevices(devices) {
  return [...devices].sort((a, b) => {
    const left = networkSortValue(a), right = networkSortValue(b);
    if (left == null && right != null) return 1;
    if (right == null && left != null) return -1;
    return (right ?? 0) - (left ?? 0) || String(a.name).localeCompare(String(b.name), "pt-BR") || String(a.mac).localeCompare(String(b.mac));
  });
}
const networkNodeStatus = value => ({ connected: "Conectado", disconnected: "Desconectado", online: "Conectado", offline: "Desconectado" }[value] || "Estado indisponível");
const networkRate = value => value == null ? "Indisponível" : (value * 8 / 1000000).toLocaleString("pt-BR", { maximumFractionDigits: 2 }) + " Mbps";
const networkBytes = value => {
  if (value == null) return "Indisponível";
  const units = ["B", "KiB", "MiB", "GiB", "TiB"];
  let index = 0;
  while (value >= 1024 && index < units.length - 1) { value /= 1024; index++; }
  return value.toLocaleString("pt-BR", { maximumFractionDigits: 2 }) + " " + units[index];
};
async function drawNetwork() {
  const target = $("#network");
  if (!target || networkLoading) return;
  networkLoading = true;
  try {
    const response = await fetch("/api/network");
    if (!response.ok) throw Error();
    networkData = await response.json();
    if (tab !== "network") return;
    if (networkConfigOpen) return;
    renderNetwork();
  } catch (error) {
    if (tab === "network" && !networkConfigOpen) target.innerHTML = `<div class="card"><h2>Rede</h2><p>Não foi possível consultar o Pi.</p><button class="btn" onclick="drawNetwork()">Tentar novamente</button></div>`;
  } finally { networkLoading = false; }
}
function networkConfig() {
  networkConfigOpen = true;
  const d = networkData || {};
  $("#network").innerHTML = `<form class="form" id="network-form"><div class="card"><h2>Conectar ao AX53</h2>
    <p>O AX53 consulta também os aparelhos ligados ao EX511 da malha.</p>
    <label>IP do AX53</label><input name="host" value="${esc(d.host || "192.168.3.1")}" required autocomplete="off">
    <label>Senha local de administração do roteador</label><input type="password" name="password" autocomplete="new-password" placeholder="${d.configured ? "Salva — deixe vazio para manter" : "Senha usada no painel do AX53"}" ${d.configured ? "" : "required"}>
    <p class="dim">Use a senha local do painel. A senha fica guardada no Pi e não volta para a página.</p>
    <button class="btn" type="submit">Conectar</button> <button class="btn" type="button" id="network-back">Voltar</button>
    ${d.configured ? '<button class="btn" type="button" id="network-disconnect">Desconectar</button>' : ''}<p id="network-message" role="status"></p></div></form>`;
  $("#network-back").onclick = () => { networkConfigOpen = false; renderNetwork(); };
  const save = async disconnect => {
    const form = $("#network-form"), message = $("#network-message");
    const payload = Object.fromEntries(new FormData(form));
    if (disconnect) payload.disconnect = true;
    message.textContent = "Salvando...";
    form.querySelectorAll("button").forEach(button => button.disabled = true);
    try {
      const response = await fetch("/api/network/config", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(payload) });
      const result = await response.json();
      if (!result.ok) throw Error(result.message || "Não foi possível salvar.");
      form.elements.password.value = "";
      networkConfigOpen = false;
      networkData = null;
      await drawNetwork();
    } catch (error) {
      message.textContent = error.message;
      form.querySelectorAll("button").forEach(button => button.disabled = false);
    }
  };
  $("#network-form").onsubmit = event => { event.preventDefault(); save(false); };
  if ($("#network-disconnect")) $("#network-disconnect").onclick = () => save(true);
}
function renderNetwork() {
  const d = networkData;
  if (!d) return;
  const devices = networkSortedDevices(d.devices || []), nodes = d.nodes || [];
  $("#network").innerHTML = `<div class="network-heading"><div><h2>Rede da casa</h2><p class="dim">AX53 + EX511 · leitura a cada minuto</p></div><button class="btn" id="network-settings">${d.configured ? "Configurar" : "Conectar roteador"}</button></div>
    <div class="card"><b>${!d.configured ? "Conecte o AX53 para carregar os aparelhos" : d.busy ? "Consultando o roteador..." : d.paused ? "Coleta pausada — confira o acesso" : d.stale ? "Leitura indisponível" : "Rede atualizada"}</b>
    ${d.error ? `<p role="status">${esc(d.error)}</p>` : ''}${d.at ? `<p class="dim">Última leitura: ${esc(new Date(d.at * 1000).toLocaleString("pt-BR"))}${d.stale ? " · dados anteriores" : ''}</p>` : ''}</div>
    ${d.at ? `<div class="network-summary"><div class="card"><h3>${devices.length}</h3><p>Aparelhos conectados</p></div><div class="card"><h3>${nodes.length || "—"}</h3><p>Pontos da malha informados</p></div><div class="card"><h3>${d.cpu_percent == null ? "—" : d.cpu_percent + "%"}</h3><p>Uso do processador</p></div><div class="card"><h3>${d.memory_percent == null ? "—" : d.memory_percent + "%"}</h3><p>Uso de memória</p></div></div>` : ''}
    ${nodes.length ? `<div class="network-nodes">${nodes.map(n => `<div class="card"><h3>${esc(n.name || n.model || "Ponto mesh")}</h3><p>${esc(n.model)} · ${n.role === "main_router" ? "Principal" : "Ponto mesh"}</p><p class="dim">${esc(n.ip)} · ${esc(networkNodeStatus(n.status))}</p></div>`).join("")}</div>` : ''}
    ${devices.length ? `<div class="card"><h3>Aparelhos</h3><div class="network-order"><label for="network-sort">Ordenar por</label><select id="network-sort"><option value="usage"${networkSort === "usage" ? " selected" : ""}>Maior uso atual (download + upload)</option><option value="traffic"${networkSort === "traffic" ? " selected" : ""}>Maior tráfego acumulado</option></select><span class="dim">Do maior para o menor</span></div><div class="network-table"><table><thead><tr><th>Aparelho</th><th>Conexão</th><th>Roteador</th><th>Download</th><th>Upload</th><th>Tráfego acumulado informado</th></tr></thead><tbody>${devices.map(device => `<tr><td><b>${esc(device.name)}</b><br><span class="dim">${esc(device.ip)}<br>${esc(device.mac)}</span></td><td>${esc(device.connection)}</td><td>${esc(device.ap || "Indisponível")}</td><td>${networkRate(device.download_bytes_per_second)}</td><td>${networkRate(device.upload_bytes_per_second)}</td><td>${networkBytes(device.traffic_bytes)}</td></tr>`).join("")}</tbody></table></div><p class="dim">O período e a reinicialização dos contadores dependem do roteador. “Indisponível” indica que ele não forneceu a leitura.</p></div>` : ''}
    ${d.firmware?.model ? `<p class="dim">${esc(d.firmware.model)} · ${esc(d.firmware.hardware)} · ${esc(d.firmware.version)}</p>` : ''}`;
  $("#network-settings").onclick = networkConfig;
  const sortControl = $("#network-sort");
  if (sortControl) sortControl.onchange = () => {
    networkSort = sortControl.value;
    try { localStorage.setItem("gh_network_sort", networkSort); } catch (error) {}
    renderNetwork();
    $("#network-sort").focus({ preventScroll: true });
  };
}
