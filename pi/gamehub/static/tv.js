// GameHub TV - telas para a TV, controladas pelo celular (/api/display)
// SPDX-License-Identifier: GPL-3.0-or-later
"use strict";

const PF = ["steam", "ra", "xbox", "psn", "sw1", "sw2", "mister"];
const NAME = { steam: "Steam", ra: "RetroAchievements", xbox: "Xbox", psn: "PlayStation", sw1: "Switch 1", sw2: "Switch 2", mister: "MiSTer FPGA" };
const SHORT = { steam: "Steam", ra: "RetroAch.", xbox: "Xbox", psn: "PlayStation", sw1: "Switch 1", sw2: "Switch 2", mister: "MiSTer" };
const C = pf => `var(--${pf})`;
const $ = q => document.querySelector(q);

let S = { profiles: {}, games: [], achs: [], display: {} };
let stats = null, statsAt = 0, version = -1;
let current = "", rotIndex = 0, rotSince = 0;

// Proporção física informada somente na URL do quiosque. Não altera o celular,
// a Guition nem outros navegadores. Retirar ?aspect=... restaura a escala normal.
function fitViewport() {
  const ratios = { "3:2": 3 / 2, "16:10": 16 / 10, "16:9": 16 / 9 };
  const requested = new URLSearchParams(location.search).get("aspect");
  const ratio = Object.hasOwn(ratios, requested) ? ratios[requested] : innerWidth / innerHeight;
  const height = innerWidth / ratio;
  const root = document.documentElement;
  root.style.setProperty("--panel-height", `${height}px`);
  root.style.setProperty("--panel-scale-y", String(innerHeight / height));
  root.dataset.layout = ratio <= 1.65 ? "tall" : "wide";
  document.querySelectorAll("#ambient canvas").forEach(canvas => {
    canvas.width = 320;
    canvas.height = Math.round(320 / ratio);
  });
  ambientUrl = "";
  if (current) ambient();
}
addEventListener("resize", fitViewport);

// ---------------------------------------------------------------------------
//  Utilidades
// ---------------------------------------------------------------------------

const esc = s => String(s ?? "").replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
// Imagens passam pelo Pi, que guarda uma cópia já no tamanho certo.
const px = (u, w = 480) => u ? `/img?w=${w}&u=${encodeURIComponent(u)}` : "";
const bgimg = (u, w = 480) => u ? `background-image:url('${px(u, w)}')` : "";
function ago(t) {
  if (!t) return "";
  const d = Date.now() / 1000 - t;
  if (d < 90) return "agora";
  if (d < 3600) return `há ${Math.floor(d / 60)} min`;
  if (d < 86400) return `há ${Math.floor(d / 3600)} h`;
  if (d < 172800) return "ontem";
  if (d < 2592000) return `há ${Math.floor(d / 86400)} dias`;
  return new Date(t * 1000).toLocaleDateString("pt-BR", { day: "2-digit", month: "short" });
}
function hrs(m) {
  if (!m) return "";
  if (m < 60) return `${m} min`;
  const h = Math.floor(m / 60);
  return h >= 10 ? `${h} h` : `${h} h ${m % 60 ? (m % 60) + " min" : ""}`.trim();
}
function ring(done, total, pf, size = 100) {
  const pct = total > 0 ? Math.min(1, done / total) : 0, r = 42, L = 2 * Math.PI * r;
  return `<svg class="ring" viewBox="0 0 ${size} ${size}"><circle class="bg" cx="50" cy="50" r="${r}"/>
    <circle class="fg" cx="50" cy="50" r="${r}" stroke="${pct >= 1 ? "var(--gold)" : C(pf)}"
      stroke-dasharray="${L}" stroke-dashoffset="${L * (1 - pct)}"/><text x="50" y="50">${Math.round(pct * 100)}%</text></svg>`;
}
const same = (a, b) => (a || "").toLowerCase() === (b || "").toLowerCase();
const findGame = (pf, name) => S.games.find(g => g.platform === pf && (same(g.title, name) || (name || "").startsWith(g.title + " (")));
const playingPf = () => PF.find(pf => S.profiles[pf]?.ok && S.profiles[pf].now_playing);

