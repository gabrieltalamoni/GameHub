// GameHub (Raspberry Pi) - painel
// SPDX-License-Identifier: GPL-3.0-or-later
//
// O mesmo painel serve a TV (endereço com ?tv=1: sem toque, troca de aba sozinho,
// avisos e modo descanso) e o celular (navegação por toque).
"use strict";

const TV = new URLSearchParams(location.search).has("tv");
if (TV) document.body.classList.add("tv");

const PF = ["steam", "ra", "xbox", "psn", "sw1", "sw2", "mister"];
let NAMES = { steam: "Steam", ra: "RetroAchievements", xbox: "Xbox", psn: "PlayStation", sw1: "Switch 1", sw2: "Switch 2", mister: "MiSTer FPGA" };
const SHORT = { steam: "Steam", ra: "RetroAch.", xbox: "Xbox", psn: "PlayStation", sw1: "Switch 1", sw2: "Switch 2", mister: "MiSTer" };
const color = pf => `var(--${pf})`;

let S = { profiles: {}, games: [], achs: [] };
let tab = "now", lastTab = "now", filter = { games: "", achs: "" }, lastVersion = -1;

// ---------------------------------------------------------------------------
//  Utilidades
// ---------------------------------------------------------------------------

const $ = (q, el = document) => el.querySelector(q);
function esc(s) {
  return String(s ?? "").replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
}
function img(url, cls = "thumb", extra = "") {
  return url ? `<img class="${cls}" src="${esc(url)}" loading="lazy" ${extra} onerror="this.style.visibility='hidden'">`
             : `<div class="${cls}"></div>`;
}
function ago(t) {
  if (!t) return "";
  const d = Date.now() / 1000 - t;
  if (d < 90) return "agora";
  if (d < 3600) return `há ${Math.floor(d / 60)} min`;
  if (d < 86400) return `há ${Math.floor(d / 3600)} h`;
  if (d < 2 * 86400) return "ontem";
  if (d < 30 * 86400) return `há ${Math.floor(d / 86400)} dias`;
  return new Date(t * 1000).toLocaleDateString("pt-BR");
}
function hours(min) {
  if (!min) return "";
  return min < 60 ? `${min} min` : `${Math.floor(min / 60)} h${min % 60 && min < 600 ? " " + (min % 60) + " min" : ""}`;
}
function bar(done, total, pf) {
  const pct = total > 0 ? Math.min(100, Math.round(done * 100 / total)) : 0;
  return `<div class="bar"><i style="width:${pct}%;background:${done >= total && total > 0 ? "var(--gold)" : color(pf)}"></i></div>`;
}
const tag = pf => `<span class="tag" style="color:${color(pf)}">${esc(NAMES[pf])}</span>`;
const same = (pf, t, pf2, t2) => pf === pf2 && (t || "").toLowerCase() === (t2 || "").toLowerCase();
function findGame(pf, name) {
  return S.games.find(g => g.platform === pf && (same(pf, g.title, pf, name) || (name || "").startsWith(g.title + " (")));
}

// ---------------------------------------------------------------------------
//  Abas
// ---------------------------------------------------------------------------

function show(t) {
  if (t !== "detail") lastTab = t;
  tab = t;
  document.querySelectorAll(".tab").forEach(s => s.classList.toggle("on", s.id === t));
  document.querySelectorAll("nav button").forEach(b => b.classList.toggle("on", b.dataset.tab === (t === "detail" ? lastTab : t)));
  if (t === "lights") drawLights(true); else render();
}
document.querySelectorAll("nav button").forEach(b => b.onclick = () => { idle(); show(b.dataset.tab); $("#" + b.dataset.tab).scrollTop = 0; });

function render() {
  ({ servidor: drawServer, cameras: drawCameras, network: drawNetwork, pcmonitors: drawPCMonitors, temperatures: drawHistory, tv: drawTV, lights: drawLights, consoles: drawConsoles, futebol: drawFutebol, shutdown: drawShutdown, now: drawNow, games: drawGames, achs: drawAchs, profiles: drawProfiles, stats: drawStats,
     config: drawConfig, detail: () => {}, board: drawBoard, summary: drawSummary })[tab]();
}

// ---- Agora -----------------------------------------------------------------

function heroHTML() {
  const playing = PF.find(pf => S.profiles[pf]?.ok && S.profiles[pf].now_playing);
  let h = "";
  if (playing || S.games.length) {
    let pf, title, cover, label, sub = "", g;
    if (playing) {
      const p = S.profiles[playing];
      pf = playing; title = p.now_playing; g = findGame(pf, title);
      cover = p.now_img || g?.img; label = "JOGANDO AGORA";
      const since = sessionStart(pf, title);
      if (since) label += " · " + ago(since).replace("agora", "começou agora");
      if (pf === "ra") sub = p.presence;
    } else {
      g = S.games[0]; pf = g.platform; title = g.title; cover = g.img;
      label = "ÚLTIMO JOGO · " + ago(g.last_played);
    }
    const achs = g ? S.achs.filter(a => same(a.platform, a.game_title, pf, g.title)).slice(0, 8) : [];
    h += `<div class="hero" data-pf="${pf}" data-title="${esc(g ? g.title : title)}">
      <div class="bg" style="background-image:url('${esc(cover)}')"></div>
      ${cover ? `<img class="cover" src="${esc(cover)}">` : ""}
      <div class="info">
        <span class="pill" style="background:${color(pf)}">${esc(label)}</span>
        ${tag(pf)}
        <h1>${esc(title)}</h1>
        ${sub ? `<div class="dim ellipsis">${esc(sub)}</div>` : g?.subtitle ? `<div class="dim">${esc(g.subtitle)}</div>` : ""}
        ${g?.play_min ? `<div>${hours(g.play_min)} jogadas${g.play2w_min ? " · " + hours(g.play2w_min) + " nas últimas 2 semanas" : ""}</div>` : ""}
        ${g && g.total > 0 ? `${bar(g.achieved, g.total, pf)}<div class="dim">${g.achieved} de ${g.total} conquistas · ${Math.round(g.achieved * 100 / g.total)}%</div>` : ""}
        ${achs.length ? `<div class="mini-achs">${achs.map(a => img(a.img, "", `title="${esc(a.title)}"`)).join("")}</div>` : ""}
      </div></div>`;
  } else {
    h += `<div class="hero"><div class="info"><h1 class="dim">Nenhuma plataforma configurada ainda</h1>
      <div>Abra a aba Config no celular: http://gamehub.local:8080</div></div></div>`;
  }
  return h;
}

function drawNow() {
  let h = heroHTML();
  h += `<div class="pcards">` + PF.map(pf => {
    const p = S.profiles[pf] || {};
    let l1, l2 = "", c = "";
    if (!p.configured) { l1 = "Não configurado"; c = "dim"; }
    else if (!p.ok) { l1 = p.error || "Carregando..."; c = p.error ? "err" : "dim"; }
    else {
      l1 = p.name;
      if (p.now_playing) l2 = "Jogando " + p.now_playing;
      else { const g = S.games.find(x => x.platform === pf); l2 = g ? ago(g.last_played) : ""; }
    }
    return `<div class="card pcard" style="border-color:${color(pf)}">${p.ok && p.avatar ? img(p.avatar, "") : ""}
      <div><b style="color:${color(pf)}" class="ellipsis">${esc(NAMES[pf])}</b>
      <span class="ellipsis ${c}" ${c === "err" ? 'style="color:var(--err)"' : ""}>${esc(l1)}</span>
      <span class="ellipsis dim" ${p.now_playing ? `style="color:${color(pf)}"` : ""}>${esc(l2)}</span></div></div>`;
  }).join("") + `</div>`;
  $("#now").innerHTML = h;
  const hero = $("#now .hero[data-title]");
  if (hero) hero.onclick = () => openDetail(hero.dataset.pf, hero.dataset.title);
}

// ---- TV: Painel (tela principal) -----------------------------------------------

function statusDot(pf) {
  const p = S.profiles[pf] || {};
  let c = "var(--panel2)", t = "não configurado";
  if (p.configured && p.ok) { c = color(pf); t = p.now_playing ? "jogando" : "ok"; }
  else if (p.configured && p.error) { c = "var(--err)"; t = "erro"; }
  else if (p.configured) { c = "var(--dim)"; t = "carregando"; }
  return `<div class="dot"><i style="background:${c}${p.now_playing ? ";box-shadow:0 0 .6em " + c : ""}"></i>${esc(SHORT[pf])} <span class="dim">${t}</span></div>`;
}

function drawBoard() {
  const feed = S.achs.slice(0, 9).map(a => `<div class="fitem">${img(a.img, "")}
      <div><b class="ellipsis">${esc(a.title)}</b><span class="ellipsis" style="color:${color(a.platform)}">${esc(a.game)}</span></div>
      <div class="when">${ago(a.unlocked)}${a.points ? `<br>+${a.points}${a.platform === "xbox" ? " G" : ""}` : ""}</div></div>`).join("");
  const covers = S.games.slice(0, 12).map(g => `<div class="cov">
      <div class="img${g.wide ? " wide" : ""}" style="background-image:url('${esc(g.img)}');border-color:${color(g.platform)}"></div>
      <small>${esc(g.title)}</small></div>`).join("");
  $("#board").innerHTML = `<div class="board">
    ${heroHTML()}
    <div class="card feed"><h3>CONQUISTAS RECENTES</h3><div class="items">${feed || '<p class="dim">Nenhuma ainda.</p>'}</div></div>
    <div class="strip">
      <div style="flex:1;min-width:0"><h3>JOGADOS RECENTEMENTE</h3><div class="covers">${covers}</div></div>
      <div class="card dots">${PF.map(statusDot).join("")}</div>
    </div></div>`;
}

