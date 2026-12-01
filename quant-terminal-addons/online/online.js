// online.js — o "servidor" da versão online do Quant Terminal, rodando dentro do navegador.
// A tela do terminal pergunta coisas ao servidor (/api/...); aqui essas perguntas são respondidas com os arquivos
// publicados no site: velas do WIN e do WDO (dados/*.csv, da B3, com ~15 min de atraso), indicadores (custom/),
// e os seus desenhos e listas, que ficam guardados neste aparelho (localStorage).
(function () {
  var realFetch = window.fetch.bind(window);
  var SIMBOLOS = { 'CSV:WIN': 'WIN', 'CSV:WDO': 'WDO', 'CSV:BIT': 'BIT' };
  var NOMES = { WIN: 'Mini indice WIN (B3, atraso ~15 min)', WDO: 'Mini dolar WDO (B3, atraso ~15 min)', BIT: 'Futuro de Bitcoin BIT (B3, atraso ~15 min)' };
  var ESTADO = 'qt-online-estado';
  var PADRAO = {
    watchlists: { Main: ['CSV:WIN', 'CSV:WDO', 'CSV:BIT'] },
    activeWatchlist: 'Main',
    layout: '1',
    panes: [{
      type: 'footprint', symbol: 'CSV:WIN', tf: '1m', compare: [],
      indicators: [
        { uid: 'on-bigtrades', id: 'custom:big-trades', params: {} },
        { uid: 'on-gex', id: 'custom:gex-winreal', params: {} },
      ],
    }],
    drawings: {},
  };
  var cache = {};

  function barras(nome) {
    var c = cache[nome];
    if (c && Date.now() - c.em < 60000) return Promise.resolve(c.bars);
    return realFetch('dados/' + nome + '.csv?t=' + Math.floor(Date.now() / 60000), { cache: 'no-store' })
      .then(function (r) { if (!r.ok) throw new Error('Ainda nao ha dados de ' + nome + '.'); return r.text(); })
      .then(function (txt) {
        var bars = txt.trim().split('\n').slice(1).map(function (l) {
          var c = l.split(',');
          return { time: Date.parse(c[0]) / 1000, open: +c[1], high: +c[2], low: +c[3], close: +c[4], volume: +c[5] };
        });
        cache[nome] = { em: Date.now(), bars: bars };
        return bars;
      });
  }
  function resp(status, obj) {
    return new Response(JSON.stringify(obj), { status: status, headers: { 'Content-Type': 'application/json' } });
  }
  function diaDe(t) { return Math.floor((t - 10800) / 86400); }

  async function api(url, init) {
    var u = new URL(url, location.href);
    var p = u.pathname.replace(/^.*\/api\//, '/api/');
    var m = ((init && init.method) || 'GET').toUpperCase();
    var q = Object.fromEntries(u.searchParams);
    try {
      if (p === '/api/health') return resp(200, { ok: true, app: 'quant-terminal', online: true });
      if (p === '/api/state') {
        if (m === 'GET') {
          var s = null;
          try { s = JSON.parse(localStorage.getItem(ESTADO)); } catch (e) { /* nada guardado */ }
          return resp(200, s || PADRAO);
        }
        try { localStorage.setItem(ESTADO, init.body); } catch (e) { /* sem espaco */ }
        return resp(200, { ok: true });
      }
      if (p === '/api/custom' && m === 'GET') {
        var r = await realFetch('custom/index.json?t=' + Date.now(), { cache: 'no-store' });
        return resp(200, r.ok ? await r.json() : []);
      }
      if (p === '/api/candles') {
        var nome = SIMBOLOS[q.symbol];
        if (!nome) return resp(400, { error: 'Na versao online so ha o CSV:WIN e o CSV:WDO.' });
        var bars = await barras(nome);
        var series = await import('./lib/series.js');
        var tf = q.tf || '1m';
        if (series.parseTf(tf).seconds < 60) return resp(400, { error: 'O menor tempo grafico e 1 minuto.' });
        var out = tf === '1m' ? bars : series.resample(bars, tf);
        return resp(200, {
          symbol: q.symbol, tf: tf, provider: NOMES[nome],
          candles: out.slice(-(+q.limit || 3000)),
          notes: ['Dados da B3 com ~15 min de atraso, atualizados pelo GitHub durante o pregao.'],
        });
      }
      if (p === '/api/quotes') {
        var cot = {};
        for (const sym of String(q.symbols || '').split(',')) {
          var n = SIMBOLOS[sym]; if (!n) continue;
          try {
            var b = await barras(n), ult = b[b.length - 1], ant = null;
            for (var i = b.length - 1; i >= 0; i--) if (diaDe(b[i].time) < diaDe(ult.time)) { ant = b[i].close; break; }
            cot[sym] = { price: ult.close, changePct: ant ? (ult.close / ant - 1) * 100 : 0 };
          } catch (e) { /* sem dados */ }
        }
        return resp(200, cot);
      }
      if (p === '/api/search') {
        var t = String(q.q || '').toUpperCase().replace(/^CSV:/, '');
        return resp(200, Object.keys(SIMBOLOS).filter(function (s) { return !t || t === 'CSV' || s.indexOf(t) >= 0; })
          .map(function (s) { return { symbol: s, name: NOMES[SIMBOLOS[s]], type: 'B3', exchange: 'CSV' }; }));
      }
      if (m === 'GET') return resp(200, []);
      return resp(501, { error: 'Isso nao existe na versao online do terminal (so graficos e leitura).' });
    } catch (e) {
      return resp(502, { error: e.message });
    }
  }

  window.fetch = function (input, init) {
    var url = typeof input === 'string' ? input : input.url;
    if (new URL(url, location.href).pathname.indexOf('/api/') === 0) return api(url, init);
    return realFetch(input, init);
  };
})();