// O jogo em destaque: o que está aberto agora, senão o último jogado.
function heroData() {
  const pf = playingPf();
  if (pf) {
    const p = S.profiles[pf], g = findGame(pf, p.now_playing);
    return { pf, live: true, title: p.now_playing, g, img: p.now_img || g?.img, wide: p.now_img ? p.now_wide : g?.wide,
             sub: pf === "ra" ? p.presence : g?.subtitle, since: session(pf, p.now_playing) };
  }
  const g = S.games[0];
  return g ? { pf: g.platform, live: false, title: g.title, g, img: g.img, wide: g.wide, sub: g.subtitle } : null;
}
const sessions = {};
function session(pf, title) {
  if (!sessions[pf] || sessions[pf].t !== title) sessions[pf] = { t: title, s: Date.now() / 1000 };
  return sessions[pf].s;
}
const gameAchs = (pf, title, n) => S.achs.filter(a => a.platform === pf && same(a.game_title, title)).slice(0, n);

// ---------------------------------------------------------------------------
//  Telas
// ---------------------------------------------------------------------------

function painel() {
  const h = heroData();
  let hero = `<div class="glass hero"><div class="info"><h1 style="color:var(--dim)">Nenhum jogo ainda</h1>
    <div class="empty">Configure as plataformas pelo celular: http://gamehub.local:8080</div></div></div>`;
  if (h) {
    const g = h.g, icons = gameAchs(h.pf, g?.title || h.title, 6);
    hero = `<div class="glass hero" style="--c:${C(h.pf)}">
      <div class="art cover${h.wide ? " wide" : ""}" style="${bgimg(h.img, 900)}"></div>
      <div class="info">
        <span class="pill${h.live ? " live" : ""}">${h.live ? "JOGANDO AGORA" : "ÚLTIMO JOGO"}</span>
        <h1>${esc(h.title)}</h1>
        <div class="meta"><span class="badge" style="--c:${C(h.pf)}">${NAME[h.pf]}</span>
          ${h.live ? `<span>sessão <b>${ago(h.since).replace("há ", "") || "começando"}</b></span>` : `<span>${ago(g?.last_played)}</span>`}
          ${g?.play_min ? `<span><b>${hrs(g.play_min)}</b> jogadas</span>` : ""}
          ${h.sub ? `<span class="ell" style="max-width:24vw">${esc(h.sub)}</span>` : ""}</div>
        ${g && g.total > 0 ? `<div class="prog">${ring(g.achieved, g.total, h.pf)}
          <div><div class="label">Conquistas</div><div style="font-size:1.6rem;font-family:Outfit"><b>${g.achieved}</b> <span style="color:var(--dim)">de ${g.total}</span></div>
          <div class="icons" style="margin-top:.6vw">${icons.map(a => `<div class="cover" style="${bgimg(a.img, 200)}"></div>`).join("")}</div></div></div>` : ""}
      </div></div>`;
  }
  const feed = S.achs.slice(0, (S.home || []).length ? 3 : 7).map(a => `<div class="fi" style="--c:${C(a.platform)}">
      <div class="cover" style="${bgimg(a.img, 200)}"></div>
      <div class="t"><b class="ell">${esc(a.title)}</b><small class="ell" style="display:block">${esc(a.game)}</small></div>
      <div class="w">${ago(a.unlocked)}${a.points ? `<em>+${a.points}${a.platform === "xbox" ? " G" : ""}</em>` : ""}</div></div>`).join("");
  const tiles = S.games.slice(0, 7).map(g => `<div class="tile" style="--c:${C(g.platform)}">
      <div class="cover" style="${bgimg(g.img)}"></div><span class="ell">${esc(g.title)}</span><i></i></div>`).join("");
  const home = casa();
  return `<div class="painel">${hero}
    <div class="side">${home}
      <div class="glass feed"><div class="label">Últimas conquistas</div><div class="list">${feed || '<div class="empty">Nenhuma ainda</div>'}</div></div></div>
    <div class="recent">${tiles}</div></div>`;
}