// ---- TV: Resumo da semana --------------------------------------------------------

async function drawSummary() {
  if (!statsCache || Date.now() - statsAt > 60000) {
    try { statsCache = await (await fetch("/api/stats")).json(); statsAt = Date.now(); } catch (e) { return; }
  }
  const st = statsCache, P = st.platforms;
  const min7 = PF.reduce((s, pf) => s + (P[pf]?.min_7d || 0), 0);
  const a7 = PF.reduce((s, pf) => s + (P[pf]?.achs_7d || 0), 0);
  const maxMin = Math.max(1, ...PF.map(pf => P[pf]?.min_7d || 0));
  $("#summary").innerHTML = `<div class="summary">
    <div class="card kpi"><div class="dim">JOGADO NA SEMANA</div><div class="v">${hours(min7) || "0 min"}</div></div>
    <div class="card kpi"><div class="dim">CONQUISTAS NA SEMANA</div><div class="v">${a7}</div></div>
    <div class="card kpi"><div class="dim">CONQUISTAS NO MÊS</div><div class="v">${PF.reduce((s, pf) => s + (P[pf]?.achs_30d || 0), 0)}</div></div>
    <div class="card" style="padding:1.2em"><h3 class="dim" style="margin-top:0">TEMPO POR PLATAFORMA</h3>
      ${PF.map(pf => `<div class="hbar"><span style="color:${color(pf)}">${SHORT[pf]}</span>
        <div class="bar"><i style="width:${Math.round((P[pf]?.min_7d || 0) * 100 / maxMin)}%;background:${color(pf)}"></i></div>
        <span class="dim">${hours(P[pf]?.min_7d) || "—"}</span></div>`).join("")}</div>
    <div class="card" style="padding:1.2em"><h3 class="dim" style="margin-top:0">MAIS JOGADOS NO MÊS</h3>
      ${st.top_month.length ? st.top_month.map(t => `<div class="top">${img(t.img, "thumb")}
        <div class="ellipsis" style="flex:1"><b>${esc(t.title)}</b><br>${tag(t.platform)}</div><span>${hours(t.minutes)}</span></div>`).join("")
        : '<p class="dim">Ainda juntando dados.</p>'}</div>
    <div class="card" style="padding:1.2em"><h3 class="dim" style="margin-top:0">PERFIS</h3><div class="miniprof">
      ${PF.map(pf => { const p = S.profiles[pf] || {};
        return `<div>${p.ok ? img(p.avatar, "") : '<div class="thumb"></div>'}<div style="min-width:0">
          <b class="ellipsis" style="display:block;color:${color(pf)}">${esc(p.ok ? p.name : SHORT[pf])}</b>
          <span class="ellipsis dim" style="display:block">${esc(p.ok ? p.stat_a : (p.configured ? p.error || "carregando" : "não configurado"))}</span></div></div>`; }).join("")}
    </div></div></div>`;
}

// Tempo de sessão: quando cada plataforma começou a mostrar o jogo atual.
const sessions = JSON.parse(localStorage.getItem("gh_sessions") || "{}");
function sessionStart(pf, title) {
  if (!sessions[pf] || sessions[pf].title !== title) {
    sessions[pf] = { title, since: Date.now() / 1000 };
    try { localStorage.setItem("gh_sessions", JSON.stringify(sessions)); } catch (e) {}
  }
  return sessions[pf].since;
}

// ---- Listas ----------------------------------------------------------------

function chips(kind) {
  const el = $(`.chips[data-for="${kind}"]`);
  el.innerHTML = [["", "Todas"], ...PF.map(pf => [pf, SHORT[pf]])].map(([pf, n]) => {
    const on = filter[kind] === pf, c = pf ? color(pf) : "var(--accent)";
    return `<button data-pf="${pf}" style="border-color:${c};${on ? `background:${c};color:var(--bg)` : `color:${c}`}">${n}</button>`;
  }).join("");
  el.querySelectorAll("button").forEach(b => b.onclick = () => { filter[kind] = b.dataset.pf; render(); });
}

function gameRow(g) {
  const info = [g.subtitle, ago(g.last_played)].filter(Boolean).join(" · ");
  return `<div class="card row" data-pf="${g.platform}" data-title="${esc(g.title)}">
    ${img(g.img, "thumb" + (g.wide ? "" : " sq"))}
    <div class="mid"><b class="ellipsis" style="display:block">${esc(g.title)}</b>${tag(g.platform)} <span class="dim">${esc(info)}</span></div>
    <div class="right">${hours(g.play_min)}${g.play2w_min ? ` <span class="dim">(${hours(g.play2w_min)} em 2 sem.)</span>` : ""}
      ${g.total > 0 ? `<div class="dim">${g.achieved}/${g.total}</div>${bar(g.achieved, g.total, g.platform)}` : ""}</div></div>`;
}

function achRow(a) {
  let pts = "";
  if (a.points) pts = `+${a.points} ${a.platform === "xbox" ? "G" : "pts"}`;
  if (a.platform === "ra") pts = (a.hardcore ? "HARDCORE " : "softcore ") + pts;
  return `<div class="card row achrow" data-pf="${a.platform}" data-title="${esc(a.game_title)}">
    ${img(a.img, "thumb")}
    <div class="mid"><b class="ellipsis" style="display:block">${esc(a.title)}</b>
      <div class="dim ellipsis">${esc(a.desc)}</div>
      <span class="tag ellipsis" style="color:${color(a.platform)}">${esc(a.game)}</span></div>
    <div class="right">${ago(a.unlocked)}<div style="color:${a.hardcore || a.kind === "platinum" ? "var(--gold)" : "var(--dim)"}">${esc(pts)}</div></div></div>`;
}

function bindRows(root) {
  root.querySelectorAll(".row").forEach(r => r.onclick = () => openDetail(r.dataset.pf, r.dataset.title));
}

function drawGames() {
  chips("games");
  const list = S.games.filter(g => !filter.games || g.platform === filter.games);
  $("#games .list").innerHTML = list.length ? list.map(gameRow).join("") : `<p class="dim">Nenhum jogo aqui ainda.</p>`;
  bindRows($("#games"));
}

function drawAchs() {
  chips("achs");
  const list = S.achs.filter(a => !filter.achs || a.platform === filter.achs);
  $("#achs .list").innerHTML = list.length ? list.map(achRow).join("") : `<p class="dim">Nenhuma conquista aqui ainda.</p>`;
  bindRows($("#achs"));
}

// ---- Detalhes --------------------------------------------------------------

function openDetail(pf, title) {
  const g = findGame(pf, title);
  const achs = S.achs.filter(a => same(a.platform, a.game_title, pf, title));
  $("#detail").innerHTML = `<button class="back">‹ Voltar</button>
    <div class="card dhead" style="border-color:${color(pf)}">${g?.img ? `<img src="${esc(g.img)}">` : ""}
      <div>${tag(pf)}<h1>${esc(title)}</h1>
        ${g?.subtitle ? `<div class="dim">${esc(g.subtitle)}</div>` : ""}
        ${g?.last_played ? `<p>Jogado por último: ${ago(g.last_played)}</p>` : ""}
        ${g?.play_min ? `<p>Tempo de jogo: ${hours(g.play_min)}${g.play2w_min ? " · " + hours(g.play2w_min) + " nas últimas 2 semanas" : ""}</p>` : ""}
        ${g && g.total > 0 ? `<p>${g.achieved} de ${g.total} conquistas (${Math.round(g.achieved * 100 / g.total)}%)</p>${bar(g.achieved, g.total, pf)}` : ""}
      </div></div>
    <h2>Conquistas recentes deste jogo</h2>
    ${achs.length ? achs.map(achRow).join("") : `<p class="dim">Nenhuma conquista recente registrada.</p>`}`;
  $("#detail .back").onclick = () => show(lastTab);
  show("detail");
  $("#detail").scrollTop = 0;
}

// ---- Perfis ----------------------------------------------------------------

function drawProfiles() {
  $("#profiles .grid").innerHTML = PF.map(pf => {
    const p = S.profiles[pf] || {};
    let body;
    if (!p.configured) body = `<h2 class="dim">Não configurado</h2><div class="dim">Abra a aba Config</div>`;
    else if (!p.ok) body = `<h2 style="color:var(--err)">${p.error ? "Erro" : "Carregando..."}</h2><div style="color:var(--err)">${esc(p.error)}</div>`;
    else body = `<h2 class="ellipsis">${esc(p.name)}</h2><div>${esc(p.stat_a)}</div><div class="dim">${esc(p.stat_b)}</div>
      ${p.presence && pf === "ra" ? `<p class="dim">${esc(p.presence)}</p>` : ""}`;
    return `<div class="card prof" style="border-color:${color(pf)}">${p.ok ? img(p.avatar, "") : ""}
      <div style="min-width:0"><b style="color:${color(pf)}">${esc(NAMES[pf])}</b>${body}</div></div>`;
  }).join("");
}

// ---- Estatísticas ----------------------------------------------------------

