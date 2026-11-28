// GameHub · Casa - tela enxuta para a TV: só a casa, sem jogos.
// SPDX-License-Identifier: GPL-3.0-or-later
"use strict";

const $ = q => document.querySelector(q);
const esc = s => String(s ?? "").replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
const nf = v => Number(v).toLocaleString("pt-BR", { minimumFractionDigits: 1, maximumFractionDigits: 1 });
const hhmm = t => t ? new Date(t * 1000).toLocaleTimeString("pt-BR", { hour: "2-digit", minute: "2-digit" }) : "";
const money = v => "R$ " + Number(v || 0).toLocaleString("pt-BR", { minimumFractionDigits: 2, maximumFractionDigits: 2 });
const DOW = ["Dom", "Seg", "Ter", "Qua", "Qui", "Sex", "Sáb"];

let S = {}, version = -1, updatedAt = 0;

// Azul (frio) → verde → âmbar → vermelho (quente)
function tcol(t) {
  const stops = [[12, [90, 160, 255]], [20, [80, 210, 200]], [25, [120, 220, 120]], [29, [255, 190, 70]], [34, [255, 90, 70]]];
  if (t <= stops[0][0]) return `rgb(${stops[0][1]})`;
  for (let i = 1; i < stops.length; i++) if (t <= stops[i][0]) {
    const [a, ca] = stops[i - 1], [b, cb] = stops[i], k = (t - a) / (b - a);
    return `rgb(${ca.map((c, j) => Math.round(c + (cb[j] - c) * k))})`;
  }
  return `rgb(${stops[stops.length - 1][1]})`;
}

function clock() {
  const d = new Date();
  $("#time").textContent = d.toLocaleTimeString("pt-BR", { hour: "2-digit", minute: "2-digit" });
  const date = d.toLocaleDateString("pt-BR", { weekday: "long", day: "2-digit", month: "long" });
  $("#date").textContent = date.charAt(0).toUpperCase() + date.slice(1);
}

function clima(W) {
  if (!W || !W.ok) return `<div class="glass clima"><div class="label">Clima</div>
    <div class="empty">${esc(W?.err || "Sem previsão agora")}</div></div>`;
  const days = (W.days || []).slice(0, 3).map((d, i) => `<div>
      <span>${i === 0 ? "Hoje" : i === 1 ? "Amanhã" : DOW[new Date(d.date + "T12:00").getDay()]}</span>
      <i>${d.icon}</i><b>${Math.round(d.max)}°</b><small>${Math.round(d.min)}°</small>
      ${d.rain ? `<em>💧${d.rain}%</em>` : ""}</div>`).join("");
  return `<div class="glass clima"><div class="now"><span class="ic">${W.now.icon}</span>
      <div><b>${nf(W.now.temp)}°</b><small>${esc(W.now.text)} · ${esc(W.city)}</small></div></div>
    <div class="days">${days}</div></div>`;
}

function temperaturas(H) {
  const temps = H.filter(x => x.kind === "temp");
  const list = temps.length ? temps.map(x => `<div class="tcard${x.online ? "" : " off"}" style="--t:${tcol(x.temp)}">
      <div class="nm ell">${esc(x.name)}</div>
      <div class="tv"><b>${nf(x.temp)}</b><span>°C</span></div>
      <div class="mm"><span>↓ <b>${nf(x.min)}°</b> ${hhmm(x.min_at)}</span><br>
        <span>↑ <b>${nf(x.max)}°</b> ${hhmm(x.max_at)}</span></div></div>`).join("")
    : `<div class="empty">Nenhum sensor de temperatura escolhido.</div>`;
  return `<div class="glass temps"><div class="label">Temperatura da casa</div><div class="list">${list}</div></div>`;
}

function energia(E, H) {
  const plugs = H.filter(x => x.kind === "plug");
  const kwh = E?.today_kwh ?? plugs.reduce((s, x) => s + (x.kwh || 0), 0);
  const cost = E?.today_cost ?? kwh * (S.tarifa || 0);
  const wNow = plugs.reduce((s, x) => s + (x.online ? x.w || 0 : 0), 0);
  const tar = S.tarifa || 0;
  const recorded = E ? E.today_has_data : plugs.some(x => x.online && typeof x.kwh === "number");
  return `<div class="glass energia"><div class="label">Energia hoje</div>
    <div class="big"><b>${recorded ? nf(kwh) : "—"}</b><span>kWh</span></div>
    <div class="sub">${recorded ? (tar ? money(cost) : "sem tarifa configurada") : "Sem registro hoje"}${plugs.length ? ` · <b>${Math.round(wNow).toLocaleString("pt-BR")} W</b> agora` : ""}</div></div>`;
}

function luzes(L) {
  const names = L.slice(0, 4).map(l => esc(l.name)).join(" · ");
  return `<div class="glass luzes"><div class="label">Luzes acesas</div>
    <div class="big"><b>${L.length}</b><span>${L.length === 1 ? "ambiente" : "ambientes"}</span></div>
    <div class="names">${L.length ? names + (L.length > 4 ? ` +${L.length - 4}` : "") : "Tudo apagado"}</div></div>`;
}

function abertos(H) {
  const all = H.filter(x => x.kind === "window" || x.kind === "gate");
  const open = all.filter(x => x.open);
  const fechados = all.length - open.length;
  const resumo = fechados ? `<div class="resumo">${fechados} ${fechados === 1 ? "fechado" : "fechados"}</div>` : "";
  if (!open.length) return `<div class="glass abertos"><div class="label">Janelas e portões</div>
    <div class="tudo"><i></i>Tudo fechado</div>${resumo}</div>`;
  return `<div class="glass abertos"><div class="label">Janelas e portões</div>
    <div class="list">${open.map(x => `<div class="it"><i></i><span class="ell">${esc(x.name)}</span>
      <small>${x.since ? "desde " + hhmm(x.since) : "aberto"}</small></div>`).join("")}</div>${resumo}</div>`;
}

function render() {
  const H = S.home || [], W = S.weather || {}, L = S.lights_on || [];
  $("#app").innerHTML = `<header>
      <div class="brand"><span class="logo"></span>GameHub · Casa</div>
      <div class="spacer"></div>
      <div class="clock"><b id="time"></b><span id="date"></span></div>
    </header>
    <main>
      ${clima(W)}
      ${temperaturas(H)}
      <div class="side">${energia(S.energy_history, H)}${luzes(L)}${abertos(H)}</div>
    </main>
    <footer><span>${H.length ? `${H.length} sensores da casa` : "Nenhum sensor escolhido"}</span>
      <span>${updatedAt ? "Atualizado às " + new Date(updatedAt * 1000).toLocaleTimeString("pt-BR", { hour: "2-digit", minute: "2-digit" }) : ""}</span></footer>`;
  clock();
}

async function poll() {
  try {
    const r = await (await fetch("/api/state", { cache: "no-store" })).json();
    const changed = r.version !== version
      || JSON.stringify([r.home, r.weather, r.lights_on, r.energy_history, r.tarifa])
         !== JSON.stringify([S.home, S.weather, S.lights_on, S.energy_history, S.tarifa]);
    S = r;
    updatedAt = r.updated || Date.now() / 1000;
    if (changed) { version = r.version; render(); }
  } catch (e) { /* servidor reiniciando: tenta de novo */ }
}

setInterval(clock, 1000);
setInterval(poll, 5000);
poll().then(render);