// ---- Bloco "Casa": sensores Tuya escolhidos no celular ----------------------

const nf = v => Number(v).toLocaleString("pt-BR", { minimumFractionDigits: 1, maximumFractionDigits: 1 });
const hhmm = t => t ? new Date(t * 1000).toLocaleTimeString("pt-BR", { hour: "2-digit", minute: "2-digit" }) : "";
const orderedWindows = home => home.filter(x => x.kind === "window")
  .sort((a, b) => String(a.name || "").localeCompare(String(b.name || ""), "pt-BR", { numeric: true, sensitivity: "base" }));
// Cor da temperatura: azul (frio) → verde → âmbar → vermelho (quente)
function tcol(t) {
  const stops = [[12, [90, 160, 255]], [20, [80, 210, 200]], [25, [120, 220, 120]], [29, [255, 190, 70]], [34, [255, 90, 70]]];
  if (t <= stops[0][0]) return `rgb(${stops[0][1]})`;
  for (let i = 1; i < stops.length; i++) if (t <= stops[i][0]) {
    const [a, ca] = stops[i - 1], [b, cb] = stops[i], k = (t - a) / (b - a);
    return `rgb(${ca.map((c, j) => Math.round(c + (cb[j] - c) * k))})`;
  }
  return `rgb(${stops[stops.length - 1][1]})`;
}
const prevWin = {};
const isNight = () => { const h = new Date().getHours(); return h < 6 || h >= 18; };
function tcard(x) {
    const span = Math.max(.1, x.max - x.min), pos = Math.round((x.temp - x.min) * 100 / span);
    return `<div class="tcard${x.online ? "" : " off"}" style="--t:${tcol(x.temp)};--lo:${tcol(x.min)};--hi:${tcol(x.max)}">
      <div class="nm ell">${esc(x.name)}</div>
      <div class="tv"><b>${nf(x.temp)}</b><span>°C</span>${x.hum != null ? `<em>💧 ${x.hum}%</em>` : ""}</div>
      <div class="rng"><i style="left:${pos}%"></i></div>
      <div class="mm"><span>↓ <b>${nf(x.min)}°</b> ${hhmm(x.min_at)}</span><span>↑ <b>${nf(x.max)}°</b> ${hhmm(x.max_at)}</span></div></div>`;
}
function win(x) {
    const was = prevWin[x.id] ?? x.open, night = isNight();
    return `<div class="wcard${x.online ? "" : " off"}">
      <div class="win${was ? " open" : ""}${night ? " night" : ""}" data-id="${x.id}" data-want="${x.open ? 1 : 0}">
        <div class="sky"><i></i></div><div class="curt l"></div><div class="curt r"></div>
        <div class="pane l"></div><div class="pane r"></div><div class="sill"></div></div>
      <b class="ell">${esc(x.name)}</b>
      <small class="${x.open ? "isopen" : ""}">${x.open ? "Aberta" : "Fechada"}${x.since ? " · " + ago(x.since).replace("há ", "") : ""}</small></div>`;
}
function casa() {
  const H = S.home || [];
  if (!H.length) return "";
  const temps = H.filter(x => x.kind === "temp"), wins = orderedWindows(H);
  return `<div class="glass casa"><div class="label">Casa</div>
    ${temps.length ? `<div class="temps">${temps.map(tcard).join("")}</div>` : ""}
    ${wins.length ? `<div class="wins">${wins.map(win).join("")}</div>` : ""}</div>`;
}
// Depois de desenhar: janelas que mudaram de estado animam abrindo/fechando.
function settleWindows() {
  document.querySelectorAll(".win[data-want]").forEach(w => {
    const want = w.dataset.want === "1";
    prevWin[w.dataset.id] = want;
    if (w.classList.contains("open") !== want) setTimeout(() => w.classList.toggle("open", want), 400);
  });
}

// ---- Tela Casa: a casa inteira, sem jogos ------------------------------------