let statsCache = null, statsAt = 0;
async function drawStats() {
  if (!statsCache || Date.now() - statsAt > 60000) {
    try { statsCache = await (await fetch("/api/stats")).json(); statsAt = Date.now(); } catch (e) { return; }
  }
  const st = statsCache, P = st.platforms;
  const min7 = PF.reduce((s, pf) => s + (P[pf]?.min_7d || 0), 0);
  const a7 = PF.reduce((s, pf) => s + (P[pf]?.achs_7d || 0), 0);
  const a30 = PF.reduce((s, pf) => s + (P[pf]?.achs_30d || 0), 0);
  const maxMin = Math.max(1, ...PF.map(pf => P[pf]?.min_7d || 0));
  const maxDay = Math.max(1, ...st.days.map(d => d.achs));
  $("#stats").innerHTML = `
    <div class="kpis">
      <div class="card kpi"><div class="dim">Jogado nos últimos 7 dias</div><div class="v">${hours(min7) || "0 min"}</div></div>
      <div class="card kpi"><div class="dim">Conquistas em 7 dias</div><div class="v">${a7}</div></div>
      <div class="card kpi"><div class="dim">Conquistas em 30 dias</div><div class="v">${a30}</div></div>
    </div>
    <div class="split">
      <div class="card"><h3>Tempo por plataforma (7 dias)</h3>
        ${PF.map(pf => `<div class="hbar"><span style="color:${color(pf)}">${NAMES[pf]}</span>
          <div class="bar"><i style="width:${Math.round((P[pf]?.min_7d || 0) * 100 / maxMin)}%;background:${color(pf)}"></i></div>
          <span class="dim">${hours(P[pf]?.min_7d) || "—"}</span></div>`).join("")}
        <p class="dim" style="font-size:.85em">RetroAchievements e Xbox não informam horas jogadas.
          ${st.history_days < 7 ? `O histórico começou há ${st.history_days} dia(s) e vai ficando mais preciso.` : ""}</p>
      </div>
      <div class="card"><h3>Conquistas por dia (14 dias)</h3>
        <div class="cols">${st.days.map(d => `<div style="height:${Math.round(d.achs * 100 / maxDay)}%" title="${d.achs}"></div>`).join("")}</div>
        <div class="colsx">${st.days.map((d, i) => `<span>${i % 2 ? "" : d.day}</span>`).join("")}</div>
        <h3 style="margin-top:1.2em">Mais jogados no mês</h3>
        ${st.top_month.length ? st.top_month.map(t => `<div class="top">${img(t.img, "thumb")}
          <div class="ellipsis" style="flex:1"><b>${esc(t.title)}</b><br>${tag(t.platform)}</div><span>${hours(t.minutes)}</span></div>`).join("")
          : `<p class="dim">Ainda juntando dados.</p>`}
      </div>
    </div>`;
}

// ---- Controle da TV -----------------------------------------------------------

const PRESET_INFO = [
  ["casa", "🏠", "Casa", "Clima, janelas, portões, escada e luzes. Vai para o jogo quando alguém joga."],
  ["padrao", "✨", "Padrão", "Painel, conquistas e semana em rodízio. Vai para o foco quando alguém joga."],
  ["painel", "🧩", "Só o painel", "Fica sempre na visão geral."],
  ["jogo", "🎮", "Modo jogo", "Sempre o jogo atual em tela cheia."],
  ["vitrine", "🖼️", "Vitrine", "Galeria de capas, conquistas e foco em rodízio."],
  ["relogio", "🕒", "Relógio", "Só um relógio grande e o último jogo."],
];
const SCREEN_INFO = { casa: ["🏠", "Casa"], painel: ["🧩", "Painel"], foco: ["🎮", "Foco no jogo"], conquistas: ["🏆", "Conquistas"],
                      galeria: ["🖼️", "Galeria"], semana: ["📊", "Semana"], relogio: ["🕒", "Relógio"] };
let D = null;

async function setDisplay(patch) {
  const r = await (await fetch("/api/display", { method: "POST", headers: { "Content-Type": "application/json" },
                                                 body: JSON.stringify(patch) })).json();
  D = r.display;
  drawTV();
  const s = $("#tv .saved");
  if (s) { s.classList.add("on"); setTimeout(() => s.classList.remove("on"), 1300); }
}

async function drawTV() {
  if (!D) D = (await (await fetch("/api/display")).json()).display;
  const sw = (key, on) => `<button class="sw${on ? " on" : ""}" data-sw="${key}" aria-label="${key}"></button>`;
  const hoursOpt = sel => Array.from({ length: 24 }, (_, h) => `<option value="${h}"${h === sel ? " selected" : ""}>${h}h</option>`).join("");
  $("#tv").innerHTML = `<div class="ctl">
    <h2>O que a TV mostra</h2>
    <button class="btn" id="open-tv-preview">Abrir GameHub na TCL</button>
    <p role="status" id="tv-preview-result"></p>
    <div class="presets">${PRESET_INFO.map(([k, ico, n, d]) => `<button class="preset${D.preset === k ? " on" : ""}" data-preset="${k}">
      <span class="ico">${ico}</span><b>${n}</b><span>${d}</span></button>`).join("")}</div>

    <h3>Personalizar</h3>
    <div class="opts">
      <div class="opt"><div>Modo<small>${D.mode === "fixed" ? "Uma tela parada" : "Várias telas se revezando"}</small></div>
        <div class="seg"><button data-mode="rotate" class="${D.mode === "rotate" ? "on" : ""}">Rodízio</button>
          <button data-mode="fixed" class="${D.mode === "fixed" ? "on" : ""}">Fixa</button></div></div>
      ${D.mode === "rotate" ? `<div class="opt"><div>Tempo de cada tela</div>
        <select data-num="interval">${[10, 15, 20, 30, 45, 60, 120, 300].map(v => `<option value="${v}"${v === D.interval ? " selected" : ""}>${v < 60 ? v + " s" : v / 60 + " min"}</option>`).join("")}</select></div>` : ""}
    </div>

    <h3>${D.mode === "fixed" ? "Tela fixa (toque para escolher)" : "Telas no rodízio (toque para ligar/desligar)"}</h3>
    <div class="screens">${Object.entries(SCREEN_INFO).map(([k, [ico, n]]) => {
      const on = D.mode === "fixed" ? D.fixed === k : D.rotate.includes(k);
      return `<button class="scr${on ? " on" : ""}" data-screen="${k}"><span style="font-size:1.4em">${ico}</span>${n}</button>`; }).join("")}</div>

    <h3>Comportamento</h3>
    <div class="opts">
      <div class="opt"><div>Foco automático<small>Quando alguém começa a jogar, mostra o jogo em tela cheia</small></div>${sw("focus_when_playing", D.focus_when_playing)}</div>
      <div class="opt"><div>Avisos de conquista<small>Cartão dourado quando aparece conquista nova</small></div>${sw("toasts", D.toasts)}</div>
      <div class="opt"><div>Modo descanso<small>Relógio de madrugada e depois de um tempo sem jogar</small></div>${sw("rest_enabled", D.rest_enabled)}</div>
      ${D.rest_enabled ? `<div class="opt"><div>Horário do descanso</div><div>
          <select data-num="rest_from">${hoursOpt(D.rest_from)}</select> até <select data-num="rest_to">${hoursOpt(D.rest_to)}</select></div></div>
        <div class="opt"><div>Descansar após ficar sem jogar</div>
          <select data-num="rest_idle_hours">${[0, 1, 2, 3, 4, 6, 8, 12].map(v => `<option value="${v}"${v === D.rest_idle_hours ? " selected" : ""}>${v ? v + " h" : "nunca"}</option>`).join("")}</select></div>` : ""}
    </div>
    <div class="saved">✓ Enviado para a TV</div></div>`;

  const root = $("#tv");
  root.querySelector("#open-tv-preview").onclick = async function() {
    this.disabled = true;
    const output = root.querySelector("#tv-preview-result");
    try {
      const response = await fetch("/api/tv", {method:"POST", headers:{"Content-Type":"application/json"},
        body:JSON.stringify({action:"gamehub"})});
      const result = await response.json();
      output.textContent = result.message || "Sem confirmação da TCL.";
    } catch { output.textContent = "Sem resposta do GameHub."; }
    finally { this.disabled = false; }
  };
  root.querySelectorAll("[data-preset]").forEach(b => b.onclick = () => setDisplay({ preset: b.dataset.preset }));
  root.querySelectorAll("[data-mode]").forEach(b => b.onclick = () => setDisplay({ mode: b.dataset.mode }));
  root.querySelectorAll("[data-sw]").forEach(b => b.onclick = () => setDisplay({ [b.dataset.sw]: !D[b.dataset.sw] }));
  root.querySelectorAll("[data-num]").forEach(s => s.onchange = () => setDisplay({ [s.dataset.num]: +s.value }));
  root.querySelectorAll("[data-screen]").forEach(b => b.onclick = () => {
    const k = b.dataset.screen;
    if (D.mode === "fixed") return setDisplay({ fixed: k });
    const rot = D.rotate.includes(k) ? D.rotate.filter(x => x !== k) : [...D.rotate, k];
    setDisplay({ rotate: rot.length ? rot : [k] });
  });
}

// ---- Luzes -------------------------------------------------------------------

const SCENE_INFO = { jogar: ["🎮", "Jogar"], filme: ["🎬", "Filme"], noite: ["🌙", "Noite"],
                     acesas: ["☀️", "Tudo aceso"], apagar: ["⏻", "Apagar tudo"] };
const COLOR_NAMES = { teal: "Teal", indigo: "Índigo", quente: "Branco quente", magenta: "Magenta", ambar: "Âmbar", roxo: "Roxo" };
const pendingLights = new Set();
let partyTimer, lightsRead = 0;
let L = null, remoteFeedback = null, tvEditInputs = false, gangEdit = "";

