// mods.js — IA de mudanças do Radar (⚙ Configurar → 4. IA de mudanças)
// Você descreve a mudança, a IA (Groq, a mesma chave do chat) escreve um "mod" (CSS ou JavaScript),
// você testa, salva neste navegador ou publica para todos (mods.json no GitHub, com o seu token).
// Os mods rodam por cima do Radar sem mexer no código dele: desligar ou apagar um mod desfaz a mudança.
// Modo de segurança: abra o Radar com ?semmods=1 para carregar sem nenhum mod.
(function () {
  'use strict';
  const REPO = 'vovo301/nft-farm-adventure', RAMO = 'claude/wonderful-curie-2umq45', ARQ = 'dashboard-radar/mods.json';
  const SEGURO = new URLSearchParams(location.search).has('semmods');
  const g$ = (id) => document.getElementById(id);
  const escH = (s) => String(s).replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
  const lerLocal = () => { try { return JSON.parse(localStorage.getItem('radar_mods') || '[]'); } catch (e) { return []; } };
  const gravarLocal = (l) => { try { localStorage.setItem('radar_mods', JSON.stringify(l)); } catch (e) { /* cheio */ } };
  const desligados = () => { try { return JSON.parse(localStorage.getItem('radar_modsOff') || '{}'); } catch (e) { return {}; } };

  const M = { publicados: [], locais: lerLocal(), ativos: new Map(), erros: {}, teste: null, sha: null, hooks: [] };

  // ---------- API que os mods recebem ----------
  // radar.S (estado), radar.$ (getElementById), radar.render(), radar.aoRender(fn), radar.css(texto),
  // radar.intervalo(fn, ms), radar.esc(texto), radar.fmt(n, casas)
  function api(id) {
    const limpar = [];
    return {
      limpar,
      radar: {
        get S() { return typeof S !== "undefined" ? S : undefined; },
        $: g$, esc: escH,
        fmt: (n, d = 2) => (isFinite(n) ? Number(n).toLocaleString('pt-BR', { minimumFractionDigits: d, maximumFractionDigits: d }) : '--'),
        render: () => window.render(),
        aoRender: (fn) => { const h = { id, fn }; M.hooks.push(h); limpar.push(() => { M.hooks = M.hooks.filter((x) => x !== h); }); },
        css: (t) => { const st = document.createElement('style'); st.dataset.mod = id; st.textContent = t; document.head.appendChild(st); limpar.push(() => st.remove()); },
        intervalo: (fn, ms) => { const t = setInterval(() => { try { fn(); } catch (e) { erro(id, e); } }, Math.max(1000, ms)); limpar.push(() => clearInterval(t)); },
        elemento: (html, onde = 'macro', posicao = 'beforebegin') => { const alvo = g$(onde) || document.body; alvo.insertAdjacentHTML(posicao, `<div data-mod="${escH(id)}">${html}</div>`); const el = alvo.parentElement.querySelector(`[data-mod="${CSS.escape(id)}"]`) || document.querySelector(`[data-mod="${CSS.escape(id)}"]`); limpar.push(() => document.querySelectorAll(`[data-mod="${CSS.escape(id)}"]`).forEach((x) => x.remove())); return el; },
      },
    };
  }
  function erro(id, e) { M.erros[id] = String(e && e.message || e); console.warn('[mod ' + id + ']', e); desenharLista(); }

  // render() do Radar chama os mods depois de desenhar
  function ligarRender() {
    if (typeof window.render !== 'function' || window.render._mods) return;
    const orig = window.render;
    const novo = function () { const r = orig.apply(this, arguments); for (const h of M.hooks) { try { h.fn(); } catch (e) { erro(h.id, e); } } return r; };
    novo._mods = true; window.render = novo;
  }

  function aplicar(mod) {
    desaplicar(mod.id);
    const a = api(mod.id);
    try {
      if (mod.tipo === 'css') a.radar.css(mod.codigo);
      else new Function('radar', '"use strict";\n' + mod.codigo)(a.radar);
      delete M.erros[mod.id];
    } catch (e) { erro(mod.id, e); }
    M.ativos.set(mod.id, a.limpar);
  }
  function desaplicar(id) { const l = M.ativos.get(id); if (l) { l.forEach((f) => { try { f(); } catch (e) { /* ok */ } }); M.ativos.delete(id); } }
  const todos = () => { const loc = new Map(M.locais.map((m) => [m.id, m])); return [...M.publicados.filter((m) => !loc.has(m.id)).map((m) => ({ ...m, origem: 'publicado' })), ...M.locais.map((m) => ({ ...m, origem: M.publicados.some((p) => p.id === m.id) ? 'alterado aqui' : 'só neste navegador' }))]; };
  function aplicarTodos() {
    [...M.ativos.keys()].forEach(desaplicar);
    if (SEGURO) return;
    const off = desligados();
    for (const m of todos()) if (!off[m.id]) aplicar(m);
    try { window.render(); } catch (e) { /* ok */ }
  }

  // ---------- IA (Groq) ----------
  function contextoTela() {
    const ids = [...document.querySelectorAll('[id]')].filter((e) => !e.closest('#modsBox') && !/^(m|g)(Cv|Xh)$/.test(e.id)).slice(0, 220)
      .map((e) => `#${e.id} <${e.tagName.toLowerCase()}${e.className && typeof e.className === 'string' ? ' .' + e.className.split(/\s+/).slice(0, 2).join('.') : ''}> ${(e.textContent || '').trim().replace(/\s+/g, ' ').slice(0, 40)}`);
    const st = (typeof S !== "undefined" && S) || {};
    const niveis = (st.levels || []).map((l) => `${l.tk}: regime ${l.regime}, flip ${Math.round(l.flip)}, PW ${l.pw1}, CW ${l.cw1}, bloco ${l.block}`).slice(0, 16);
    const cot = Object.entries(st.quotes || {}).slice(0, 30).map(([k, q]) => `${k}=${q && q.price}`).join(' ');
    return `ELEMENTOS DA TELA (id, tag, classe, texto):\n${ids.join('\n')}\n\nVARIÁVEIS CSS: --bg --panel --panel2 --line --border --text --muted --accent --green --green2 --red --red2 --yellow --purple --orange --cyan\n\nESTADO (window.S): S.levels = níveis GEX por ativo [{tk, regime 'AMO'|'AMP', flip, emMin, emMax, pw1, cw1, block, sig1, auto, g:{strikes:[{k,call,put}], perfil:[{s,g}], netGex, ivAtm, spotRef}}]; S.quotes = cotações {TICKER:{price, prev, open, high, low, time, src}}; S.gex.ativos (mesmos dados crus); S.termo (termômetro); S.sel (ativo selecionado).\nNíveis agora:\n${niveis.join('\n')}\nCotações: ${cot}\n\nMODS JÁ INSTALADOS:\n${todos().map((m) => `- ${m.id} (${m.tipo}): ${m.nome}`).join('\n') || '(nenhum)'}`;
  }
  const SISTEMA = `Você altera o "Radar GEX" (página HTML de um único arquivo, em português) escrevendo MODS que rodam por cima dela, sem acesso ao código-fonte.
Responda SOMENTE um JSON: {"nome": "título curto", "tipo": "css" ou "js", "codigo": "...", "explicacao": "1-3 frases em português para o usuário", "id": "id-curto-sem-espacos"}.
- tipo "css": só CSS (cores, tamanhos, esconder/mostrar elementos por #id ou .classe). Prefira CSS quando bastar.
- tipo "js": corpo de função que recebe o objeto radar:
  radar.S (estado ao vivo), radar.$(id), radar.render(), radar.aoRender(fn) (roda fn depois de cada atualização da tela, use para manter algo atualizado), radar.css(texto), radar.intervalo(fn, ms), radar.elemento(html, idAlvo='macro', posicao='beforebegin') (insere um bloco e devolve o elemento), radar.esc(texto), radar.fmt(numero, casas).
  Não use eval, não carregue scripts de fora, não use fetch para outros sites a não ser que o pedido peça, não apague dados do localStorage. Tudo que você criar deve ser removível (use radar.elemento/radar.css/radar.intervalo/radar.aoRender, que o sistema desfaz sozinho).
- Para MUDAR um mod existente, use o mesmo id dele e devolva o código completo novo.
- Código curto, robusto (cheque se o elemento/dado existe), sem comentários longos.`;

  async function gerar(pedido, base) {
    const key = (g$('kGroq') && g$('kGroq').value.trim()) || '';
    if (!key) throw new Error('cole a chave da Groq em ⚙ 3. Chaves de API (é grátis em console.groq.com)');
    const msgs = [{ role: 'system', content: SISTEMA + '\n\n' + contextoTela() }];
    if (base) msgs.push({ role: 'user', content: `Mod atual (id ${base.id}, tipo ${base.tipo}):\n${base.codigo}` + (M.erros[base.id] ? `\nErro ao rodar: ${M.erros[base.id]}` : '') });
    msgs.push({ role: 'user', content: pedido });
    const r = await fetch('https://api.groq.com/openai/v1/chat/completions', {
      method: 'POST', headers: { 'Content-Type': 'application/json', Authorization: 'Bearer ' + key },
      body: JSON.stringify({ model: (g$('mGroq') && g$('mGroq').value.trim()) || 'llama-3.3-70b-versatile', temperature: 0.2, max_tokens: 2500, response_format: { type: 'json_object' }, messages: msgs }),
    });
    if (!r.ok) { let m = ''; try { m = (await r.json()).error.message; } catch (e) { /* ok */ } throw new Error('Groq HTTP ' + r.status + (m ? ' — ' + m : '')); }
    const j = JSON.parse((await r.json()).choices[0].message.content);
    if (!j.codigo || !/^(css|js)$/.test(j.tipo)) throw new Error('a IA não devolveu um mod válido; tente descrever de outro jeito');
    j.id = String(base ? base.id : (j.id || 'mod')).toLowerCase().replace(/[^a-z0-9-]+/g, '-').slice(0, 40) || 'mod';
    if (!base && todos().some((m) => m.id === j.id)) j.id += '-' + Date.now().toString(36).slice(-4);
    return j;
  }

  // ---------- GitHub (publicar para todos) ----------
  async function gh(metodo, corpo) {
    const tk = localStorage.getItem('radar_ghToken') || '';
    if (!tk) throw new Error('cole um token do GitHub (permissão Contents: Read and write só neste repositório)');
    const r = await fetch(`https://api.github.com/repos/${REPO}/contents/${ARQ}` + (metodo === 'GET' ? `?ref=${encodeURIComponent(RAMO)}` : ''), {
      method: metodo, headers: { Authorization: 'Bearer ' + tk, Accept: 'application/vnd.github+json' }, body: corpo ? JSON.stringify(corpo) : undefined,
    });
    if (!r.ok && !(metodo === 'GET' && r.status === 404)) { let m = ''; try { m = (await r.json()).message; } catch (e) { /* ok */ } throw new Error('GitHub HTTP ' + r.status + (m ? ' — ' + m : '')); }
    return r.status === 404 ? null : r.json();
  }
  async function publicar(lista, msg) {
    const atual = await gh('GET');                       // sha mais novo (outro navegador pode ter publicado)
    const txt = JSON.stringify(lista.map(({ id, nome, tipo, codigo, explicacao, criado }) => ({ id, nome, tipo, codigo, explicacao, criado })), null, 1);
    const b64 = btoa(unescape(encodeURIComponent(txt)));
    await gh('PUT', { message: 'Radar: ' + msg + ' (IA de mudanças)', content: b64, branch: RAMO, ...(atual && atual.sha ? { sha: atual.sha } : {}) });
    M.publicados = JSON.parse(txt);
  }

  // ---------- tela ----------
  function montar() {
    const dr = g$('drawer'); if (!dr || g$('modsBox')) return;
    dr.insertAdjacentHTML('beforeend', `
    <div id="modsBox">
      <div class="sec"><span>4. IA de mudanças (muda o Radar sem precisar de programador)</span>
        <span class="links"><a href="https://github.com/settings/personal-access-tokens/new" target="_blank" rel="noopener">↗ Token do GitHub (para publicar)</a></span></div>
      <p class="hint">Descreva o que quer mudar (ex.: "deixe o fundo preto", "mostre a distância do preço até o Gamma Flip em % em cada card", "esconda o EWZ", "alerta sonoro quando o WIN cruzar o flip"). A IA usa a sua chave Groq (item 3). Você vê o código, testa e escolhe: <b>salvar neste navegador</b> ou <b>publicar para todos</b> (grava <code>mods.json</code> no GitHub; quem abrir o Radar recebe). Desligar ou apagar um mod desfaz a mudança. Se algo quebrar a tela, abra o Radar com <code>?semmods=1</code> no fim do endereço.${SEGURO ? ' <b style="color:var(--yellow)">Modo de segurança ligado: nenhum mod foi carregado.</b>' : ''}</p>
      <div class="f" style="margin-bottom:6px"><label for="modPedido">O que você quer mudar?</label><textarea id="modPedido" rows="3" style="width:100%;resize:vertical;background:var(--panel2);color:var(--text);border:1px solid var(--border);border-radius:6px;padding:6px"></textarea></div>
      <div style="display:flex;gap:6px;flex-wrap:wrap;align-items:center"><button class="btn" id="modGerar" type="button">🤖 Gerar mudança</button><span class="hint" id="modStatus" style="margin:0"></span></div>
      <div id="modProposta" style="display:none;margin-top:8px;border:1px solid var(--border);border-radius:8px;padding:8px">
        <div><b id="modNome"></b> <span class="hint" id="modTipo" style="margin:0"></span></div>
        <div class="hint" id="modExpl" style="margin:4px 0"></div>
        <textarea id="modCodigo" rows="9" spellcheck="false" style="width:100%;font:12px/1.4 Consolas,monospace;background:#0b1020;color:#e2e8f0;border:1px solid var(--border);border-radius:6px;padding:6px"></textarea>
        <div style="display:flex;gap:6px;flex-wrap:wrap;margin-top:6px">
          <button class="btn" id="modTestar" type="button">▶ Testar agora</button>
          <button class="btn" id="modSalvar" type="button">💾 Salvar neste navegador</button>
          <button class="btn" id="modPublicar" type="button">🌐 Publicar para todos</button>
          <button class="btn" id="modDescartar" type="button">✖ Descartar</button>
        </div>
      </div>
      <div style="margin-top:10px"><b>Mods instalados</b> <span class="hint" style="margin:0">(desligue para desfazer)</span></div>
      <div id="modLista" style="margin-top:4px"></div>
      <div class="grid-f" style="margin-top:8px">
        <div class="f"><label for="ghToken">Token do GitHub (só para publicar; fica neste navegador)</label><input id="ghToken" type="password" autocomplete="off" placeholder="github_pat_…"></div>
        <div class="f"><label>&nbsp;</label><div style="display:flex;gap:6px"><button class="btn" id="modExportar" type="button">⇩ Exportar</button><button class="btn" id="modImportar" type="button">⇧ Importar</button></div></div>
      </div>
    </div>`);
    g$('ghToken').value = localStorage.getItem('radar_ghToken') || '';
    g$('ghToken').addEventListener('change', () => localStorage.setItem('radar_ghToken', g$('ghToken').value.trim()));
    const status = (t, cor) => { const s = g$('modStatus'); s.textContent = t; s.style.color = cor || ''; };
    let proposta = null, base = null;
    const mostrar = (p) => { proposta = p; g$('modProposta').style.display = ''; g$('modNome').textContent = p.nome || p.id; g$('modTipo').textContent = `(${p.tipo === 'css' ? 'CSS' : 'JavaScript'} · id ${p.id})`; g$('modExpl').textContent = p.explicacao || ''; g$('modCodigo').value = p.codigo; };
    const lerProposta = () => ({ ...proposta, codigo: g$('modCodigo').value, criado: proposta.criado || new Date().toISOString() });
    const fecharTeste = () => { if (M.teste) { desaplicar('__teste'); M.teste = null; aplicarTodos(); } };
    g$('modGerar').onclick = async () => {
      const pedido = g$('modPedido').value.trim(); if (!pedido) return status('Escreva o que quer mudar.', 'var(--yellow)');
      status('⏳ A IA está escrevendo a mudança…'); g$('modGerar').disabled = true;
      try { mostrar(await gerar(pedido, base)); status(base ? 'Mudança no mod "' + base.id + '" pronta. Teste antes de salvar.' : 'Pronto. Teste antes de salvar.', 'var(--green2)'); }
      catch (e) { status('⚠ ' + e.message, 'var(--red2)'); }
      finally { g$('modGerar').disabled = false; }
    };
    g$('modTestar').onclick = () => { if (!proposta) return; const p = lerProposta(); fecharTeste(); desaplicar(p.id); M.teste = p; aplicar({ ...p, id: '__teste' }); try { window.render(); } catch (e) { /* ok */ } status(M.erros.__teste ? '⚠ Erro: ' + M.erros.__teste + ' (clique em Gerar de novo para a IA corrigir)' : '✔ Aplicado só para ver. Salve ou descarte.', M.erros.__teste ? 'var(--red2)' : 'var(--green2)'); if (M.erros.__teste) base = { ...p, id: p.id }; };
    g$('modDescartar').onclick = () => { fecharTeste(); proposta = null; base = null; g$('modProposta').style.display = 'none'; status(''); };
    const guardarLocal = (p) => { M.locais = M.locais.filter((m) => m.id !== p.id).concat([p]); gravarLocal(M.locais); const off = desligados(); delete off[p.id]; localStorage.setItem('radar_modsOff', JSON.stringify(off)); };
    g$('modSalvar').onclick = () => { if (!proposta) return; const p = lerProposta(); delete M.erros.__teste; M.teste = null; desaplicar('__teste'); guardarLocal(p); aplicarTodos(); desenharLista(); g$('modProposta').style.display = 'none'; proposta = null; base = null; g$('modPedido').value = ''; status('✔ Salvo neste navegador.', 'var(--green2)'); };
    g$('modPublicar').onclick = async () => {
      if (!proposta) return; const p = lerProposta(); status('⏳ Publicando no GitHub…');
      try {
        const lista = M.publicados.filter((m) => m.id !== p.id).concat([p]);
        await publicar(lista, (M.publicados.some((m) => m.id === p.id) ? 'muda ' : 'novo ') + 'mod ' + p.id);
        M.locais = M.locais.filter((m) => m.id !== p.id); gravarLocal(M.locais);
        M.teste = null; desaplicar('__teste'); aplicarTodos(); desenharLista(); g$('modProposta').style.display = 'none'; proposta = null; base = null; g$('modPedido').value = '';
        status('✔ Publicado. Quem abrir o Radar (ou recarregar com Ctrl+F5) já recebe.', 'var(--green2)');
      } catch (e) { status('⚠ ' + e.message, 'var(--red2)'); }
    };
    g$('modLista').addEventListener('click', async (ev) => {
      const b = ev.target.closest('button'); if (!b) return; const id = b.dataset.id, m = todos().find((x) => x.id === id); if (!m) return;
      if (b.dataset.acao === 'liga') { const off = desligados(); if (off[id]) delete off[id]; else off[id] = 1; localStorage.setItem('radar_modsOff', JSON.stringify(off)); aplicarTodos(); desenharLista(); }
      if (b.dataset.acao === 'muda') { base = m; g$('modPedido').value = ''; g$('modPedido').placeholder = `O que mudar em "${m.nome || m.id}"?` + (M.erros[id] ? ' (ou só clique em Gerar para corrigir o erro)' : ''); if (M.erros[id] && !g$('modPedido').value) g$('modPedido').value = 'Corrija o erro deste mod.'; mostrar(m); g$('modPedido').focus(); status('Editando "' + id + '": descreva a mudança e clique em Gerar, ou edite o código e salve.'); }
      if (b.dataset.acao === 'apaga') {
        if (!confirm(`Apagar o mod "${m.nome || id}"?` + (m.origem !== 'só neste navegador' ? '\n\nEle está publicado: OK apaga para todos (precisa do token do GitHub).' : ''))) return;
        M.locais = M.locais.filter((x) => x.id !== id); gravarLocal(M.locais);
        if (M.publicados.some((x) => x.id === id)) { try { await publicar(M.publicados.filter((x) => x.id !== id), 'apaga mod ' + id); } catch (e) { status('⚠ ' + e.message, 'var(--red2)'); } }
        aplicarTodos(); desenharLista();
      }
    });
    g$('modExportar').onclick = () => { const a = document.createElement('a'); a.href = URL.createObjectURL(new Blob([JSON.stringify(todos(), null, 1)], { type: 'application/json' })); a.download = 'radar-mods.json'; a.click(); };
    g$('modImportar').onclick = () => { const i = document.createElement('input'); i.type = 'file'; i.accept = '.json'; i.onchange = async () => { try { const l = JSON.parse(await i.files[0].text()); l.filter((m) => m && m.id && m.codigo && /^(css|js)$/.test(m.tipo)).forEach(guardarLocal); aplicarTodos(); desenharLista(); status('✔ Importado neste navegador.', 'var(--green2)'); } catch (e) { status('⚠ Arquivo inválido', 'var(--red2)'); } }; i.click(); };
    desenharLista();
  }
  function desenharLista() {
    const el = g$('modLista'); if (!el) return;
    const off = desligados(), l = todos();
    el.innerHTML = l.length ? l.map((m) => `<div style="display:flex;gap:6px;align-items:center;padding:4px 0;border-bottom:1px solid var(--line)">
      <span style="flex:1;min-width:0"><b>${escH(m.nome || m.id)}</b> <span class="hint" style="margin:0">${m.tipo === 'css' ? 'CSS' : 'JS'} · ${escH(m.origem)}${off[m.id] ? ' · desligado' : ''}</span>${M.erros[m.id] ? `<br><span style="color:var(--red2)">⚠ ${escH(M.erros[m.id])}</span>` : ''}</span>
      <button class="btn" type="button" data-acao="liga" data-id="${escH(m.id)}">${off[m.id] ? 'Ligar' : 'Desligar'}</button>
      <button class="btn" type="button" data-acao="muda" data-id="${escH(m.id)}">Mudar</button>
      <button class="btn" type="button" data-acao="apaga" data-id="${escH(m.id)}">Apagar</button></div>`).join('') : '<span class="hint" style="margin:0">Nenhum mod ainda.</span>';
  }

  // ---------- início ----------
  async function iniciar() {
    ligarRender();
    montar();
    try { const r = await fetch('mods.json?t=' + Math.floor(Date.now() / 60e3), { cache: 'no-store' }); if (r.ok) { const l = await r.json(); if (Array.isArray(l)) M.publicados = l; } } catch (e) { /* sem mods publicados */ }
    aplicarTodos(); desenharLista();
  }
  window.RadarMods = { lista: todos, aplicarTodos };
  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', () => setTimeout(iniciar, 0)); else setTimeout(iniciar, 0);
})();