const DOW = ["Dom", "Seg", "Ter", "Qua", "Qui", "Sex", "Sáb"];
const EV_ICON = { window: "🪟", gate: "🚪", motion: "🚶" };
function gate(x) {
  const h = new Date().getHours(), long = x.open && x.since && Date.now() / 1000 - x.since > 600;
  const alert = x.open && (long || h < 6);
  return `<div class="gate${x.open ? " open" : ""}${alert ? " alert" : ""}${x.online ? "" : " off"}">
    <div class="gv"><i></i><i></i><i></i><i></i><i></i></div>
    <div class="gt"><b class="ell">${esc(x.name)}</b>
      <small>${x.open ? `Aberto${x.since ? " há " + ago(x.since).replace("há ", "") : ""}`
                      : `Fechado${x.last_open ? " · aberto pela última vez " + (ago(x.last_open) === "agora" ? "agora" : (Date.now() / 1000 - x.last_open < 86400 ? "às " + hhmm(x.last_open) : ago(x.last_open))) : ""}`}</small></div>
    <span class="chip">${x.open ? "ABERTO" : "FECHADO"}</span></div>`;
}
function motionCard(x) {
  const d = new Date(), mid = new Date(d.getFullYear(), d.getMonth(), d.getDate()).getTime() / 1000;
  const pct = t => ((t - mid) / 864).toFixed(2);
  const recent = x.last_seen && Date.now() / 1000 - x.last_seen < 120;
  return `<div class="glass motion${recent || x.motion ? " live" : ""}"><div class="label">${esc(x.name)} · movimento</div>
    <div class="ms"><i class="dotp"></i><div><b>${x.last_seen ? (ago(x.last_seen) === "agora" ? "Agora" : ago(x.last_seen).replace("há", "Há")) : "Sem registro"}</b>
      <small>${x.last_seen ? "última pessoa às " + hhmm(x.last_seen) : "nos últimos 7 dias"} · ${(x.today || []).length} hoje</small></div></div>
    <div class="ruler">${(x.today || []).map(t => `<i style="left:${pct(t)}%"></i>`).join("")}<em style="left:${pct(Date.now() / 1000)}%"></em></div>
    <div class="rx"><span>0h</span><span>6h</span><span>12h</span><span>18h</span><span>24h</span></div></div>`;
}
function energyCard(P) {
  const tar = S.tarifa || 0, wNow = P.reduce((s, x) => s + (x.online ? x.w : 0), 0), kwh = P.reduce((s, x) => s + (x.kwh || 0), 0);
  const top = Math.max(50, ...P.map(x => x.w || 0));
  const kw = v => v >= 10 ? Math.round(v).toLocaleString("pt-BR") : v.toLocaleString("pt-BR", { maximumFractionDigits: 2 });
  return `<div class="glass energy"><div class="label">Energia</div>
    <div class="etot"><div><b>${Math.round(wNow).toLocaleString("pt-BR")}</b><span>W agora</span></div>
      <div><b>${kw(kwh)}</b><span>kWh hoje${tar ? ` · R$ ${(kwh * tar).toLocaleString("pt-BR", { minimumFractionDigits: 2, maximumFractionDigits: 2 })}` : ""}</span></div></div>
    <div class="plugs">${P.map(x => `<div class="plug${x.online && x.on ? " on" : ""}${x.online ? "" : " off"}">
      <i></i><span class="ell">${esc(x.name)}</span>
      <div class="pbar"><em style="width:${Math.round((x.w || 0) * 100 / top)}%"></em></div>
      <b>${x.online ? (x.on ? Math.round(x.w) + " W" : "desligada") : "fora do ar"}</b><small>${kw(x.kwh || 0)} kWh</small></div>`).join("")}</div></div>`;
}
function casaScreen() {
  const H = S.home || [], W = S.weather || {}, L = S.lights_on || [], E = S.events || [];
  const temps = H.filter(x => x.kind === "temp"), wins = orderedWindows(H);
  const gates = H.filter(x => x.kind === "gate"), mot = H.filter(x => x.kind === "motion"), plugs = H.filter(x => x.kind === "plug");
  if (!H.length) return `<div class="empty" style="padding:4vw">Escolha os sensores no celular: aba 💡 Luzes › Casa (Tuya) › 📺</div>`;
  const fc = W.ok ? `<div class="fc">
      <div class="now"><span class="ic">${W.now.icon}</span><div><b>${nf(W.now.temp)}°</b><small>${esc(W.now.text)} · ${esc(W.city)}</small></div></div>
      <div class="days">${W.days.slice(0, 3).map((d, i) => `<div><span>${i === 0 ? "Hoje" : i === 1 ? "Amanhã" : DOW[new Date(d.date + "T12:00").getDay()]}</span>
        <i>${d.icon}</i><b>${Math.round(d.max)}°</b><small>${Math.round(d.min)}°</small>${d.rain ? `<em>💧${d.rain}%</em>` : ""}</div>`).join("")}</div></div>`
    : W.err ? `<div class="fc"><small class="dimx">${esc(W.err)}</small></div>` : "";
  return `<div class="casascr">
    <div class="glass col clima"><div class="label">Clima</div>${fc}<div class="temps">${temps.map(tcard).join("")}</div></div>
    <div class="glass col aber"><div class="label">Janelas e portões</div>
      ${wins.length ? `<div class="wins">${wins.map(win).join("")}</div>` : ""}
      <div class="gates">${gates.map(gate).join("")}</div></div>
    <div class="col3">${mot.map(motionCard).join("")}${plugs.length ? energyCard(plugs) : ""}
      <div class="glass lights"><div class="label">Luzes acesas</div>
        ${L.length ? `<div class="lon">${L.map(l => `<div class="li" style="--g:${l.rgb || "150,160,180"}"><i></i><span class="ell">${esc(l.name)}</span>${l.bri ? `<small>${l.bri}%</small>` : ""}</div>`).join("")}</div>`
                   : `<div class="empty" style="font-size:1rem">Tudo apagado</div>`}</div></div>
    <div class="glass tl"><div class="label">Linha do tempo</div>
      <div class="evs">${E.slice(0, 7).map(e => `<div class="ev${e.open ? " op" : ""}"><span class="ei">${EV_ICON[e.icon] || "•"}</span>
        <div><b>${hhmm(e.t)}</b><small>${esc(e.text)}</small></div></div>`).join("") || '<div class="empty">Nada nas últimas 24 h</div>'}</div></div>
  </div>`;
}