async function setLights(patch, btn) {
  const key = patch.scene || patch.dev === "all" ? "all" : patch.dev || patch.tuya || patch.remote || Object.keys(patch)[0];
  if (pendingLights.has(key) || pendingLights.has("all") || (key === "all" && pendingLights.size)) return;
  pendingLights.add(key);
  if (btn) btn.classList.add("wait");
  try {
    const response = await fetch("/api/lights", { method: "POST", headers: { "Content-Type": "application/json" },
                                            body: JSON.stringify(patch) });
    if (!response.ok) throw new Error("Falha ao falar com o GameHub");
    L = await response.json();
    if (patch.remote) remoteFeedback = L.remote_result || { ok: false, message: "Não foi possível confirmar o envio" };
    if (patch.remote_refresh) remoteFeedback = { ok: !!L.remotes?.ok,
      message: L.remotes?.err || "Controles atualizados" };
  } catch (e) {
    remoteFeedback = { ok: false, message: "Sem conexão com o GameHub. Tente novamente." };
  }
  pendingLights.delete(key);
  if (btn) btn.classList.remove("wait");
  if (!pendingLights.size && tab === "lights") drawLights(true);
}

// ---- Aparelhos: PC (ligar pela rede; desligar pelo app GameHub do Windows) ----

async function pcAction(action, btn, extra = {}) {
  const ask = { off: "Desligar o PC? (o Windows avisa e dá 60 s para cancelar)", restart: "Reiniciar o PC?", sleep: "Suspender o PC?" };
  if (ask[action] && !confirm(ask[action])) return;
  if (btn) btn.classList.add("wait");
  let r;
  try {
    r = await (await fetch("/api/pc", { method: "POST", headers: { "Content-Type": "application/json" },
                                        body: JSON.stringify({ action, ...extra }) })).json();
  } catch (e) { r = { ok: false, message: "Sem conexão com o GameHub" }; }
  if (L) L.pc = r.pc || L.pc;
  drawLights();
  const m = $("#pcmsg");
  if (m) { m.textContent = r.message; m.style.color = r.ok ? "var(--ok)" : "var(--err)"; }
}

function pcHTML(P) {
  if (!P) return "";
  const st = P.online ? `<span style="color:var(--ok)">Ligado</span>${P.name ? " · " + esc(P.name) : ""}`
                      : P.waking ? "Ligando... (pode levar até 1 min)" : "Desligado";
  return `<h3>Aparelhos</h3>
    <div class="lamp${P.online ? " lit" : ""}" style="--glow:120,170,255">
      <div class="lhead"><i class="bulb"></i><div><b>💻 PC</b><small>${st}</small></div></div>
      <div class="pcbtns">${P.online
        ? `<button data-pc="sleep">🌙 Suspender</button><button data-pc="off">⏻ Desligar</button>
           <button data-pc="restart">🔄 Reiniciar</button><button data-pc="cancel">✋ Cancelar</button>`
        : `<button data-pc="on" class="pcon">⚡ Ligar</button>`}</div>
      ${P.online ? `<div class="pcrgb"><span class="dim">LEDs do PC</span>
        <input type="range" min="3" max="100" value="${P.rgb.bri}" data-pcbri>
        <div class="swatches">${Object.entries(L.colors).map(([k, v]) =>
          `<button class="swatch${P.rgb.on && P.rgb.color === k ? " on" : ""}" data-pccolor="${k}" style="--c:${v.join(",")}" title="${COLOR_NAMES[k] || k}"></button>`).join("")}
          <button class="swatch off${P.rgb.on ? "" : " on"}" data-pccolor="off" title="Apagar">⏻</button></div></div>` : ""}
      ${pcMetricsHTML(P.metrics)}<small id="pcmsg" class="dim"></small></div>`;
}

function pcMetricsHTML(M) {
  if (!M?.available) return `<p class="dim">${esc(M?.message || "Aguardando os sensores do PC.")}</p>`;
  const fields = [["cpu_load", "CPU · uso", "%"], ["cpu_temp", "CPU · temperatura", "°C"],
    ["gpu_load", "GPU · uso", "%"], ["gpu_temp", "GPU · temperatura", "°C"], ["ram_load", "RAM", "%"]];
  return `<div class="pc-metrics">${fields.map(([key,name,unit]) => `<div><small>${name}</small><b>${M[key] == null ? "—" : esc(M[key].toLocaleString("pt-BR", {maximumFractionDigits:1})) + unit}</b></div>`).join("")}</div>
    <p class="dim">${esc(M.cpu_name)} · ${esc(M.gpu_name)}</p>`;
}

// ---- Aparelhos: TV do quarto (Google TV) ------------------------------------

async function tvAction(action, extra = {}, btn) {
  if (btn) btn.classList.add("wait");
  let r;
  try {
    r = await (await fetch("/api/tv", { method: "POST", headers: { "Content-Type": "application/json" },
                                        body: JSON.stringify({ action, ...extra }) })).json();
  } catch (e) { r = { ok: false, message: "Sem conexão com o GameHub" }; }
  if (L) L.tv = r.tv || L.tv;
  drawLights();
  const m = $("#tvmsg");
  if (m && r.message) { m.textContent = r.message; m.style.color = r.ok ? "var(--ok)" : "var(--err)"; }
}

function tvHTML(T) {
  if (!T || !T.configured) return "";
  const vol = T.volume ? `${T.volume.muted ? "mudo" : T.volume.level + "/" + T.volume.max}` : "";
  let body;
  if (!T.paired || T.pairing) {
    body = T.pairing
      ? `<div class="tvpair"><input id="tvpin" maxlength="6" placeholder="código da TV" autocomplete="off">
           <button data-tvpair="finish">Confirmar</button></div>`
      : `<div class="pcbtns"><button data-tvpair="start" class="pcon">🔗 Parear com a TV</button></div>
         <small class="dim">A TV precisa estar ligada. Ela vai mostrar um código de 6 caracteres.</small>`;
  } else if (!T.connected) {
    body = `<small class="dim">${esc(T.err || "Conectando...")}</small>`;
  } else {
    body = `<div class="pcbtns">
        <button data-tvkey="power">⏻ ${T.on ? "Desligar" : "Ligar"}</button>
        <button data-tvkey="vol_down">🔉 –</button><button data-tvkey="mute">🔇</button><button data-tvkey="vol_up">🔊 +</button></div>
      ${tvEditInputs
        ? `<div class="tvrow tvren"><span class="dim">Nomes</span>${T.inputs.map((n, i) =>
            `<input data-tvname="${esc(T.input_codes[i])}" value="${esc(n)}" maxlength="24">`).join("")}
            <button data-tvren="save">Salvar</button><button data-tvren="cancel">Cancelar</button></div>`
        : `<div class="tvrow"><span class="dim">Entrada</span>${T.inputs.map(n => `<button data-tvin="${esc(n)}">${esc(n)}</button>`).join("")}
            <button data-tvren="edit" title="Renomear entradas">✏️</button></div>`}
      <div class="tvrow"><span class="dim">Apps</span>${T.apps.map(n => `<button data-tvapp="${esc(n)}">${esc(n)}</button>`).join("")}</div>
      <div class="tvpad"><span></span><button data-tvkey="up">▲</button><span></span>
        <button data-tvkey="left">◀</button><button data-tvkey="ok">OK</button><button data-tvkey="right">▶</button>
        <button data-tvkey="back">↩</button><button data-tvkey="down">▼</button><button data-tvkey="home">⌂</button></div>`;
  }
  const st = !T.paired ? "Não pareada" : !T.connected ? "Sem conexão" :
             T.on ? `<span style="color:var(--ok)">Ligada</span>${T.app_name ? " · " + esc(T.app_name) : ""}${vol ? " · volume " + vol : ""}` : "Desligada";
  return `<div class="lamp${T.connected && T.on ? " lit" : ""}" style="--glow:255,90,120">
      <div class="lhead"><i class="bulb"></i><div><b>📺 ${esc(T.name || "TV do quarto")}</b><small>${st}${T.model ? " · " + esc(T.model) : ""}</small></div></div>
      ${body}<small id="tvmsg" class="dim"></small></div>`;
}


// Grade de luzes orientada pela lista do Pi (lights_list): luz nova cadastrada
// entra sozinha, com as capacidades do tipo dela. Sem a lista (Pi antigo),
// monta dos campos fixos. Estado desconhecido não comanda nada.
function lightsList() {
  if (Array.isArray(L.lights_list) && L.lights_list.length) return L.lights_list;
  const c = L.state.cob, w = L.state.ws, ceiling = L.state.ceiling, party = L.partylight;
  const item = (id, kind, name, d, caps, rgb) => ({ id, kind, name, configured: true,
    ok: !!d.ok, on: !!d.on, bri: d.bri ?? null, rgb, busy: !!d.busy, caps });
  const out = [item("cob", "cob", "Mesa · consoles", c, { power: true, bri: true }, [255, 170, 90]),
               item("ws", "ws", "Mesa · PC", w, { power: true, bri: true, color: true }, w.rgb)];
  if (ceiling?.configured)
    out.push(item("ceiling", "ceiling", "LED do teto", ceiling, { power: true, bri: true }, [255, 224, 160]));
  if (party?.configured)
    out.push(item("partylight", "partylight", "PartyLight", party,
                  { power: true, bri: true, color: true, effects: true }, party.rgb));
  return out;
}

function lightCommand(it, fields) {
  return it.kind === "ws" ? { dev: "ws", ws_id: it.id, ...fields } : { dev: it.id, ...fields };
}

