"use strict";
let serverReading = false, serverToken = "", serverSending = false;
const serverNode = id => document.getElementById("server-" + id);
async function drawServer() {
  if (serverReading || tab !== "servidor") return;
  serverReading = true;
  updateHdmi();
  try {
    const response = await fetch("/api/system/health", {cache:"no-store", signal:AbortSignal.timeout(8000)});
    if (!response.ok) throw Error();
    const h = await response.json();
    const gib = bytes => (bytes / 1073741824).toLocaleString("pt-BR", {maximumFractionDigits:1}) + " GiB";
    const flags = h.power_flags;
    const energy = flags == null ? "Sem leitura" : flags & 1 ? "Tensão baixa agora" :
      flags & 65536 ? "Normal agora · houve tensão baixa desde o boot" : "Normal";
    const fields = [
      ["GameHub", h.server_version || "Versão anterior"],
      ["Tempo ligado", h.uptime == null ? "Sem leitura" : Math.floor(h.uptime / 3600) + " h " + Math.floor(h.uptime / 60) % 60 + " min"],
      ["Temperatura", h.temperature == null ? "Sem leitura" : h.temperature.toLocaleString("pt-BR") + " °C"],
      ["Memória disponível", h.ram_available == null || !h.ram_total ? "Sem leitura" : gib(h.ram_available) + " de " + gib(h.ram_total)],
      ["Disco livre", gib(h.disk_free) + " de " + gib(h.disk_total)],
      ["Alimentação", energy],
      ["Carga (1/5/15 min)", h.load ? h.load.join(" · ") : "Sem leitura"],
      ["Backup", h.backup && h.backup.known ? "há " + h.backup.age_hours + " h" : "Ainda sem registro"],
      ["Integrações com erro", (h.integrations || []).filter(i => i.configured && !i.ok).map(i => i.platform).join(", ") || "Nenhuma"],
      ["Alertas", (h.alerts || []).map(a => a.text).join(" ") || "Nenhum"]
    ];
    serverNode("health").replaceChildren(...fields.flatMap(([key,value]) => {
      const dt = document.createElement("dt"), dd = document.createElement("dd");
      dt.textContent = key; dd.textContent = value; return [dt,dd];
    }));
    await drawBluetooth();
    serverToken = h.can_reboot ? h.token : "";
  } catch {
    serverToken = "";
    serverNode("health").textContent = "Diagnóstico indisponível. Aguardando conexão com o Pi.";
  } finally {
    serverReading = false;
    serverNode("reboot").disabled = !serverToken || serverSending;
  }
}
let hdmiBusy = false;
const hdmiButton = serverNode("hdmi-action");
const hdmiStatus = serverNode("hdmi-status");
async function updateHdmi(target) {
  if (hdmiBusy) return;
  const writing = typeof target === "boolean";
  hdmiBusy = true;
  if (writing) {
    hdmiButton.disabled = true;
    hdmiStatus.textContent = target ? "Ligando HDMI…" : "Desligando HDMI…";
  }
  try {
    const options = {cache:"no-store", signal:AbortSignal.timeout(9000)};
    if (writing) {
      options.method = "POST";
      options.headers = {"Content-Type":"application/json"};
      options.body = JSON.stringify({on:target});
    }
    const response = await fetch("/api/system/hdmi", options);
    const data = await response.json();
    if (!response.ok || typeof data.on !== "boolean") {
      throw new Error(data.message || "HDMI indisponível.");
    }
    hdmiStatus.dataset.on = String(data.on);
    hdmiStatus.textContent = data.on ? "HDMI ligado" : "HDMI desligado · Servidor online";
    hdmiButton.textContent = data.on ? "Desligar HDMI" : "Ligar HDMI";
    hdmiButton.onclick = () => updateHdmi(!data.on);
  } catch (error) {
    delete hdmiStatus.dataset.on;
    hdmiStatus.textContent = error.name === "Error" ? error.message : "Sem confirmação do Pi.";
    hdmiButton.textContent = "Consultar HDMI";
    hdmiButton.onclick = () => updateHdmi();
  } finally {
    hdmiButton.disabled = false;
    hdmiBusy = false;
  }
}