function foco() {
  const h = heroData();
  if (!h) return painel();
  const g = h.g, icons = gameAchs(h.pf, g?.title || h.title, 8);
  return `<div class="foco" style="--c:${C(h.pf)}"><div class="full" style="${bgimg(h.img, 1600)}"></div>
    <div class="txt">
      <span class="pill${h.live ? " live" : ""}" style="--c:${C(h.pf)}">${h.live ? "JOGANDO AGORA" : "ÚLTIMO JOGO"}</span>
      <span class="badge" style="--c:${C(h.pf)};font-size:1.1rem">${NAME[h.pf]}${h.sub ? " · " + esc(h.sub) : ""}</span>
      <h1>${esc(h.title)}</h1>
      <div class="big">
        <div><div class="label">${h.live ? "Sessão" : "Jogado"}</div><div class="num">${h.live ? (ago(h.since).replace("há ", "") || "agora") : ago(g?.last_played)}</div></div>
        ${g?.play_min ? `<div><div class="label">Tempo total</div><div class="num">${hrs(g.play_min)}</div></div>` : ""}
        ${g && g.total > 0 ? `<div><div class="label">Conquistas</div><div class="num">${g.achieved}<span style="color:var(--dim)">/${g.total}</span></div></div>` : ""}
      </div>
      ${icons.length ? `<div class="icons">${icons.map(a => `<div class="cover" style="${bgimg(a.img, 200)}"></div>`).join("")}</div>` : ""}
    </div></div>`;
}