function lightCardHTML(it) {
  const known = it.configured !== false && it.ok;
  const rgb = (it.rgb || [255, 200, 120]).join(",");
  const st = it.busy ? "Enviando..." : !known ? `<span style="color:var(--err)">Sem resposta</span>`
    : it.on ? `Acesa${it.bri != null ? " · " + it.bri + "%" : ""}` : "Apagada";
  const dis = known ? "" : " disabled";
  return `<div class="lamp light-card${known && it.on ? " lit" : ""}" style="--glow:${rgb}">
    <div class="lhead"><i class="bulb"></i><div><b>${esc(it.name)}</b><small>${st}</small></div>
      <button class="sw${it.on ? " on" : ""}" data-lpower="${esc(it.id)}" aria-label="ligar ${esc(it.name)}"${dis}></button></div>
    <details class="ldetail"><summary>Detalhes</summary>
      ${it.caps?.bri ? `<input type="range" min="3" max="100" value="${it.bri || 50}" data-lbri="${esc(it.id)}" aria-label="Brilho de ${esc(it.name)}"${dis}>` : ""}
      ${it.caps?.color ? `<div class="swatches">${Object.entries(L.colors).map(([k, v]) =>
        `<button class="swatch${v.join(",") === rgb ? " on" : ""}" data-lcolor="${esc(it.id)}|${k}" style="--c:${v.join(",")}" title="${COLOR_NAMES[k] || k}"${dis}></button>`).join("")}</div>`
        : `<small class="dim">${it.kind === "ceiling" ? "Branco" : "Branco quente"}</small>`}
      ${it.caps?.effects ? `<small class="dim">Efeitos e mais controles no cartão PartyLight abaixo.</small>` : ""}
      ${known ? "" : `<small class="dim">Sem leitura: nada é comandado até o estado voltar.</small>`}
    </details></div>`;
}

// ---- Luz adaptativa (Fase 1): desligada/observação por padrão ---------------
async function setAdaptive(payload, btn) {
  if (btn) btn.classList.add("wait");
  try {
    const r = await fetch("/api/lights/adaptive", { method: "POST",
      headers: { "Content-Type": "application/json" }, body: JSON.stringify(payload) });
    const out = await r.json();
    if (out && out.config) L.adaptive = out;
    if (!r.ok) alert(out.message || "Não foi possível salvar a luz adaptativa.");
  } catch { alert("Sem conexão com o GameHub."); }
  drawLights(true);
}
function adaptiveHTML(A) {
  if (!A) return "";
  const c = A.config, t = A.target;
  const sw = (key, on, label) => `<button class="sw${on ? " on" : ""}" data-adaptive-toggle="${key}" aria-label="${label}"></button>`;
  const rows = (A.lights || []).map(d => `<div class="opt"><div>${esc(d.name)}
      <small>Alvo ${d.target_bri}%${d.target_temp_k ? " · " + d.target_temp_k + " K (aproximação RGB)" : " · só brilho"} · ${esc(d.reason)}</small></div>
      <input type="checkbox" data-adaptive-light="${esc(d.id)}"${d.enabled ? " checked" : ""} aria-label="Adaptativo em ${esc(d.name)}"></div>`).join("");
  return `<h3>Luz adaptativa</h3>
    <div class="opts">
      <div class="opt"><div>Ativar<small>Desligada por padrão; em observação nada é enviado às luzes</small></div>${sw("enabled", c.enabled, "Ativar luz adaptativa")}</div>
      <div class="opt"><div>Somente observar<small>Mostra o alvo sem comandar (recomendado no começo)</small></div>${sw("observe_only", c.observe_only, "Somente observar")}</div>
      <div class="opt"><div>Agora<small>${esc(A.mode)} · ${esc(t.source)} · alvo ${t.bri}% · ${t.temp_k} K${t.night_mode ? " · modo noturno" : ""}</small></div>
        <span><button class="btn" data-adaptive-action="pause">Pausar</button>
        <button class="btn" data-adaptive-action="resume">Retomar</button></span></div>
      <div class="opt"><div>Brilho dia / noite (%)</div><span class="adaptive-nums">
        <input type="number" min="1" max="100" value="${c.day_bri}" data-adaptive-num="day_bri" aria-label="Brilho de dia">
        <input type="number" min="1" max="100" value="${c.night_bri}" data-adaptive-num="night_bri" aria-label="Brilho de noite"></span></div>
      <div class="opt"><div>Nascer / pôr do sol<small>Usados sem latitude/longitude</small></div><span class="adaptive-nums">
        <input type="time" value="${esc(c.sunrise)}" data-adaptive-time="sunrise" aria-label="Nascer do sol">
        <input type="time" value="${esc(c.sunset)}" data-adaptive-time="sunset" aria-label="Pôr do sol"></span></div>
      <div class="opt"><div>Latitude / longitude<small>Opcional: ativa a curva solar de verdade</small></div><span class="adaptive-nums">
        <input type="number" step="0.0001" value="${c.latitude ?? ""}" data-adaptive-geo="latitude" aria-label="Latitude" placeholder="lat">
        <input type="number" step="0.0001" value="${c.longitude ?? ""}" data-adaptive-geo="longitude" aria-label="Longitude" placeholder="lon"></span></div>
      ${rows}
      <div class="opt"><button class="btn" data-adaptive-save>Salvar luz adaptativa</button>
        <small>Comando manual e cenas Jogar/Filme/Noite pausam por ${c.pause_minutes} min.</small></div>
    </div>`;
}

