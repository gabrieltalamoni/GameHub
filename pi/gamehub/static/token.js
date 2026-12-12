"use strict";
// Token de comando do site: quando há token salvo neste navegador
// (localStorage 'gamehub_token', aba Servidor), toda chamada POST leva o
// cabeçalho X-GameHub-Token que o Pi pode exigir (GAMEHUB_COMMAND_TOKEN).
// Sem token salvo, o fetch passa intacto — comportamento atual idêntico.
// Leituras (GET) nunca levam o token. Carregar antes dos outros scripts.
(function (global) {
  const KEY = "gamehub_token", HEADER = "X-GameHub-Token";
  const isCommand = method => String(method || "GET").toUpperCase() === "POST";
  function withToken(init, token) {
    if (!token || !init || !isCommand(init.method)) return init;
    const headers = new Headers(init.headers || {});
    if (!headers.has(HEADER)) headers.set(HEADER, token);
    return { ...init, headers };
  }
  const store = storage => storage || global.localStorage;
  function read(storage) {
    try { return store(storage).getItem(KEY) || ""; } catch { return ""; }
  }
  function save(value, storage) {
    const token = String(value || "").trim();
    try {
      if (token) store(storage).setItem(KEY, token);
      else store(storage).removeItem(KEY);
    } catch { /* navegador sem localStorage: segue sem token */ }
    return !!token;
  }
  function remove(storage) {
    try { store(storage).removeItem(KEY); } catch { /* idem */ }
  }
  const api = { KEY, HEADER, isCommand, withToken, read, save, remove,
                has: storage => !!read(storage) };
  if (typeof module !== "undefined" && module.exports) module.exports = api;
  if (global && global.document && global.fetch) {
    global.GameHubToken = api;
    const original = global.fetch.bind(global);
    global.fetch = (input, init) => {
      const token = read();
      if (!token) return original(input, init);
      if (typeof input === "string" || input instanceof URL)
        return original(input, withToken(init, token));
      if (input && isCommand(input.method) && !input.headers.has(HEADER)) {
        const headers = new Headers(input.headers);
        headers.set(HEADER, token);
        return original(new Request(input, { headers }), init);
      }
      return original(input, init);
    };
  }
})(typeof window !== "undefined" ? window : globalThis);