function conquistas() {
  const list = S.achs.slice(0, 8);
  return `<div class="mural"><h2>Conquistas recentes</h2>${list.map(a => {
    let pts = a.points ? `+${a.points}${a.platform === "xbox" ? " G" : " pts"}` : "";
    if (a.platform === "psn" && a.kind) pts = { platinum: "Platina", gold: "Ouro", silver: "Prata", bronze: "Bronze" }[a.kind] || "";
    return `<div class="glass acard" style="--c:${C(a.platform)}">
      <div class="cover" style="${bgimg(a.img, 200)}"></div>
      <b>${esc(a.title)}</b><p>${esc(a.desc)}</p>
      <span class="badge ell" style="--c:${C(a.platform)}">${esc(a.game_title || a.game)}</span>
      <div class="foot"><span>${ago(a.unlocked)}</span><span class="pts">${esc(pts)}</span></div></div>`;
  }).join("") || '<div class="empty">Nenhuma conquista ainda</div>'}</div>`;
}

function galeria() {
  const list = S.games.filter(g => g.img).slice(0, 12);
  return `<div class="galeria"><h2>Jogados recentemente</h2>${list.map(g => `<div class="gcard" style="--c:${C(g.platform)}">
      <div class="cover" style="${bgimg(g.img)}"></div><i>${SHORT[g.platform]}</i>
      <div class="t"><b class="ell">${esc(g.title)}</b><small>${[hrs(g.play_min), ago(g.last_played)].filter(Boolean).join(" · ")}</small></div></div>`).join("")}</div>`;
}

function semana() {
  if (!stats) return `<div class="empty">Carregando estatísticas...</div>`;
  const P = stats.platforms;
  const min7 = PF.reduce((s, pf) => s + (P[pf]?.min_7d || 0), 0);
  const a7 = PF.reduce((s, pf) => s + (P[pf]?.achs_7d || 0), 0);
  const a30 = PF.reduce((s, pf) => s + (P[pf]?.achs_30d || 0), 0);
  const mx = Math.max(1, ...PF.map(pf => P[pf]?.min_7d || 0)), md = Math.max(1, ...stats.days.map(d => d.achs));
  return `<div class="semana">
    <div class="glass kpi"><div class="label">Jogado nos últimos 7 dias</div><div class="num">${hrs(min7) || "0 min"}</div></div>
    <div class="glass kpi"><div class="label">Conquistas na semana</div><div class="num">${a7}</div><small>${a30} nos últimos 30 dias</small></div>
    <div class="glass kpi"><div class="label">Mais jogado do mês</div>
      <div class="num ell" style="font-size:2.2rem;margin-top:1vw">${esc(stats.top_month[0]?.title || "—")}</div>
      <small>${stats.top_month[0] ? hrs(stats.top_month[0].minutes) + " · " + NAME[stats.top_month[0].platform] : ""}</small></div>
    <div class="glass box"><div class="label">Tempo por plataforma</div>
      ${PF.map(pf => `<div class="hb" style="--c:${C(pf)}"><span style="color:${C(pf)}">${SHORT[pf]}</span>
        <div class="track"><i style="width:${Math.round((P[pf]?.min_7d || 0) * 100 / mx)}%"></i></div><span>${hrs(P[pf]?.min_7d) || "—"}</span></div>`).join("")}
      <small style="color:var(--faint)">RetroAchievements e Xbox não informam horas.</small></div>
    <div class="glass box"><div class="label">Mais jogados no mês</div>
      ${stats.top_month.slice(0, 4).map(t => `<div class="tg"><div class="cover" style="${bgimg(t.img)}"></div>
        <div><b class="ell">${esc(t.title)}</b><span class="badge" style="--c:${C(t.platform)}">${NAME[t.platform]}</span></div>
        <span class="h">${hrs(t.minutes)}</span></div>`).join("") || '<div class="empty">Ainda juntando dados</div>'}</div>
    <div class="glass box"><div class="label">Conquistas por dia</div>
      <div class="cols">${stats.days.map(d => `<div style="height:${Math.round(d.achs * 100 / md)}%"></div>`).join("")}</div>
      <div class="colx">${stats.days.map((d, i) => `<span>${i % 3 ? "" : d.day}</span>`).join("")}</div></div>
  </div>`;
}