async function drawLights(refresh=false) {
  const read = ++lightsRead;
  clearTimeout(partyTimer);
  if (!L || refresh) {
    if (!$("#lights").firstElementChild) $("#lights").textContent = "Lendo as fitas...";
    try {
      const snapshot = await (await fetch("/api/lights",{signal:AbortSignal.timeout(8000)})).json();
      if (read !== lightsRead || tab !== "lights") return;
      L = snapshot;
    } catch (e) { return; }
  }
  const autoSw = (key, on) => `<button class="sw${on ? " on" : ""}" data-auto="${key}" aria-label="${key}"></button>`;
  $("#lights").innerHTML = `<div class="ctl">
    <div class="allbtns"><button class="big on" data-all="1">Ligar tudo</button><button class="big off" data-all="0">Apagar tudo</button></div>

    ${pcHTML(L.pc)}
    ${tvHTML(L.tv)}
    <h3>Cenas</h3>
    <div class="presets scenes">${Object.entries(SCENE_INFO).map(([k, [ico, n]]) =>
      `<button class="preset" data-scene="${k}"><span class="ico">${ico}</span><b>${n}</b></button>`).join("")}</div>

    <h3>Luzes</h3>
    <div class="light-grid">${lightsList().map(lightCardHTML).join("")}</div>

    ${partyHTML(L.partylight)}

    ${remotesHTML(L.remotes)}
    <h3>Automático</h3>
    <div class="opts">
      <div class="opt"><div>Acender ao jogar<small>Quando alguém começa a jogar, aplica a cena escolhida</small></div>${autoSw("auto_play", L.auto.auto_play)}</div>
      ${L.auto.auto_play ? `<div class="opt"><div>Cena ao jogar</div><select data-playscene>${L.scenes.filter(s => s !== "apagar").map(s =>
        `<option value="${s}"${s === L.auto.play_scene ? " selected" : ""}>${SCENE_INFO[s][1]}</option>`).join("")}</select></div>` : ""}
      <div class="opt"><div>Apagar no descanso<small>Apaga tudo às ${L.rest_from}h, quando a TV entra em descanso (horário na aba 📺 TV)</small></div>${autoSw("auto_off", L.auto.auto_off)}</div>
    </div>
    ${adaptiveHTML(L.adaptive)}
    ${tuyaHTML(L.tuya)}
    <p class="dim lnote">As fitas Bluetooth compartilham o adaptador do GameHub.</p></div>`;

  const root = $("#lights");
  root.querySelectorAll("[data-all]").forEach(b => b.onclick = () => setLights({ dev: "all", on: b.dataset.all === "1" }, b));
  root.querySelectorAll("[data-scene]").forEach(b => b.onclick = () => setLights({ scene: b.dataset.scene }, b));
  const byId = id => lightsList().find(it => it.id === id);
  root.querySelectorAll("[data-lpower]").forEach(b => b.onclick = () => {
    const it = byId(b.dataset.lpower); if (it?.ok) setLights(lightCommand(it, { on: !it.on }), b); });
  root.querySelectorAll("[data-lbri]").forEach(s => s.onchange = () => {
    const it = byId(s.dataset.lbri); if (it?.ok) setLights(lightCommand(it, { bri: +s.value, on: true })); });
  root.querySelectorAll("[data-lcolor]").forEach(b => b.onclick = () => {
    const [id, color] = b.dataset.lcolor.split("|"); const it = byId(id);
    if (it?.ok) setLights(lightCommand(it, { color, on: true }), b); });
  root.querySelectorAll("[data-auto]").forEach(b => b.onclick = () => setLights({ [b.dataset.auto]: !L.auto[b.dataset.auto] }));
  root.querySelectorAll("[data-tpower]").forEach(b => b.onclick = () => {
    const d = L.tuya.devices.find(x => x.id === b.dataset.tpower); setLights({ tuya: d.id, on: !d.on }, b); });
  root.querySelectorAll("[data-tgang]").forEach(b => b.onclick = () => {
    const [id, code] = b.dataset.tgang.split("|");
    const g = L.tuya.devices.find(x => x.id === id).gangs.find(x => x.code === code);
    setLights({ tuya: id, code, on: !g.on }, b);
  });
  root.querySelectorAll("[data-gedit]").forEach(b => b.onclick = () => { gangEdit = b.dataset.gedit; drawLights(); });
  root.querySelectorAll("[data-gsave]").forEach(b => b.onclick = () => {
    const names = {};
    root.querySelectorAll("[data-gname]").forEach(i => { names[i.dataset.gname] = i.value; });
    gangEdit = "";
    setLights({ gang_names: { id: b.dataset.gsave, names } }, b);
  });
  root.querySelectorAll("[data-tbri]").forEach(s => s.onchange = () => setLights({ tuya: s.dataset.tbri, bri: +s.value, on: true }));
  root.querySelectorAll("[data-tpin]").forEach(b => b.onclick = () => setLights({ tv_home_toggle: b.dataset.tpin }, b));
  const tr = $("[data-trefresh]", root);
  if (tr) tr.onclick = () => setLights({ tuya_refresh: 1 }, tr);
  const rr = $("[data-remote-refresh]", root);
  if (rr) rr.onclick = () => setLights({ remote_refresh: true }, rr);
  root.querySelectorAll("[data-remote-key]").forEach(b => b.onclick = () => setLights({
    remote: { hub_id: b.dataset.remoteHub, id: b.dataset.remoteId, key: b.dataset.remoteKey }
  }, b));
  root.querySelectorAll("[data-pc]").forEach(b => b.onclick = () => pcAction(b.dataset.pc, b));
  root.querySelectorAll("[data-tvkey]").forEach(b => b.onclick = () => tvAction("key", { key: b.dataset.tvkey }, b));
  root.querySelectorAll("[data-tvin]").forEach(b => b.onclick = () => tvAction("input", { name: b.dataset.tvin }, b));
  root.querySelectorAll("[data-tvren]").forEach(b => b.onclick = () => {
    if (b.dataset.tvren === "edit") { tvEditInputs = true; drawLights(); return; }
    if (b.dataset.tvren === "cancel") { tvEditInputs = false; drawLights(); return; }
    const names = {};
    root.querySelectorAll("[data-tvname]").forEach(i => { names[i.dataset.tvname] = i.value; });
    tvEditInputs = false;
    tvAction("input_names", { names }, b);
  });
  root.querySelectorAll("[data-tvapp]").forEach(b => b.onclick = () => tvAction("app", { name: b.dataset.tvapp }, b));
  root.querySelectorAll("[data-tvpair]").forEach(b => b.onclick = () => b.dataset.tvpair === "start"
    ? tvAction("pair_start", {}, b) : tvAction("pair_finish", { pin: ($("#tvpin") || {}).value || "" }, b));
  root.querySelectorAll("[data-pccolor]").forEach(b => b.onclick = () =>
    pcAction("rgb", b, b.dataset.pccolor === "off" ? { on: false } : { color: b.dataset.pccolor, on: true }));
  const pb = $("[data-pcbri]", root);
  if (pb) pb.onchange = () => pcAction("rgb", null, { bri: +pb.value, on: true });
  root.querySelectorAll("[data-party]").forEach(b => b.onclick = () => {
    const [k, v] = b.dataset.party.split(":");
    setLights({ dev: "partylight", ...(k === "on" ? { on: v === "1" } : { [k]: v, on: true }) }, b);
  });
  root.querySelectorAll("[data-partyflag]").forEach(b => b.onclick = () =>
    setLights({dev: "partylight", [b.dataset.partyflag]: b.dataset.value === "1"}, b));
  const pr = $("[data-partyrefresh]", root);
  if (pr) pr.onclick = () => setLights({dev: "partylight", refresh: true}, pr);
  const pe = $("[data-partypattern]", root);
  if (pe) pe.onchange = () => setLights({dev: "partylight", pattern: pe.value, on: true});
  const pc = $("[data-partyrgb]", root);
  if (pc) pc.onchange = () => setLights({dev: "partylight", color: [1, 3, 5].map(i => parseInt(pc.value.slice(i, i + 2), 16)), on: true});
  const pv = $("[data-partyspeed]", root);
  if (pv) pv.onchange = () => setLights({dev: "partylight", speed: +pv.value, on: true});
  const pl = $("[data-partybri]", root);
  if (pl) pl.onchange = () => setLights({ dev: "partylight", bri: +pl.value, on: true });
  if (L.partylight?.busy) partyTimer = setTimeout(refreshPartyStatus, 4000);

  root.querySelectorAll("[data-adaptive-toggle]").forEach(b => b.onclick = () => {
    const key = b.dataset.adaptiveToggle;
    setAdaptive({ config: { [key]: !L.adaptive.config[key] } }, b);
  });
  root.querySelectorAll("[data-adaptive-action]").forEach(b => b.onclick = () =>
    setAdaptive({ action: b.dataset.adaptiveAction }, b));
  const adaptiveSave = $("[data-adaptive-save]", root);
  if (adaptiveSave) adaptiveSave.onclick = () => {
    const config = { lights: {} };
    root.querySelectorAll("[data-adaptive-num]").forEach(i => config[i.dataset.adaptiveNum] = Number(i.value));
    root.querySelectorAll("[data-adaptive-time]").forEach(i => config[i.dataset.adaptiveTime] = i.value);
    root.querySelectorAll("[data-adaptive-geo]").forEach(i =>
      config[i.dataset.adaptiveGeo] = i.value === "" ? null : Number(i.value));
    root.querySelectorAll("[data-adaptive-light]").forEach(i =>
      config.lights[i.dataset.adaptiveLight] = { enabled: i.checked });
    setAdaptive({ config }, adaptiveSave);
  };
  const ps = $("[data-playscene]", root);
  if (ps) ps.onchange = () => setLights({ play_scene: ps.value });
}

async function refreshPartyStatus() {
  if (tab !== "lights") return;
  try {
    const snapshot = await (await fetch("/api/lights", {signal:AbortSignal.timeout(8000)})).json();
    if (tab !== "lights" || !L || !snapshot.partylight) return;
    if (!pendingLights.size) {
      L.partylight = snapshot.partylight;
      const template = document.createElement("template");
      template.innerHTML = partyHTML(snapshot.partylight);
      for (const selector of [".lhead small", ".pnote"]) {
        const text = template.content.querySelector(selector);
        const status = document.querySelector("#lights .party-status " + selector);
        if (text && status) status.textContent = text.textContent;
      }
    }
    if (!snapshot.partylight.busy) return;
  } catch (_) { /* mantém os controles durante uma queda */ }
  clearTimeout(partyTimer);
  partyTimer = setTimeout(refreshPartyStatus, 5000);
}

function partyHTML(P) {
  if (!P || !P.configured) return "";
  const channels = P.rgb || [255, 140, 40];
  const rgb = channels.join(",");
  const hex = "#" + channels.map(c => Number(c).toString(16).padStart(2, "0")).join("");
  const effects = P.patterns || {freeze: "Congelar", neon: "Neon"};
  const count = (P.devices || []).length;
  const bri = P.bri ?? 60;
  const speed = P.speed ?? 50;
  const sw = (k, label) => `<button class="sw${P[k] === true ? " on" : ""}" data-partyflag="${k}"
    data-value="${P[k] === true ? 0 : 1}" aria-label="${label}"></button>`;
  const st = P.busy ? "Enviando pelo Bluetooth..." : P.ok === false ? `<span style="color:var(--err)">${esc(P.err)}</span>`
    : P.on ? `Aceso · ${P.bri}% · ${esc(effects[P.pattern] || P.pattern || "—")}` : "Apagado";
  const power = P.power_results || [];
  const total = power.filter(p => !p.missing).length;
  const accepted = power.filter(p => p.ok).length;
  const missing = power.reduce((n, p) => n + (p.missing || 0), 0);
  const powerStatus = power.length ? `${accepted}/${total} barras aceitaram${missing ? " · " + missing + " não encontrada(s)" : ""}` : "";
  const readback = P.verified === true ? "leitura confirmada" : P.verified === false ? "leitura divergente" : "";
  const note = [P.scan_at ? count + " barra(s) na última busca" : "Nenhuma busca concluída",
    P.active ? "última " + esc(P.active.serial || P.active.id || P.active.name) : "", powerStatus, readback]
    .filter(Boolean).join(" · ");
  return `<div class="lamp party-status${P.on ? " lit" : ""}" style="--glow:${rgb}">
      <div class="lhead"><i class="bulb"></i><div><b>JBL PartyLight</b><small>Bluetooth · ${st}</small></div>
        <button class="sw${P.on ? " on" : ""}" data-party="on:${P.on ? 0 : 1}" aria-label="ligar PartyLight"></button></div>
      <div class="plabel"><span>Brilho</span><b>${bri}%</b></div>
      <input type="range" min="3" max="100" value="${bri}" data-partybri aria-label="Brilho da PartyLight">
      <div class="swatches">${Object.entries(L.colors).map(([k, v]) =>
        `<button class="swatch${v.join(",") === rgb ? " on" : ""}" data-party="color:${k}" style="--c:${v.join(",")}" title="${COLOR_NAMES[k] || k}"></button>`).join("")}
        <label class="swatch pick" title="Cor personalizada"><input type="color" value="${hex}" data-partyrgb aria-label="Cor personalizada"></label></div>
      <div class="opts">
        <div class="opt"><div>Efeito</div><select data-partypattern>${Object.entries(effects).map(([k, v]) =>
          `<option value="${esc(k)}"${k === P.pattern ? " selected" : ""}>${esc(v)}</option>`).join("")}</select></div>
        <div class="opt"><div>Velocidade<small>${speed}</small></div>
          <input type="range" min="0" max="100" value="${speed}" data-partyspeed aria-label="Velocidade do efeito"></div>
        <div class="opt"><div>Luz traseira</div>${sw("rear", "Luz traseira")}</div>
        <div class="opt"><div>Reagir ao som</div>${sw("sound", "Reagir ao som")}</div>
        <div class="opt"><div>Auracast</div>${sw("auracast", "Auracast")}</div>
      </div>
      <button class="pbtn" data-partyrefresh>Buscar barras e consultar</button>
      <small class="dim pnote">${note}. Controle sincronizado.</small>
    </div>`;
}