async function serverAction(reboot) {
  if (serverSending || (reboot && (!serverToken || !confirm("Reiniciar o Raspberry Pi agora? O GameHub ficará indisponível durante a inicialização.")))) return;
  serverSending = true;
  serverNode("sync").disabled = serverNode("reboot").disabled = true;
  try {
    const response = await fetch(reboot ? "/api/system/reboot" : "/api/refresh", {
      method:"POST", headers:{"Content-Type":"application/json"},
      body:JSON.stringify(reboot ? {confirmed:true, token:serverToken} : {}), signal:AbortSignal.timeout(10000)
    });
    const result = await response.json();
    serverNode("message").textContent = result.message || (response.ok && result.ok ? "Sincronização solicitada." : "Pedido recusado.");
  } catch { serverNode("message").textContent = "Sem confirmação do servidor. Atualize o diagnóstico antes de repetir."; }
  finally {
    serverSending = false;
    if (reboot) serverToken = "";
    serverNode("sync").disabled = false;
    serverNode("reboot").disabled = !serverToken;
  }
}
serverNode("read").onclick = drawServer;
serverNode("sync").onclick = () => serverAction(false);
serverNode("reboot").onclick = () => serverAction(true);
setInterval(() => { if (!document.hidden && tab === "servidor") drawServer(); }, 30000);

async function drawReport() {
  try {
    const r = await fetch("/api/report", {cache:"no-store", signal:AbortSignal.timeout(8000)});
    if (!r.ok) throw Error();
    const d = await r.json(), e = d.energy || {};
    const fields = [
      ["Consumo hoje", e.today_kwh == null ? "Sem leitura" : e.today_kwh + " kWh"],
      ["Consumo 7 dias", e.kwh_7d + " kWh"],
      ["Consumo 15 dias", e.kwh_15d + " kWh"],
      ...(d.temperatures || []).map(t => [t.name, "mín " + t.min_15d + "° · máx " + t.max_15d + "° (15 dias)"])
    ];
    serverNode("report").replaceChildren(...fields.flatMap(([k,v]) => {
      const dt = document.createElement("dt"), dd = document.createElement("dd");
      dt.textContent = k; dd.textContent = v; return [dt,dd];
    }));
  } catch { serverNode("report").textContent = "Relatório indisponível."; }
}
serverNode("report-read").onclick = drawReport;

// Token de comando (token.js): salvar/remover neste navegador, sem nunca
// exibir o valor salvo. Sem token, os comandos vão como hoje.
function drawCmdToken() {
  serverNode("cmdtoken-status").textContent = GameHubToken.has()
    ? "Token salvo neste navegador (valor oculto)."
    : "Nenhum token salvo: os comandos vão sem token, como hoje.";
}
serverNode("cmdtoken-save").onclick = () => {
  const input = serverNode("cmdtoken-input");
  if (!input.value.trim()) {
    serverNode("cmdtoken-status").textContent = "Cole o token antes de salvar.";
    return;
  }
  GameHubToken.save(input.value);
  input.value = "";
  drawCmdToken();
};
serverNode("cmdtoken-remove").onclick = () => {
  GameHubToken.remove();
  serverNode("cmdtoken-input").value = "";
  drawCmdToken();
};
drawCmdToken();