function relogio() {
  const d = new Date(), g = S.games[0];
  return `<div class="relogio">
    <div class="t">${d.toLocaleTimeString("pt-BR", { hour: "2-digit", minute: "2-digit" })}</div>
    <div class="d">${d.toLocaleDateString("pt-BR", { weekday: "long", day: "numeric", month: "long" })}</div>
    ${g ? `<div class="glass l"><div class="cover" style="${bgimg(g.img)}"></div><div><div class="label">Último jogo</div>
      <b>${esc(g.title)}</b> <span class="badge" style="--c:${C(g.platform)}">${NAME[g.platform]}</span></div></div>` : ""}
  </div>`;
}

const SCREENS = { casa: casaScreen, painel, foco, conquistas, galeria, semana, relogio };

// ---------------------------------------------------------------------------
//  Qual tela mostrar agora
// ---------------------------------------------------------------------------

function wantRest(d) {
  if (!d.rest_enabled || Date.now() / 1000 < (d.rest_snooze_until || 0)) return false;
  const h = new Date().getHours(), night = d.rest_from <= d.rest_to ? (h >= d.rest_from && h < d.rest_to)
                                                                 : (h >= d.rest_from || h < d.rest_to);
  const last = Math.max(0, ...S.games.map(g => g.last_played || 0));
  const idle = d.rest_idle_hours > 0 && Date.now() / 1000 - last > d.rest_idle_hours * 3600 && !(d.mode === "fixed" && d.fixed === "casa");
  return !playingPf() && (night || idle);
}

function pickScreen() {
  const d = S.display || {};
  if (playingPf() && d.focus_when_playing && (d.mode !== "fixed" || d.fixed === "casa")) return "foco";
  if (wantRest(d)) return "relogio";
  if (d.mode === "fixed") return SCREENS[d.fixed] ? d.fixed : "painel";
  const rot = (d.rotate || ["painel"]).filter(s => SCREENS[s]);
  if (!rot.length) return "painel";
  if (Date.now() - rotSince > (d.interval || 30) * 1000) { rotIndex = (rotIndex + 1) % rot.length; rotSince = Date.now(); }
  return rot[rotIndex % rot.length];
}

function show(name, force) {
  if (name === current && !force) return;
  const el = $("#s-" + name);
  el.innerHTML = SCREENS[name]();
  settleWindows();
  if (name !== current) {
    document.querySelectorAll(".screen").forEach(s => s.classList.toggle("on", s === el));
    current = name;
  }
  document.body.classList.toggle("rest", name === "relogio");
  document.body.classList.toggle("home", name === "casa");
  const d = S.display || {}, rot = d.mode === "rotate" ? (d.rotate || []) : [];
  $("#dots").innerHTML = rot.length > 1 && rot.includes(name) ? rot.map(r => `<i class="${r === name ? "on" : ""}"></i>`).join("") : "";
  ambient();
}

// Fundo da tela inteira segue a capa do jogo em destaque.
let ambientUrl = "", ambientFlip = false;
function ambient() {
  const h = heroData(), url = current === "relogio" || current === "galeria" ? (S.games[rotIndex % 6]?.img || "") : (h?.img || "");
  if (url === ambientUrl) return;
  ambientUrl = url;
  ambientFlip = !ambientFlip;
  const [on, off] = ambientFlip ? [$(".layer.a"), $(".layer.b")] : [$(".layer.b"), $(".layer.a")];
  if (!url) { off.classList.remove("on"); on.classList.remove("on"); return; }
  const im = new Image();
  im.onload = () => {
    // Desenha pequeno e já desfocado; o navegador só estica (leve para o Pi 3B).
    const ctx = on.getContext("2d"), W = on.width, H = on.height;
    const k = Math.max(W / im.width, H / im.height), w = im.width * k, h = im.height * k;
    ctx.clearRect(0, 0, W, H);
    ctx.filter = "blur(14px) saturate(1.5) brightness(.8)";   // desfoca aqui, em tamanho pequeno (barato)
    ctx.drawImage(im, (W - w) / 2, (H - h) / 2, w, h);
    on.classList.add("on");
    off.classList.remove("on");
  };
  im.src = px(url, 320);
}