function remotesHTML(R) {
  if (!R?.configured) return "";
  const message = remoteFeedback || (R.err ? { ok: false, message: R.err } : null);
  return `<h3>Controles de LED <button class="mini" data-remote-refresh aria-label="Atualizar controles">↻</button></h3>
    <p class="remote-feedback" role="status" aria-live="polite" style="color:var(${message?.ok ? "--ok" : "--err"})">${esc(message?.message || "")}</p>
    ${(R.devices || []).map(r => `<div class="lamp remote-card"><b>${esc(r.name)}</b>
      <small class="dim">${r.online ? "Controle pronto" : "Controle Universal fora do ar"}</small>
      <div class="remote-keys">${(r.keys || []).map(k => `<button data-remote-hub="${esc(r.hub_id)}" data-remote-id="${esc(r.id)}"
        data-remote-key="${esc(k.id)}"${r.online && R.ok ? "" : " disabled"}>${esc(k.name)}</button>`).join("")}</div>
      ${!r.keys?.length ? `<p class="dim">Nenhum botão aprendido disponível.</p>` : ""}</div>`).join("")}
    ${!R.devices?.length && !R.err ? `<p class="dim">Nenhum controle de LED disponível. Toque em ↻ para atualizar.</p>` : ""}
    ${R.message && R.message !== message?.message ? `<p class="dim lnote">${esc(R.message)}</p>` : ""}
    <p class="dim lnote">O envio não confirma o estado da luz.</p>`;
}

function tuyaHTML(T) {
  if (!T || !T.configured)
    return `<h3>Casa (Tuya)</h3><div class="opts"><div class="opt"><div>Aparelhos Tuya / Smart Life<small>Cole as chaves do projeto Tuya na aba Config para ver e controlar aqui</small></div></div></div>`;
  const sens = d => [d.sensors.temp != null ? `🌡️ ${d.sensors.temp}°C` : "", d.sensors.hum != null ? `💧 ${d.sensors.hum}%` : "",
                     d.sensors.door ? `🚪 ${d.sensors.door}` : "", d.sensors.motion != null ? (d.sensors.motion ? "🚶 Movimento agora" : "Sem movimento") : "",
                     d.sensors.bat != null && d.sensors.bat <= 30 ? `🪫 ${d.sensors.bat}%` : "",
                     d.meter && d.online ? `⚡ ${Math.round(d.meter.w)} W · ${(d.meter.kwh || 0).toLocaleString("pt-BR")} kWh hoje` : ""].filter(Boolean).join(" · ");
  const pinned = L.tv_home || [];
  const gangRow = d => `<div class="opt tdev tgangs${d.online ? "" : " off"}"><div>${esc(d.name)}<small>${d.online ? d.gangs.length + " botões" : "Fora do ar"}
        <button class="mini" data-gedit="${d.id}" title="Renomear botões">✏️</button></small>
      ${gangEdit === d.id
        ? `<div class="tvrow tvren">${d.gangs.map(g => `<input data-gname="${g.code}" value="${esc(g.name)}" maxlength="24">`).join("")}
             <button data-gsave="${d.id}">Salvar</button><button data-gedit="">Cancelar</button></div>`
        : `<div class="gangs">${d.gangs.map(g => `<div class="gang"><span>${esc(g.name)}</span>
             ${d.online ? `<button class="sw${g.on ? " on" : ""}" data-tgang="${d.id}|${g.code}" aria-label="ligar ${esc(g.name)}"></button>` : ""}</div>`).join("")}</div>`}
      </div></div>`;
  const row = d => d.gangs ? gangRow(d) : `<div class="opt tdev${d.online ? "" : " off"}"><div>${esc(d.name)}<small>${d.online ? ([d.switch ? (d.on ? "Ligado" : "Desligado") : "", sens(d)].filter(Boolean).join(" · ")) : "Fora do ar"}</small>
      ${d.bri_code && d.online ? `<input type="range" min="1" max="100" value="${d.bri || 50}" data-tbri="${d.id}">` : ""}</div>
      ${d.switch && d.online ? `<button class="sw${d.on ? " on" : ""}" data-tpower="${d.id}" aria-label="ligar ${esc(d.name)}"></button>` : ""}
      ${(d.meter || (d.kind === "sensor" && (d.sensors.temp != null || d.sensors.door || d.sensors.motion != null))) ? `<button class="pin${pinned.includes(d.id) ? " on" : ""}" data-tpin="${d.id}" title="Mostrar na TV">📺</button>` : ""}</div>`;
  const group = (title, kind) => { const ds = T.devices.filter(d => d.kind === kind);
    return ds.length ? `<h4 class="tgroup">${title}</h4><div class="opts">${ds.map(row).join("")}</div>` : ""; };
  return `<h3>Casa (Tuya) <button class="mini" data-trefresh>↻</button></h3>
    ${T.err ? `<p style="color:var(--err)">${esc(T.err)}</p>` : ""}
    ${group("Luzes e tomadas", "switch")}${group("Sensores", "sensor")}
    ${T.devices.some(d => d.kind === "sensor") ? `<p class="dim lnote" style="margin-top:.6em">Toque em 📺 para mostrar o sensor na tela Casa da TV.</p>` : ""}
    ${T.devices.length ? `<p class="dim lnote">${T.devices.filter(d => d.kind === "hidden").length} aparelhos ficam só no app Tuya (portões, gateways, controles infravermelho e botões).</p>`
      : T.ok ? `<p class="dim">Nenhum aparelho no projeto. Ligue a conta do app em <i>Devices › Link App Account</i>.</p>` : ""}`;
}

// ---- Configuração -----------------------------------------------------------

