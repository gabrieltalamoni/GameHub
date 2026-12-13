// GameHub: Football Hub. Busca própria em /api/football, só com a aba
// visível e em intervalo próprio; o poll geral não redesenha esta aba.
let futebolData = null, futebolLoading = false, futebolLiga = "CL";
let futebolMensagem = "";

const futebolDataHora = iso => {
  if (!iso) return "data a confirmar";
  const d = new Date(iso);
  return isNaN(d) ? esc(iso)
    : d.toLocaleString("pt-BR", { weekday: "short", day: "2-digit", month: "2-digit",
                                  hour: "2-digit", minute: "2-digit" });
};
const futebolIdade = segundos => {
  if (segundos == null) return "sem dado ainda";
  if (segundos < 90) return "agora";
  if (segundos < 3600) return `há ${Math.floor(segundos / 60)} min`;
  if (segundos < 86400) return `há ${Math.floor(segundos / 3600)} h`;
  return `há ${Math.floor(segundos / 86400)} dias`;
};
const futebolPlacar = p =>
  p.placar_mandante == null || p.placar_visitante == null
    ? "x" : `${p.placar_mandante} x ${p.placar_visitante}`;
const futebolStatus = p => ({
  ao_vivo: p.minuto ? `AO VIVO · ${p.minuto}'` : "AO VIVO",
  agendado: futebolDataHora(p.inicio),
  encerrado: "Encerrado · " + futebolDataHora(p.inicio),
  adiado: "Adiado",
}[p.status] || esc(p.status));

const futebolEhFavorito = (time, liga) =>
  (futebolData?.favoritos || []).some(f => f.liga === liga &&
    f.time.toLowerCase() === String(time).toLowerCase());
function futebolPartida(p) {
  return `<div class="futebol-jogo${p.status === "ao_vivo" ? " ao-vivo" : ""}">
    <div class="futebol-jogo-info">
      <span class="dim">${esc(p.liga_nome)} · ${futebolStatus(p)}</span>
      <b>${esc(p.mandante)} <span class="futebol-placar">${futebolPlacar(p)}</span> ${esc(p.visitante)}</b>
    </div>
    <button class="futebol-fav${futebolEhFavorito(p.mandante, p.liga) ? " on" : ""}" data-futebol-fav="${esc(p.mandante)}" data-liga="${esc(p.liga)}"
      title="Favoritar ${esc(p.mandante)}" aria-label="Favoritar ${esc(p.mandante)}">${futebolEhFavorito(p.mandante, p.liga) ? "★" : "☆"}</button>
    <button class="futebol-fav${futebolEhFavorito(p.visitante, p.liga) ? " on" : ""}" data-futebol-fav="${esc(p.visitante)}" data-liga="${esc(p.liga)}"
      title="Favoritar ${esc(p.visitante)}" aria-label="Favoritar ${esc(p.visitante)}">${futebolEhFavorito(p.visitante, p.liga) ? "★" : "☆"}</button>
  </div>`;
}
const futebolLista = (partidas, vazio) =>
  partidas && partidas.length ? partidas.map(futebolPartida).join("")
                               : `<p class="dim">${esc(vazio)}</p>`;

async function drawFutebol() {
  const target = $("#futebol");
  if (!target || futebolLoading || tab !== "futebol") return;
  futebolLoading = true;
  try {
    const response = await fetch("/api/football");
    if (!response.ok) throw Error();
    futebolData = await response.json();
    if (tab !== "futebol") return;
    renderFutebol();
  } catch (error) {
    if (tab === "futebol") target.innerHTML = `<div class="card futebol-card">
      <h2>⚽ Futebol</h2><p>Não foi possível consultar o Pi.</p>
      <button class="btn" onclick="drawFutebol()">Tentar novamente</button></div>`;
  } finally { futebolLoading = false; }
}

async function futebolPost(caminho, corpo) {
  try {
    const response = await fetch(caminho, {
      method: "POST", headers: { "Content-Type": "application/json" },
      body: JSON.stringify(corpo || {}) });
    const resultado = await response.json();
    futebolMensagem = resultado.message || "";
    if (!response.ok && response.status !== 429) throw Error(futebolMensagem);
  } catch (error) {
    futebolMensagem = error.message || "Não foi possível falar com o Pi.";
  }
  await drawFutebol();
}