async function drawBluetooth() {
  const view=serverNode("bluetooth");
  try {
    const r=await fetch("/api/system/bluetooth",{cache:"no-store",signal:AbortSignal.timeout(5000)});
    if(!r.ok)throw Error();
    const d=await r.json();
    const modes={compatibility:"Compatibilidade",performance:"Desempenho",multiple:"Múltiplos adaptadores"};
    const lines=[modes[d.mode]+(d.fallback?" · retorno de segurança":""), "iPixel · "+d.pixel.status];
    lines.push("Conexões BlueZ · "+(d.connected_addresses?.join(", ") || (d.connected_addresses?"nenhuma":"sem leitura")));
    for(const e of d.kernel_events.slice(-3))lines.push(new Date(e.at*1000).toLocaleTimeString()+" · "+e.event);
    for(const strip of d.strips)lines.push("SP110E · "+strip.name);
    for(const a of Object.values(d.adapters)){
      lines.push(a.hci+" · "+(a.manufacturer||a.vendor)+" "+a.product+" · "+a.address,a.port);
      const l=d.lanes[a.identity];
      if(l){
        lines.push(l.active?"Executando "+l.active.device+" · "+l.active.operation:"Rádio livre");
        for(const t of l.waiting)lines.push("Aguardando "+t.device+" · "+t.seconds+" s");
        lines.push("Sucesso "+(l.success??"—")+"% · ocupação "+l.occupancy+"% · espera média "+(l.mean_wait??"—")+" s");
        if(l.last_error)lines.push("Último erro · "+l.last_error);
      }
    }
    const present=new Set(Object.values(d.adapters).map(a=>a.identity));
    for(const key of Object.keys(d.lanes))if(!present.has(key))lines.push("Adaptador indisponível · "+key);
    if(!present.size)lines.push("Nenhum adaptador disponível");
    for(const [name,m] of Object.entries(d.metrics)){
      let line=name+" · retentativas "+m.retries+" · quedas observadas "+m.disconnects;
      if(m.avg_connect!=null)line+=" · conexão média "+m.avg_connect+" s";
      if(m.transfers)line+=" · GIFs "+m.transfers+" / "+m.bytes+" bytes em "+m.transfer_seconds.toFixed(1)+" s";
      lines.push(line);
    }
    for(const bar of d.jbl.power_results||[])lines.push("JBL "+(bar.serial||bar.id||"ausente")+" · "+(bar.ok?"comando aceito":"resultado não confirmado"));
    for(const e of d.events.slice(-6))lines.push(new Date(e.at*1000).toLocaleTimeString()+" · "+e.device+" · "+e.event+" · "+(e.result||"")+(e.bytes?" "+e.bytes+" bytes":"")+(e.seconds!=null?" "+e.seconds.toFixed(2)+" s":""));
    view.textContent=lines.join("\n");
  } catch {view.textContent="Diagnóstico Bluetooth indisponível.";}
}

// OTA da Guition pelo navegador: o token salvo (token.js) vai no POST;
// sem token salvo o Pi recusa, como deve ser neste caminho.
let otaPolling = false;
async function drawOta() {
  try {
    const r = await fetch("/api/system/guition-ota", {cache:"no-store", signal:AbortSignal.timeout(8000)});
    if (!r.ok) throw Error();
    const d = await r.json(), job = d.job;
    let text;
    if (job && (job.phase === "enviando" || job.phase === "aguardando")) {
      text = (job.message || "Enviando…") + " " + job.progress + "%";
      if (!otaPolling) { otaPolling = true;
        const timer = setInterval(async () => {
          await drawOta();
          const status = serverNode("ota-status").textContent;
          if (!status.includes("%") || status.includes("100%")) { clearInterval(timer); otaPolling = false; }
        }, 2000); }
    } else if (job && job.phase === "concluido") text = "OTA concluída: " + job.message;
    else if (job && job.phase === "erro") text = "OTA falhou: " + job.error;
    else if (!d.available) text = "Indisponível: " + (d.reasons || []).join(" ");
    else text = "Pronto. Limite de " + Math.round(d.max_bytes/1048576) + " MiB" +
      (GameHubToken.has() ? "." : " — salve o token de comando abaixo antes de enviar.");
    serverNode("ota-status").textContent = text;
    serverNode("ota-send").disabled = !d.available || !!(job && (job.phase === "enviando" || job.phase === "aguardando"));
  } catch { serverNode("ota-status").textContent = "Estado do OTA indisponível."; }
}
serverNode("ota-send").onclick = async () => {
  const file = serverNode("ota-file").files[0];
  if (!file) { serverNode("ota-status").textContent = "Escolha o arquivo .bin primeiro."; return; }
  if (!confirm("Enviar " + file.name + " para a Guition agora? A placa vai gravar e reiniciar.")) return;
  const form = new FormData();
  form.append("firmware", file);
  serverNode("ota-send").disabled = true;
  serverNode("ota-status").textContent = "Enviando ao Pi…";
  try {
    const r = await fetch("/api/system/guition-ota", {method:"POST", body:form,
      signal:AbortSignal.timeout(120000)});
    const out = await r.json();
    serverNode("ota-status").textContent = out.message || (r.ok ? "Envio iniciado." : "Envio recusado.");
  } catch { serverNode("ota-status").textContent = "Sem confirmação do Pi. Verifique o estado antes de repetir."; }
  drawOta();
};
drawOta();