async function drawConfig() {
  if (TV) {
    $("#config").innerHTML = `<div class="form"><div class="card"><h3>Configure pelo celular</h3>
      <p style="font-size:1.6em">Abra no navegador: <b style="color:var(--accent)">http://gamehub.local:8080</b></p>
      <p class="dim">O celular precisa estar na mesma rede.</p></div></div>`;
    return;
  }
  const c = await (await fetch("/api/config")).json();
  const sec = (name, saved) => `<input type="password" name="${name}" autocomplete="off" placeholder="${saved ? "(salvo - deixe vazio para manter)" : "cole aqui"}">`;
  const txt = (name, v, ph = "") => `<input name="${name}" value="${esc(v)}" placeholder="${esc(ph)}" autocomplete="off">`;
  $("#config").innerHTML = `<form class="form" onsubmit="return false">
    <div class="card"><h3 style="color:var(--steam)">Steam</h3><ol>
      <li>Abra <a href="https://steamcommunity.com/dev/apikey" target="_blank">steamcommunity.com/dev/apikey</a>, entre, escreva <b>gamehub</b> em Domain Name e registre.</li>
      <li>Copie a <i>Key</i>. No perfil, deixe perfil e detalhes de jogos <b>públicos</b>.</li></ol>
      <label>Chave da API Steam</label>${sec("steam_key", c.steam_key)}
      <label>Link do perfil ou Steam ID</label>${txt("steam_id", c.steam_id, "https://steamcommunity.com/id/seunome")}</div>
    <div class="card"><h3 style="color:var(--ra)">RetroAchievements</h3><ol>
      <li>Em <a href="https://retroachievements.org/settings" target="_blank">retroachievements.org/settings</a>, copie a <i>Web API Key</i>.</li></ol>
      <label>Usuário</label>${txt("ra_user", c.ra_user)}<label>Web API Key</label>${sec("ra_key", c.ra_key)}</div>
    <div class="card"><h3 style="color:var(--xbox)">Xbox</h3><ol>
      <li>Em <a href="https://xbl.io" target="_blank">xbl.io</a>, entre com a conta Xbox e crie uma chave em <i>API Keys</i>.</li></ol>
      <label>Chave da OpenXBL</label>${sec("xbl_key", c.xbl_key)}</div>
    <div class="card"><h3 style="color:var(--psn)">PlayStation</h3><ol>
      <li>Entre em <a href="https://www.playstation.com" target="_blank">playstation.com</a>.</li>
      <li>No mesmo navegador abra <a href="https://ca.account.sony.com/api/v1/ssocookie" target="_blank">ca.account.sony.com/api/v1/ssocookie</a> e copie tudo.</li>
      <li>Vale uns 2 meses. Não mostre esse código para ninguém.</li></ol>
      <label>Código npsso</label>${sec("psn_npsso", c.psn_npsso)}</div>
    <div class="card"><h3 style="color:var(--sw1)">Switch 1 (desbloqueado)</h3><ol>
      <li>Com o <b>SwitchPresence-Rewritten</b> instalado no Atmosphère, escreva o IP do Switch (Configurações › Internet).</li></ol>
      <label>IP do Switch 1</label>${txt("sw1_ip", c.sw1_ip, "ex.: 192.168.3.50")}</div>
    <div class="card"><h3 style="color:var(--mister)">MiSTer FPGA</h3><ol>
      <li>No MiSTer, rode o <b>update_all</b> e ligue <i>Zaparoo</i> em <i>Tools &amp; Scripts</i>.</li>
      <li>Em <i>Scripts</i>, abra <b>zaparoo</b> e aceite iniciar junto com o MiSTer.</li>
      <li>Escreva abaixo o IP do MiSTer (no menu do MiSTer, aperte F1 ou veja no roteador). Também serve <b>mister.local</b>.</li></ol>
      <label>IP ou nome do MiSTer</label>${txt("mister_ip", c.mister_ip, "ex.: 192.168.3.60")}</div>
    <div class="card"><h3 style="color:var(--sw2)">Switch 2 (Controle Parental)</h3><ol>
      <li>Toque em <a href="/nintendo" target="_blank"><b>Entrar na conta Nintendo</b></a> e entre com a conta do app Controle Parental.</li>
      <li>Em <i>Selecionar esta pessoa</i>, segure o dedo no botão vermelho e escolha <i>Copiar endereço do link</i>. Cole abaixo.</li></ol>
      <label>Link copiado</label><input name="nx_link" autocomplete="off" placeholder="${c.nx_session ? "(conectado - cole só para trocar de conta)" : "npf54789befb391a838://auth#..."}"></div>
    <div class="card"><h3 style="color:#ff6a00">Tuya / Smart Life (luzes e sensores)</h3><ol>
      <li>Em <a href="https://platform.tuya.com" target="_blank">platform.tuya.com</a>, crie um projeto <i>Cloud</i> (Smart Home) no mesmo data center da sua conta do app.</li>
      <li>Em <i>Devices › Link App Account</i>, leia o QR code com o app Tuya/Smart Life.</li>
      <li>Em <i>Overview</i>, copie o <i>Access ID</i> e o <i>Access Secret</i>.</li></ol>
      <label>Access ID / Client ID</label>${txt("tuya_id", c.tuya_id)}
      <label>Access Secret / Client Secret</label>${sec("tuya_secret", c.tuya_secret)}
      <label>Data center</label><select name="tuya_region">${[["us", "Américas (Oeste) - comum no Brasil"], ["ueaz", "Américas (Leste)"],
        ["eu", "Europa (Central)"], ["weaz", "Europa (Oeste)"], ["in", "Índia"], ["cn", "China"]].map(([k, n]) =>
        `<option value="${k}"${k === (c.tuya_region || "us") ? " selected" : ""}>${n}</option>`).join("")}</select></div>
    <div class="card"><h3>Previsão do tempo (tela Casa)</h3><label>Cidade</label>${txt("city", c.city, "ex.: Campinas, SP")}</div>
    <div class="card"><h3>Energia (tela Casa)</h3><label>Tarifa em R$ por kWh (veja na conta de luz; 0 esconde o custo)</label>${txt("tarifa", c.tarifa || "", "ex.: 0,92")}</div>
    <div class="card"><h3>Geral</h3><label>Atualizar a cada (minutos)</label>${txt("refresh_min", c.refresh_min)}</div>
    <button class="btn" id="save">Salvar tudo</button>
    <button class="btn" id="refresh" style="background:var(--panel2)">Só buscar os dados de novo</button>
    <div class="msg" id="msg"></div></form>`;
  $("#save").onclick = async () => {
    const data = Object.fromEntries(new FormData($("#config form")));
    $("#msg").textContent = "Salvando...";
    const r = await (await fetch("/api/config", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(data) })).json();
    $("#msg").textContent = r.message;
    $("#msg").style.color = r.ok ? "var(--ok)" : "var(--err)";
    if (r.ok) setTimeout(drawConfig, 1500);
  };
  $("#refresh").onclick = async () => { await fetch("/api/refresh", { method: "POST" }); $("#msg").textContent = "Buscando..."; };
}

// ---------------------------------------------------------------------------
//  Aviso de conquista nova (só na TV)
// ---------------------------------------------------------------------------

const seen = JSON.parse(localStorage.getItem("gh_seen") || "{}");
const toastQ = [];
function checkNewAchs() {
  let changed = false;
  for (const pf of PF) {
    const mine = S.achs.filter(a => a.platform === pf && a.unlocked);
    if (!mine.length) continue;
    const newest = Math.max(...mine.map(a => a.unlocked));
    if (seen[pf] === undefined) { seen[pf] = newest; changed = true; continue; }   // 1ª vez: não avisa o histórico
    if (newest > seen[pf]) {
      mine.filter(a => a.unlocked > seen[pf]).sort((a, b) => a.unlocked - b.unlocked).slice(-5).forEach(a => toastQ.push(a));
      seen[pf] = newest; changed = true;
    }
  }
  if (changed) try { localStorage.setItem("gh_seen", JSON.stringify(seen)); } catch (e) {}
  nextToast();
}
let toastBusy = false;
function nextToast() {
  if (toastBusy || !toastQ.length) return;
  toastBusy = true;
  const a = toastQ.shift(), t = $("#toast");
  let pts = a.points ? ` · +${a.points} ${a.platform === "xbox" ? "G" : "pts"}` : "";
  t.innerHTML = `${img(a.img, "")}<div style="min-width:0"><small>CONQUISTA DESBLOQUEADA${esc(pts)}</small>
    <b class="ellipsis">${esc(a.title)}</b><span class="ellipsis" style="color:${color(a.platform)};display:block">${esc(a.game)}</span></div>`;
  wake();
  requestAnimationFrame(() => t.classList.add("on"));
  setTimeout(() => { t.classList.remove("on"); setTimeout(() => { toastBusy = false; nextToast(); }, 700); }, 7000);
}

// ---------------------------------------------------------------------------
//  TV: troca de aba sozinha e modo descanso
// ---------------------------------------------------------------------------

let lastInput = Date.now();
function idle() { lastInput = Date.now(); wake(); }
["pointerdown", "keydown", "wheel"].forEach(e => addEventListener(e, idle));

let summaryAt = 0;
setInterval(() => {
  if (!TV) return;
  const playing = PF.some(pf => S.profiles[pf]?.now_playing);
  if (tab === "summary" && (playing || Date.now() - summaryAt > 15000)) show("board");
  else if (tab === "board" && !playing && Date.now() - summaryAt > 60000) { summaryAt = Date.now(); show("summary"); }
}, 1000);

// Descanso: de madrugada, ou depois de 2 h sem ninguém jogar nada.
function wantRest() {
  if (!TV) return false;
  const h = new Date().getHours();
  const playing = PF.some(pf => S.profiles[pf]?.now_playing);
  const lastPlay = Math.max(0, ...S.games.map(g => g.last_played || 0));
  return !playing && (h >= 1 && h < 7 || Date.now() / 1000 - lastPlay > 2 * 3600 && Date.now() - lastInput > 10 * 60000);
}
function wake() { $("#rest").classList.remove("on"); }
let restImg = 0;
function tickRest() {
  const r = $("#rest");
  if (wantRest() && !toastBusy) r.classList.add("on"); else r.classList.remove("on");
  if (!r.classList.contains("on")) return;
  const d = new Date();
  $(".time", r).textContent = d.toLocaleTimeString("pt-BR", { hour: "2-digit", minute: "2-digit" });
  $(".date", r).textContent = d.toLocaleDateString("pt-BR", { weekday: "long", day: "numeric", month: "long" });
  const covers = S.games.filter(g => g.img).slice(0, 12);
  if (covers.length && d.getSeconds() % 30 === 0) {
    const g = covers[restImg++ % covers.length];
    $(".bg", r).style.backgroundImage = `url('${g.img}')`;
    $(".last", r).textContent = `Último: ${g.title} · ${NAMES[g.platform]}`;
  }
}

// ---------------------------------------------------------------------------
//  Atualização
// ---------------------------------------------------------------------------

let pollPending = false;
async function poll() {
  if (pollPending || document.hidden) return;
  pollPending = true;
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), 12000);
  try {
    const response = await fetch("/api/state", {signal: controller.signal});
    if (!response.ok) throw new Error("Estado indisponível");
    const r = await response.json();
    if (r.names) NAMES = r.names;
    S.shutdown = r.shutdown;
    S.temperature_history = r.temperature_history;
    S.energy_history = r.energy_history;
    S.pc = r.pc;
    if (tab === "cameras" && r.version === lastVersion) drawCameras();
    if (tab === "network" && r.version === lastVersion) drawNetwork();
    if (tab === "pcmonitors" && r.version === lastVersion) drawPCMonitors();
    if (tab === "temperatures" && r.version === lastVersion) drawHistory();
    if (tab === "shutdown" && r.version === lastVersion) drawShutdown();
    $("#status").textContent = r.fetching ? "Sincronizando perfis em segundo plano" : r.updated ? "Atualizado " + ago(r.updated) : "Aguardando dados...";
    if (r.version !== lastVersion) {
      lastVersion = r.version;
      S = r;
      statsCache = null;
      if (!["config", "detail", "lights", "tv", "consoles", "servidor", "futebol"].includes(tab)) render();
      else if (TV) drawBoard();
      if (TV) checkNewAchs();
    }
  } catch (e) {
    $("#status").textContent = "Sem conexão com o servidor";
  } finally {
    clearTimeout(timeout);
    pollPending = false;
  }
}
setInterval(() => {
  const d = new Date();
  $("#clock").textContent = d.toLocaleDateString("pt-BR", { day: "2-digit", month: "2-digit" }) + "  " +
    d.toLocaleTimeString("pt-BR", { hour: "2-digit", minute: "2-digit" });
  tickRest();
}, 1000);
setInterval(poll, 5000);
poll();
show(TV ? "board" : location.hash === "#servidor" ? "servidor" : "tv");