function renderFutebol() {
  const d = futebolData;
  if (!d) return;
  if (!d.ligas.some(l => l.codigo === futebolLiga)) futebolLiga = d.ligas[0]?.codigo || "CL";
  const liga = d.ligas.find(l => l.codigo === futebolLiga) || d.ligas[0] || {};
  const favoritos = new Set((d.favoritos || []).map(f => f.liga + "|" + f.time.toLowerCase()));
  const ehFavorito = (time, codigo) => favoritos.has(codigo + "|" + String(time).toLowerCase());

  const avisoLive = d.live_ativo
    ? `<p class="futebol-aviso">🔴 ${esc(d.live_rotulo)}${d.live_erro ? " " + esc(d.live_erro) : ""}</p>`
    : `<p class="futebol-aviso dim">${esc(d.live_aviso)}</p>`;
  const semToken = d.token_configurado ? ""
    : `<p class="futebol-aviso dim">Sem o token gratuito da football-data.org
       (variável GAMEHUB_FOOTBALL_DATA_TOKEN no Pi): Champions League e
       Palmeiras vêm da TheSportsDB, truncada no gratuito e sem tabela da
       Champions nem artilharia.</p>`;

  const classificacao = liga.classificacao && liga.classificacao.length
    ? `<div class="futebol-tabela"><table>
        <thead><tr><th>#</th><th>Time</th><th>P</th><th>J</th><th>V</th><th>E</th>
        <th>D</th><th>GP</th><th>GC</th><th>SG</th><th>Forma</th><th></th></tr></thead>
        <tbody>${liga.classificacao.map(l => `<tr>
          <td>${esc(l.posicao ?? "–")}</td><td><b>${esc(l.time)}</b></td>
          <td><b>${esc(l.pontos)}</b></td><td>${esc(l.jogos)}</td><td>${esc(l.vitorias)}</td>
          <td>${esc(l.empates)}</td><td>${esc(l.derrotas)}</td><td>${esc(l.gols_pro)}</td>
          <td>${esc(l.gols_contra)}</td><td>${esc(l.saldo)}</td>
          <td>${(l.forma || []).map(f => `<span class="futebol-forma f-${esc(f)}">${esc(f)}</span>`).join("")}</td>
          <td><button class="futebol-fav${ehFavorito(l.time, liga.codigo) ? " on" : ""}"
            data-futebol-fav="${esc(l.time)}" data-liga="${esc(liga.codigo)}"
            aria-label="Alternar favorito ${esc(l.time)}">${ehFavorito(l.time, liga.codigo) ? "★" : "☆"}</button></td>
        </tr>`).join("")}</tbody></table></div>`
    : `<p class="dim">${esc(liga.classificacao_motivo ||
        "Classificação indisponível agora.")}${
        liga.erro ? " " + esc(liga.erro) : ""}</p>`;

  const artilharia = liga.artilharia_disponivel && liga.artilharia && liga.artilharia.length
    ? `<ol class="futebol-artilharia">${liga.artilharia.slice(0, 10).map(a =>
        `<li><b>${esc(a.jogador)}</b> <span class="dim">(${esc(a.time)})</span>
         — ${esc(a.gols)} gols${a.assistencias != null ? `, ${esc(a.assistencias)} assistências` : ""}</li>`).join("")}</ol>`
    : `<p class="dim">${esc(liga.artilharia_motivo || "Artilharia indisponível.")}</p>`;

  const noticias = d.noticias && d.noticias.itens.length
    ? d.noticias.itens.map(n => `<article class="futebol-noticia">
        <a href="${esc(n.link)}" target="_blank" rel="noopener"><b>${esc(n.titulo)}</b></a>
        ${n.resumo ? `<p>${esc(n.resumo)}</p>` : ""}
        <span class="dim">${esc(n.fonte)}${n.publicado_em ? " · " + futebolDataHora(n.publicado_em) : ""}</span>
      </article>`).join("")
    : `<p class="dim">Notícias indisponíveis agora.${
        d.noticias && d.noticias.erro ? " " + esc(d.noticias.erro) : ""}</p>`;

  const notificacoes = d.notificacoes && d.notificacoes.length
    ? d.notificacoes.slice(0, 10).map(n =>
        `<p class="futebol-notificacao">${esc(n.texto)}
         <span class="dim">· ${futebolDataHora(new Date(n.criado_em * 1000).toISOString())}</span></p>`).join("")
    : `<p class="dim">Nenhuma notificação ainda. Favorite um time para receber
       avisos de início, gol e fim de jogo.</p>`;

  $("#futebol").innerHTML = `
    <div class="futebol-topo">
      <div><h2>⚽ Futebol</h2>
      <p class="dim">Só UEFA Champions League e Palmeiras, em qualquer competição.</p>
      <p class="dim">Atualizado ${futebolIdade(d.idade_segundos)}${
        d.ligas.some(l => l.desatualizado && l.disponivel)
          ? " · parte dos dados está desatualizada (último dado bom mantido)" : ""}</p></div>
      <button class="btn futebol-botao" id="futebol-atualizar">Atualizar agora</button>
    </div>
    ${futebolMensagem ? `<p role="status">${esc(futebolMensagem)}</p>` : ""}
    ${avisoLive}${semToken}
    <div class="card futebol-card"><h3>Ao vivo</h3>
      ${d.ao_vivo.length ? futebolLista(d.ao_vivo, "")
        : `<p class="dim">Nenhum jogo ao vivo nas fontes agora.${
            d.live_ativo ? "" : " Com o ao vivo desligado, um jogo em andamento pode aparecer só como agendado ou com placar atrasado."}</p>`}
    </div>
    <div class="card futebol-card"><h3>Próximos jogos</h3>
      ${futebolLista(d.proximas.slice(0, 12), "Nenhum jogo próximo nas fontes agora.")}</div>
    <div class="card futebol-card"><h3>Resultados recentes</h3>
      ${futebolLista(d.recentes.slice(0, 12), "Nenhum resultado recente nas fontes agora.")}</div>
    <div class="card futebol-card"><h3>Champions League e Palmeiras</h3>
      <div class="futebol-ligas">${d.ligas.map(l =>
        `<button class="futebol-liga${l.codigo === futebolLiga ? " on" : ""}"
           data-futebol-liga="${esc(l.codigo)}">${esc(l.nome)}</button>`).join("")}</div>
      <p class="dim">${esc(liga.nome || "")}${liga.fonte ? " · fonte: " + esc(liga.fonte) : ""}
        · atualizado ${futebolIdade(liga.idade_segundos)}${
        liga.desatualizado && liga.disponivel ? " · desatualizado" : ""}</p>
      ${classificacao}
      <h4>Artilharia</h4>${artilharia}
    </div>
    <div class="card futebol-card"><h3>⭐ Favoritos</h3>
      ${d.favoritos.length
        ? d.favoritos.map(f => `<p><b>${esc(f.time)}</b>
            <span class="dim">(${esc((d.ligas.find(l => l.codigo === f.liga) || {}).nome || f.liga)})</span>
            <button class="futebol-fav on" data-futebol-fav="${esc(f.time)}" data-liga="${esc(f.liga)}"
              aria-label="Remover favorito ${esc(f.time)}">★</button></p>`).join("")
        : `<p class="dim">Nenhum favorito. O Palmeiras é o favorito inicial;
           toque na estrela de um time da Champions para acompanhar também.</p>`}
      <h4>Notificações de favoritos</h4>
      <button class="btn futebol-botao" id="futebol-notificacoes">
        ${d.notificacoes_ligadas ? "Desligar notificações" : "Ligar notificações"}</button>
      ${notificacoes}
    </div>
    <div class="card futebol-card"><h3>Notícias do Palmeiras e da Champions</h3>
      <p class="dim">Atualizado ${futebolIdade(d.noticias.idade_segundos)}${
        d.noticias.desatualizado && d.noticias.itens.length ? " · desatualizado" : ""}</p>
      ${noticias}</div>
    <footer class="futebol-fontes dim">
      ${(d.fontes || []).map(f => `<p>${esc(f.atribuicao)}</p>`).join("")}
      <p>Dado geral atualizado ${futebolIdade(d.idade_segundos)}. Sem dado
         inventado: o que a fonte não entrega aparece como indisponível.</p>
    </footer>`;

  $("#futebol-atualizar").onclick = async () => {
    futebolMensagem = "Atualizando em segundo plano…";
    renderFutebol();
    await futebolPost("/api/football/refresh", {});
    setTimeout(drawFutebol, 4000);
  };
  $("#futebol-notificacoes").onclick = () =>
    futebolPost("/api/football/notifications", { ligadas: !d.notificacoes_ligadas });
  document.querySelectorAll("[data-futebol-liga]").forEach(botao =>
    botao.onclick = () => { futebolLiga = botao.dataset.futebolLiga; renderFutebol(); });
  document.querySelectorAll("[data-futebol-fav]").forEach(botao =>
    botao.onclick = () => futebolPost("/api/football/favorites",
      { time: botao.dataset.futebolFav, liga: botao.dataset.liga }));
}

// Intervalo próprio: só busca com a aba visível.
setInterval(() => { if (typeof tab !== "undefined" && tab === "futebol") drawFutebol(); }, 60000);