// ---------------------------------------------------------------------------
//  Topo: plataformas e relógio
// ---------------------------------------------------------------------------

function topbar() {
  $("#platforms").innerHTML = PF.map(pf => {
    const p = S.profiles[pf] || {};
    if (!p.configured) return "";
    const cls = p.now_playing ? "ok play" : p.ok ? "ok" : p.error ? "err" : "";
    return `<div class="pchip ${cls}" style="--c:${C(pf)}"><i></i>${SHORT[pf]}</div>`;
  }).join("");
}
function clock() {
  const d = new Date();
  $("#time").textContent = d.toLocaleTimeString("pt-BR", { hour: "2-digit", minute: "2-digit" });
  $("#date").textContent = d.toLocaleDateString("pt-BR", { weekday: "long", day: "numeric", month: "long" });
}

// ---------------------------------------------------------------------------
//  Aviso de conquista nova
// ---------------------------------------------------------------------------

const seen = JSON.parse(localStorage.getItem("ghtv_seen") || "{}"), queue = [];
let toastBusy = false;
function checkNew() {
  let ch = false;
  for (const pf of PF) {
    const mine = S.achs.filter(a => a.platform === pf && a.unlocked);
    if (!mine.length) continue;
    const newest = Math.max(...mine.map(a => a.unlocked));
    if (seen[pf] === undefined) { seen[pf] = newest; ch = true; continue; }   // 1ª vez: não avisa o histórico
    if (newest > seen[pf]) {
      if (S.display?.toasts !== false)
        mine.filter(a => a.unlocked > seen[pf]).sort((a, b) => a.unlocked - b.unlocked).slice(-5).forEach(a => queue.push(a));
      seen[pf] = newest; ch = true;
    }
  }
  if (ch) try { localStorage.setItem("ghtv_seen", JSON.stringify(seen)); } catch (e) {}
  nextToast();
}
function nextToast() {
  if (toastBusy || !queue.length) return;
  toastBusy = true;
  const a = queue.shift(), t = $("#toast");
  t.style.setProperty("--c", C(a.platform));
  t.innerHTML = `<div class="cover" style="${bgimg(a.img, 200)}"></div><div style="min-width:0">
    <small>CONQUISTA DESBLOQUEADA${a.points ? ` · +${a.points}${a.platform === "xbox" ? " G" : " PTS"}` : ""}</small>
    <b class="ell">${esc(a.title)}</b><span class="ell" style="display:block">${esc(a.game)}</span></div>`;
  t.classList.add("on");
  setTimeout(() => { t.classList.remove("on"); setTimeout(() => { toastBusy = false; nextToast(); }, 900); }, 8000);
}

// ---------------------------------------------------------------------------
//  Laço
// ---------------------------------------------------------------------------

async function poll() {
  try {
    const r = await (await fetch("/api/state", { cache: "no-store" })).json();
    const changed = r.version !== version || JSON.stringify(r.display) !== JSON.stringify(S.display)
                    || JSON.stringify([r.home, r.events, r.weather, r.lights_on]) !== JSON.stringify([S.home, S.events, S.weather, S.lights_on]);
    S = r;
    if (changed) {
      version = r.version;
      topbar();
      checkNew();
      if (Date.now() - statsAt > 120000) {
        stats = await (await fetch("/api/stats", { cache: "no-store" })).json();
        statsAt = Date.now();
      }
      if (current) show(current, true);   // redesenha a tela atual com os dados novos
    }
  } catch (e) { /* servidor reiniciando: tenta de novo */ }
}

setInterval(clock, 1000);
setInterval(() => { if (S.version !== undefined) show(pickScreen()); }, 1000);
setInterval(() => { if (current === "relogio" || current === "foco" || current === "casa") show(current, true); }, 30000);
setInterval(poll, 5000);
fitViewport();
clock();
poll().then(() => show(pickScreen(), true));
