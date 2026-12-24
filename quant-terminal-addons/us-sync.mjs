// versao: 22
// us-sync.mjs — ES e NQ (CME) no Quant Terminal: velas de 1 minuto e niveis de GEX.
// Roda sozinho junto com o win-sync (a cada 3 min); pode rodar na mao: node scripts/us-sync.mjs [--gex] [--vivo SEGUNDOS]
//  --vivo: fica rodando e grava custom/qt-vivo-us.json (o grafico anda sozinho): em TEMPO REAL se o profit-ponte estiver
//          lendo ESFUT/NQFUT/MYMZ6/QQQ do BlackArrow (data/profit/cotacoes.json); senao Yahoo a cada 5 s
//  - Velas: Yahoo Finance (ES=F, NQ=F, MYM=F, QQQ), sem chave, ~10 min de atraso -> data/imports/<ATIVO>.csv (graficos CSV:ES, CSV:NQ, CSV:MYM, CSV:QQQ)
//  - GEX:   opcoes do S&P 500 (SPX) e do Nasdaq 100 (NDX) pela Cboe (atraso de 15 min); se a Cboe recusar,
//           opcoes do SPY (para o ES) e do NDX (para o NQ) pela Nasdaq. Os niveis sao convertidos para pontos
//           do futuro pela razao futuro/indice de agora -> custom/gex-es.js, gex-nq.js e data/gex-historico.json
// So le dados publicos. Nao precisa de senha, chave nem login.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
const aqui = path.dirname(fileURLToPath(import.meta.url));
const RAIZ = process.env.QT_ROOT || path.join(aqui, '..');
const IMPORTS = path.join(RAIZ, 'data', 'imports'), CUSTOM = path.join(RAIZ, 'custom'), DADOS = path.join(RAIZ, 'data');
const UA = { 'User-Agent': 'Mozilla/5.0 (compatible; QuantTerminal/1.0)' };
const FORCAR_GEX = process.argv.includes('--gex');
const ATIVOS = {
  ES: { yahoo: 'ES=F', tick: 0.25, dec: 2, cboe: '_SPX', reCboe: /^SPXW?(\d{2})(\d{2})(\d{2})([CP])(\d{8})$/, nasdaq: ['SPY', 'etf'], indice: 'S&P 500', yIndice: '^GSPC' },
  NQ: { yahoo: 'NQ=F', tick: 0.25, dec: 2, cboe: '_NDX', reCboe: /^NDXP?(\d{2})(\d{2})(\d{2})([CP])(\d{8})$/, nasdaq: ['NDX', 'index'], indice: 'Nasdaq 100', yIndice: '^NDX' },
  // MNQ (micro Nasdaq): mesmo preco do NQ, contrato 1/10; niveis das mesmas opcoes do NDX
  MNQ: { yahoo: 'MNQ=F', tick: 0.25, dec: 2, cboe: '_NDX', reCboe: /^NDXP?(\d{2})(\d{2})(\d{2})([CP])(\d{8})$/, nasdaq: ['NDX', 'index'], indice: 'Nasdaq 100', yIndice: '^NDX' },
  // MYM (micro Dow): opcoes do DIA (ETF do Dow, ~1/100 do indice), convertidas pela razao MYM/DIA
  MYM: { yahoo: 'MYM=F', tick: 1, dec: 0, cboe: 'DIA', reCboe: /^DIA(\d{2})(\d{2})(\d{2})([CP])(\d{8})$/, nasdaq: ['DIA', 'etf'], indice: 'Dow Jones (DIA)', yIndice: '^DJI' },
  // QQQ (ETF do Nasdaq 100): niveis nas proprias opcoes do QQQ, sem conversao
  QQQ: { yahoo: 'QQQ', tick: 0.01, dec: 2, cboe: 'QQQ', reCboe: /^QQQ(\d{2})(\d{2})(\d{2})([CP])(\d{8})$/, nasdaq: ['QQQ', 'etf'], indice: 'QQQ', yIndice: 'QQQ', semConversao: true },
  // MCL (micro petroleo WTI, NYMEX, vence todo mes) e MGC (micro ouro, COMEX, fev/abr/jun/ago/out/dez): niveis do Radar GEX
  // (opcoes do USO e do GLD convertidas para o futuro); sem o radar, as mesmas opcoes pela razao futuro/ETF
  MCL: { yahoo: 'MCL=F', tick: 0.01, dec: 2, cboe: 'USO', reCboe: /^USO(\d{2})(\d{2})(\d{2})([CP])(\d{8})$/, nasdaq: ['USO', 'etf'], indice: 'Petroleo (USO)', yIndice: 'USO' },
  MGC: { yahoo: 'MGC=F', tick: 0.1, dec: 1, cboe: 'GLD', reCboe: /^GLD(\d{2})(\d{2})(\d{2})([CP])(\d{8})$/, nasdaq: ['GLD', 'etf'], indice: 'Ouro (GLD)', yIndice: 'GLD' },
};
async function json(url, ms = 60000) {
  const r = await fetch(url, { headers: UA, signal: AbortSignal.timeout(ms) });
  if (!r.ok) throw new Error(`HTTP ${r.status}`);
  return r.json();
}
function gravarSeguro(dest, conteudo) {
  fs.mkdirSync(path.dirname(dest), { recursive: true });
  const tmp = dest + '.tmp' + process.pid;
  for (let k = 0; k < 5; k++) { try { fs.writeFileSync(tmp, conteudo); fs.renameSync(tmp, dest); return; } catch { /* arquivo em uso: tenta de novo */ } }
  try { fs.writeFileSync(dest, conteudo); } catch (e) { console.log(`Aviso: nao consegui gravar ${dest} (${e.message})`); }
  try { fs.unlinkSync(tmp); } catch { /* nada */ }
}

// linhas da planilha RTD (BlackArrow) de cada ativo: o profit-ponte grava o ultimo preco em data/profit/cotacoes.json
// nomes aceitos: ESFUT, ESZ26, ESZ2026, @ESZ26, CME:ESZ26, ES1!, ES (e o micro MES/MNQ, o YM cheio)
const V = '(FUT|[FGHJKMNQUVXZ]\\d{1,4}|1!)?', P = '^(@|CME[:._-]?|CBOT[:._-]?|NYMEX[:._-]?|COMEX[:._-]?)?';
const NOMES = {
  ES: [new RegExp(P + 'ES' + V + '$'), new RegExp(P + 'MES' + V + '$')],
  NQ: [new RegExp(P + 'NQ' + V + '$'), new RegExp(P + 'MNQ' + V + '$')],
  MNQ: [new RegExp(P + 'MNQ' + V + '$'), new RegExp(P + 'NQ' + V + '$')],
  MYM: [new RegExp(P + 'MYM' + V + '$'), new RegExp(P + 'YM' + V + '$')],
  QQQ: [/^(NASDAQ[:._-]?)?QQQ$/],
  // MCL/MGC: aceita tambem so o ano (MGC7, 'MGC 7')
  MCL: [new RegExp(P + 'MCL(FUT|[FGHJKMNQUVXZ]?\\d{1,4}|1!)?$'), new RegExp(P + 'CL' + V + '$')],
  MGC: [new RegExp(P + 'MGC(FUT|[FGHJKMNQUVXZ]?\\d{1,4}|1!)?$'), new RegExp(P + 'GC' + V + '$')],
};
function precoBlackArrow(A) { // ultimo preco do BlackArrow (cotacoes.json de ate 2 min), ou NaN
  try {
    const c = JSON.parse(fs.readFileSync(path.join(DADOS, 'profit', 'cotacoes.json'), 'utf8'));
    if (!(Date.now() - c.em < 120000)) return NaN;
    const nomes = Object.keys(c.ativos || {});
    for (const re of NOMES[A] || []) { const k = nomes.find((n) => re.test(n)); if (k && c.ativos[k][0] > 0) return +c.ativos[k][0]; }
  } catch { /* sem a ponte */ }
  return NaN;
}
// mercado fechado: a ultima vela da sessao fecha no ultimo preco do BlackArrow (o Yahoo poe o ajuste). Mesma regra no
// arquivo de velas e no ao vivo, para a vela nao mudar de tamanho conforme a fonte. v: [[t, o, h, l, c, vol], ...]
function fecharComBlackArrow(A, v, preco = precoBlackArrow(A)) {
  const u = v[v.length - 1];
  if (A === 'QQQ' || !u || !(preco > 0) || Date.now() / 1000 - u[0] <= 1800 || !(Math.abs(preco / u[4] - 1) < 0.01)) return v;
  // a maxima/minima que era o proprio ajuste (o fechamento do Yahoo no extremo da vela) tambem sai
  const c0 = u[4];
  if (c0 <= u[3] + 1e-9) u[3] = Math.min(u[1], preco); else if (c0 >= u[2] - 1e-9) u[2] = Math.max(u[1], preco);
  u[4] = preco; u[3] = Math.min(u[3], preco); u[2] = Math.max(u[2], preco);
  return v;
}

// ---------------- contrato (vencimento) ----------------
// O Yahoo passa o "ES=F/NQ=F/MNQ=F/MYM=F" para o proximo vencimento uns dias antes (na data de rolagem), mas o BlackArrow
// (e a maioria das plataformas) continua no contrato atual ate o vencimento: no meio desses dias a diferenca e de centenas
// de pontos. Aqui o grafico usa o contrato certo: o mais perto do preco do BlackArrow; sem a ponte, o que vence primeiro.
function terceiraSexta(ano, mes) { const d1 = new Date(Date.UTC(ano, mes, 1)).getUTCDay(); return Date.UTC(ano, mes, 1 + ((5 - d1 + 7) % 7) + 14, 13, 30); }
function contratosDe(A, agora = Date.now()) { // os dois proximos vencimentos trimestrais (mar, jun, set, dez)
  if (A === 'MCL' || A === 'MGC') return contratosMensais(A, agora);
  const out = [], suf = A === 'MYM' ? '.CBT' : '.CME', d = new Date(agora);
  for (let k = 0; out.length < 2 && k < 8; k++) {
    const m0 = d.getUTCMonth() + k, ano = d.getUTCFullYear() + Math.floor(m0 / 12), mes = m0 % 12;
    if (mes % 3 !== 2 || terceiraSexta(ano, mes) <= agora) continue;
    out.push(A + 'HMUZ'[(mes - 2) / 3] + String(ano).slice(2) + suf);
  }
  return out;
}
// MCL: o contrato do mes M vence perto do dia 20 do mes anterior (troca no dia 17). MGC: meses pares; a liquidez passa
// para o proximo no fim do mes anterior ao vencimento (troca no dia 25).
function contratosMensais(A, agora) {
  const out = [], d = new Date(agora), L = 'FGHJKMNQUVXZ';
  for (let k = 0; out.length < 2 && k < 14; k++) {
    const m0 = d.getUTCMonth() + k, ano = d.getUTCFullYear() + Math.floor(m0 / 12), mes = m0 % 12;
    if (A === 'MGC' && mes % 2 === 0) continue;
    if (Date.UTC(ano, mes - 1, A === 'MCL' ? 17 : 25) <= agora) continue;
    out.push(A + L[mes] + String(ano).slice(2) + (A === 'MCL' ? '.NYM' : '.CMX'));
  }
  return out;
}
const escolhaContrato = {};
async function yahooDe(A) {
  if (ATIVOS[A].semConversao) return ATIVOS[A].yahoo; // QQQ: acao, sem vencimento
  const [c1, c2] = contratosDe(A), E = escolhaContrato[A];
  if (E && Date.now() - E.em < 10 * 60e3) return E.sym;
  let sym = c1;
  const p = precoBlackArrow(A);
  if (p > 0 && c2) { // com o BlackArrow: o vencimento de preco mais proximo do dele
    try {
      const px = await Promise.all([c1, c2].map(async (c) => (await json(`https://query1.finance.yahoo.com/v8/finance/chart/${encodeURIComponent(c)}?interval=1d&range=1d`, 15000)).chart.result[0].meta.regularMarketPrice));
      if (Math.abs(px[1] - p) < Math.abs(px[0] - p)) sym = c2;
    } catch { /* fica o que vence primeiro */ }
  }
  if (!E || E.sym !== sym) console.log(`${A}: contrato ${sym.split('.')[0]}${p > 0 ? ' (o mesmo do BlackArrow)' : ' (o que vence primeiro)'}`);
  escolhaContrato[A] = { sym, em: Date.now() };
  return sym;
}

// ---------------- velas (Yahoo) ----------------
// O Yahoo poe o preco de AJUSTE (liquidacao) na ultima vela de 1 min da sessao dos futuros (ex.: MYM 11/12 18:59:
// fechamento 49.032 com o ultimo negocio em 49.101). Vela de fim de sessao (depois dela, 30 min sem velas) com
// fechamento muito fora das anteriores: o fechamento volta para perto da abertura e o pavio falso sai.
// v: [[t, o, h, l, c, vol], ...] em ordem de tempo; muda no lugar.
function limparAjuste(v, agora = Date.now() / 1000) {
  for (let i = 1; i < v.length; i++) {
    const x = v[i], prox = v[i + 1];
    if (prox ? prox[0] - x[0] < 1800 : agora - x[0] < 1800) continue; // so a ultima vela da sessao
    const ant = v.slice(Math.max(0, i - 20), i), rs = ant.map((y) => y[2] - y[3]).sort((a, b) => a - b), cs = ant.slice(-10).map((y) => y[4]).sort((a, b) => a - b);
    const mr = Math.max(rs[Math.floor(rs.length / 2)] || 0, 1e-9), ref = cs[Math.floor(cs.length / 2)];
    if (!(Math.abs(x[4] - ref) > 5 * mr && Math.abs(x[4] - x[1]) > 4 * mr)) continue;
    const c = v[i - 1][4]; // fechamento = o da vela anterior (o ajuste nao foi negocio)
    if (x[4] < x[1]) x[3] = Math.max(x[3], Math.min(x[1], c) - mr); else x[2] = Math.min(x[2], Math.max(x[1], c) + mr);
    x[4] = c; x[3] = Math.min(x[3], x[1], c); x[2] = Math.max(x[2], x[1], c);
  }
  return v;
}
async function velas(A) {
  const j = await json(`https://query1.finance.yahoo.com/v8/finance/chart/${encodeURIComponent(await yahooDe(A))}?interval=1m&range=5d`);
  const r = j.chart.result[0], q = r.indicators.quote[0], ts = r.timestamp || [];
  const novas = new Map();
  for (let i = 0; i < ts.length; i++) {
    const o = q.open[i], h = q.high[i], l = q.low[i], c = q.close[i];
    if (![o, h, l, c].every((v) => typeof v === 'number' && isFinite(v))) continue;
    novas.set(ts[i] - (ts[i] % 60), [o, h, l, c, q.volume[i] || 0]);
  }
  // junta com o que ja estava no arquivo (o Yahoo so da 5 dias de 1 minuto) e guarda 30 dias
  const arq = path.join(IMPORTS, `${A}.csv`), todas = new Map();
  try { for (const l of fs.readFileSync(arq, 'utf8').trim().split('\n').slice(1)) { const p = l.split(','); const t = Date.parse(p[0]) / 1000; if (t > 0) todas.set(t, p.slice(1, 6).map(Number)); } } catch { /* primeira vez */ }
  // o arquivo antigo pode estar em outro vencimento (ex.: H27 de antes da correcao, ~1% acima): desloca as velas antigas
  // pela diferenca nas velas em comum (ou entre a ultima antiga e a primeira nova) para nao ficar um degrau de 300 pontos
  if (todas.size && novas.size && A !== 'QQQ') {
    const difs = []; for (const [t, v] of novas) { const o = todas.get(t); if (o) difs.push(v[3] - o[3]); }
    let d = 0;
    if (difs.length >= 5) { difs.sort((a, b) => a - b); d = difs[Math.floor(difs.length / 2)]; }
    else { const t0 = Math.min(...novas.keys()), ant = [...todas.keys()].filter((t) => t < t0); if (ant.length) { const ta = Math.max(...ant); if (t0 - ta < 4 * 86400) d = novas.get(t0)[0] - todas.get(ta)[3]; } }
    const ref = [...novas.values()].pop()[3];
    if (Math.abs(d) > ref * 0.004) {
      const tk = ATIVOS[A].tick || 0.01, aj = (x) => Math.round((x + d) / tk) * tk;
      for (const [t, v] of todas) if (!novas.has(t)) todas.set(t, [aj(v[0]), aj(v[1]), aj(v[2]), aj(v[3]), v[4]]);
      console.log(`${A}: velas antigas de outro vencimento ajustadas em ${d.toFixed(2)} pontos`);
    }
  }
  for (const [t, v] of novas) todas.set(t, v);
  const corte = Date.now() / 1000 - 30 * 86400, f = (v) => Math.round(v * 100) / 100;
  const lista = fecharComBlackArrow(A, limparAjuste([...todas].filter(([t]) => t >= corte).sort((a, b) => a[0] - b[0]).map(([t, v]) => [t, ...v])));
  const linhas = lista.map(([t, ...v]) => `${new Date(t * 1000).toISOString().replace('.000Z', 'Z')},${f(v[0])},${f(v[1])},${f(v[2])},${f(v[3])},${Math.round(v[4])}`);
  gravarSeguro(arq, 'time,open,high,low,close,volume\n' + linhas.join('\n') + '\n');
  return { preco: r.meta.regularMarketPrice, n: linhas.length, ult: ts.length ? new Date(ts[ts.length - 1] * 1000) : null };
}

// ---------------- Black-Scholes e niveis (o mesmo motor do gex-sync) ----------------
// ---------------- Black-Scholes ----------------
const nd = (x) => Math.exp(-x * x / 2) / Math.sqrt(2 * Math.PI);
function ncdf(x) { const k = 1 / (1 + 0.2316419 * Math.abs(x)); const p = k * (0.319381530 + k * (-0.356563782 + k * (1.781477937 + k * (-1.821255978 + k * 1.330274429)))); const v = 1 - nd(x) * p; return x >= 0 ? v : 1 - v; }
// fut=true: Black-76 (opção sobre futuro); fut=false: Black-Scholes sem dividendos
function bsPrice(S, K, T, r, v, call, fut) {
  const F = fut ? S : S * Math.exp(r * T), df = Math.exp(-r * T);
  const d1 = (Math.log(F / K) + 0.5 * v * v * T) / (v * Math.sqrt(T)), d2 = d1 - v * Math.sqrt(T);
  return call ? df * (F * ncdf(d1) - K * ncdf(d2)) : df * (K * ncdf(-d2) - F * ncdf(-d1));
}
function bsGamma(S, K, T, r, v, fut) {
  const F = fut ? S : S * Math.exp(r * T);
  const d1 = (Math.log(F / K) + 0.5 * v * v * T) / (v * Math.sqrt(T));
  return (fut ? Math.exp(-r * T) : 1) * nd(d1) / (S * v * Math.sqrt(T));
}
function impliedVol(P, S, K, T, r, call, fut) {
  if (!(P > 0) || !(T > 0)) return NaN;
  const intr = Math.max(0, call ? (fut ? S - K : S - K * Math.exp(-r * T)) : (fut ? K - S : K * Math.exp(-r * T) - S)) * (fut ? Math.exp(-r * T) : 1);
  if (P <= intr + 1e-9) return NaN;
  let lo = 0.005, hi = 4;
  if (bsPrice(S, K, T, r, hi, call, fut) < P) return NaN;
  for (let i = 0; i < 80; i++) { const mid = (lo + hi) / 2; if (bsPrice(S, K, T, r, mid, call, fut) > P) hi = mid; else lo = mid; }
  return (lo + hi) / 2;
}


function niveis(opts, S0, r, fut, dataRef) {
  // opts: [{K, T, call, oi, mult, iv}]
  const validas = opts.filter(o => isFinite(o.iv) && o.oi > 0 && o.T > 0);
  if (validas.length < 6) return null;
  const gex = (S, o) => (o.call ? 1 : -1) * bsGamma(S, o.K, o.T, r, o.iv, fut) * o.oi * o.mult * S * S * 0.01;
  // GEX por strike no preço atual
  const porK = new Map();
  validas.forEach(o => { const e = porK.get(o.K) || { k: o.K, call: 0, put: 0 }; const g = gex(S0, o); if (o.call) e.call += g; else e.put += g; porK.set(o.K, e); });
  const strikes = [...porK.values()].sort((a, b) => a.k - b.k);
  // Call Wall = strike de maior GEX de calls ACIMA do preco; Put Wall = maior GEX de puts ABAIXO do preco
  // (se nao houver strike daquele lado, usa todos)
  const acima = strikes.filter((e) => e.k >= S0), abaixo = strikes.filter((e) => e.k <= S0);
  const cw = (acima.length ? acima : strikes).reduce((m, e) => e.call > (m ? m.call : -Infinity) ? e : m, null);
  const pw = (abaixo.length ? abaixo : strikes).reduce((m, e) => e.put < (m ? m.put : Infinity) ? e : m, null);
  const bl = strikes.reduce((m, e) => Math.abs(e.call + e.put) > (m ? Math.abs(m.call + m.put) : -1) ? e : m, null);
  // Perfil de gamma: GEX total recalculado em cada preço
  const perfil = [];
  for (let p = -0.12; p <= 0.12001; p += 0.0025) { const S = S0 * (1 + p); perfil.push({ s: S, g: validas.reduce((t, o) => t + gex(S, o), 0) }); }
  let flip = NaN, melhor = Infinity;
  for (let i = 1; i < perfil.length; i++) {
    const a = perfil[i - 1], b = perfil[i];
    if ((a.g <= 0 && b.g > 0) || (a.g >= 0 && b.g < 0)) {
      const s = a.s + (b.s - a.s) * (-a.g) / (b.g - a.g);
      if (Math.abs(s - S0) < melhor) { melhor = Math.abs(s - S0); flip = s; }
    }
  }
  const netGex = validas.reduce((t, o) => t + gex(S0, o), 0);
  // Expected move até o vencimento mais próximo (com pelo menos 2 dias úteis) pela IV ATM
  const Ts = [...new Set(validas.map(o => o.T))].sort((a, b) => a - b);
  const Tf = Ts.find(t => t >= 2 / 252) || Ts[0];
  const atm = validas.filter(o => o.T === Tf).sort((a, b) => Math.abs(a.K - S0) - Math.abs(b.K - S0)).slice(0, 4);
  const ivAtm = atm.length ? atm.reduce((t, o) => t + o.iv, 0) / atm.length : NaN;
  const em = S0 * ivAtm * Math.sqrt(Tf);
  const perto = strikes.filter(e => Math.abs(e.k / S0 - 1) <= 0.12);
  return {
    regime: isFinite(flip) ? (S0 >= flip ? 'AMO' : 'AMP') : (netGex >= 0 ? 'AMO' : 'AMP'),
    flip, emMin: S0 - em, emMax: S0 + em, pw1: pw && pw.k, cw1: cw && cw.k, block: bl && bl.k,
    sig1: S0 * (1 - ivAtm * Math.sqrt(1 / 252)), spotRef: S0, netGex, ivAtm, diasVenc: Math.round(Tf * 252),
    nOpcoes: validas.length,
    strikes: perto.map(e => ({ k: e.k, call: Math.round(e.call), put: Math.round(e.put) })),
    perfil: perfil.map(p => ({ s: Math.round(p.s * 100) / 100, g: Math.round(p.g) })),
    // opcoes perto do preco, para o mapa de calor recalcular o gamma de cada strike a cada preco: [K, T, call, oi*mult, iv, codigo, mult]
    mapa: { r, fut, opcoes: validas.filter(o => Math.abs(o.K / S0 - 1) <= 0.1).map(o => [o.K, Math.round(o.T * 1e5) / 1e5, o.call ? 1 : 0, Math.round(o.oi * o.mult), Math.round(o.iv * 1e4) / 1e4, o.sym || '', o.mult || 1]) }
  };
}


// ---------------- opcoes ----------------
async function opcoesCboe(A) {
  const c = ATIVOS[A], j = await json(`https://cdn.cboe.com/api/global/delayed_quotes/options/${c.cboe}.json`, 90000);
  const d = j.data || {}, S0 = +d.current_price || +d.close; if (!(S0 > 0)) throw new Error('sem preco');
  const agora = Date.now(), opts = [];
  for (const o of d.options || []) {
    const m = c.reCboe.exec(o.option || ''); if (!m) continue;
    const T = (Date.UTC(2000 + +m[1], +m[2] - 1, +m[3], 21) - agora) / (365 * 864e5), K = +m[5] / 1000, oi = +o.open_interest, iv = +o.iv;
    if (!(T > 0) || T > 75 / 365 || !(oi > 0) || !(iv > 0) || Math.abs(K / S0 - 1) > 0.15) continue;
    opts.push({ K, T, call: m[4] === 'C', oi, mult: 100, iv });
  }
  return { S0, opts, fonte: `Cboe ${c.cboe.replace(/^_/, "")} (${opts.length} series, atraso de 15 min)` };
}
const MES = { Jan: 0, Feb: 1, Mar: 2, Apr: 3, May: 4, Jun: 5, Jul: 6, Aug: 7, Sep: 8, Oct: 9, Nov: 10, Dec: 11 };
async function opcoesNasdaq(A) {
  const [sym, classe] = ATIVOS[A].nasdaq, hoje = new Date(), ate = new Date(Date.now() + 75 * 864e5);
  const j = await json(`https://api.nasdaq.com/api/quote/${sym}/option-chain?assetclass=${classe}&limit=10000&money=all&fromdate=${hoje.toISOString().slice(0, 10)}&todate=${ate.toISOString().slice(0, 10)}`, 90000);
  const d = j.data || {}, S0 = +String(d.lastTrade || '').replace(/[^0-9.]/g, '').replace(/^\./, ''); if (!(S0 > 0)) throw new Error('sem preco');
  const agora = Date.now(), opts = []; let ano = hoje.getUTCFullYear(), grupo = '';
  const n = (v) => { const x = parseFloat(String(v || '').replace(/,/g, '')); return isFinite(x) ? x : NaN; };
  for (const r of d.table?.rows || []) {
    if (r.expirygroup) { grupo = r.expirygroup; const y = /(\d{4})/.exec(grupo); if (y) ano = +y[1]; continue; }
    const m = /^([A-Z][a-z]{2}) (\d{1,2})$/.exec(r.expiryDate || ''); if (!m) continue;
    const T = (Date.UTC(ano, MES[m[1]], +m[2], 21) - agora) / (365 * 864e5), K = n(r.strike);
    if (!(T > 0) || !(K > 0) || Math.abs(K / S0 - 1) > 0.15) continue;
    for (const [call, p] of [[true, 'c_'], [false, 'p_']]) {
      const oi = n(r[p + 'Openinterest']), bid = n(r[p + 'Bid']), ask = n(r[p + 'Ask']), last = n(r[p + 'Last']);
      if (!(oi > 0)) continue;
      const preco = bid > 0 && ask > 0 ? (bid + ask) / 2 : last;
      opts.push({ K, T, call, oi, mult: 100, iv: impliedVol(preco, S0, K, T, 0.04, call, false) });
    }
  }
  preencherIv(opts);
  return { S0, opts, fonte: `Nasdaq ${sym} (${opts.length} series)` };
}
function preencherIv(opts) { // opcao sem preco valido: IV mediana do mesmo vencimento
  const porT = new Map(), med = (a) => [...a].sort((x, y) => x - y)[Math.floor(a.length / 2)];
  for (const o of opts) if (o.iv > 0.02 && o.iv < 2.5) (porT.get(o.T) || porT.set(o.T, []).get(o.T)).push(o.iv); else o.iv = NaN;
  for (const o of opts) if (!isFinite(o.iv)) { const a = porT.get(o.T); if (a && a.length) o.iv = med(a); }
}

// ---------------- indicador de niveis ----------------
const LINHAS = [
  { key: 'flip', label: 'Gamma Flip', tag: 'GAMMA FLIP', color: '#fdd835', w: 2 },
  { key: 'cw1', label: 'Call Wall', tag: 'CALL WALL', color: '#26a69a', w: 2 },
  { key: 'pw1', label: 'Put Wall', tag: 'PUT WALL', color: '#ef5350', w: 2 },
  { key: 'block', label: 'Key Level', tag: 'KEY LEVEL', color: '#ab47bc', w: 2 },
  { key: 'emMax', label: 'EM max', tag: 'EM MAX', color: '#90a4ae', w: 1 },
  { key: 'emMin', label: 'EM min', tag: 'EM MIN', color: '#90a4ae', w: 1 },
  { key: 'sig1', label: 'Sigma 1', tag: 'SIGMA 1', color: '#ff9800', w: 1 },
];
const fmt = (v, dec) => Number(v).toLocaleString('pt-BR', { minimumFractionDigits: dec, maximumFractionDigits: dec });
function indicador(A, n, razao, fonte) {
  const c = ATIVOS[A], outputs = [], valores = {}, tags = [];
  for (const L of LINHAS) {
    const v = n[L.key]; if (!(typeof v === 'number' && isFinite(v))) continue;
    const y = Math.round(Math.round(v * razao / c.tick) * c.tick * 100) / 100;
    outputs.push({ key: L.key, label: `${L.label} ${fmt(y, c.dec)}${L.key === 'flip' ? ' [' + n.regime + ']' : ''}`, kind: 'line', color: L.color, lineWidth: L.w });
    valores[L.key] = y;
    tags.push({ price: y, color: L.color, label: `${L.tag} ${fmt(y, c.dec)}${L.key === 'flip' ? ' · ' + n.regime : ''}`, text: L.key === 'pw1' || L.key === 'block' ? '#ffffff' : '#0b0e14' });
  }
  return `// Gerado por us-sync.mjs em ${new Date().toISOString()}. Fonte: ${fonte}. Regime ${n.regime}.
// Niveis do ${c.indice} convertidos para pontos do ${A} pela razao futuro/indice ${razao.toFixed(5)}.
export default {
  name: ${JSON.stringify(`GEX ${A} niveis - use no grafico CSV:${A}`)},
  overlay: true,
  noAutoscale: true,
  inputs: [
    { key: 'nomes', label: 'Nomes nos niveis', type: 'select', default: 'Principais', options: ['Principais', 'Todos', 'Nenhum'] },
  ],
  outputs: ${JSON.stringify(outputs, null, 2).replace(/\n/g, '\n  ')},
  calc(bars, p) {
    const v = ${JSON.stringify(valores)};
    const tags = ${JSON.stringify(tags)};
    const principais = /^(GAMMA FLIP|CALL WALL|PUT WALL|KEY LEVEL)/;
    const out = {};
    for (const k of Object.keys(v)) out[k] = bars.map(() => v[k]);
    out.levelLines = p.nomes === 'Nenhum' ? [] : tags.filter((t) => p.nomes === 'Todos' || principais.test(t.label));
    return out;
  },
};
`;
}
const bi = (v) => { const a = Math.abs(v), s = v < 0 ? '-' : '+'; return a >= 1e9 ? s + fmt(a / 1e9, 1) + 'bi' : s + fmt(a / 1e6, 0) + 'mi'; };
function indicadorStrikes(A, n, razao, fonte) {
  const c = ATIVOS[A], S0 = n.spotRef;
  const lista = (n.strikes || []).filter((e) => e.call || e.put).sort((x, y) => y.k - x.k).map((e) => {
    const y = Math.round(Math.round(e.k * razao / c.tick) * c.tick * 100) / 100;
    return { price: y, call: Math.round(e.call), put: Math.round(e.put), dist: Math.round(Math.abs(e.k / S0 - 1) * 10000) / 100, nome: fmt(y, c.dec) };
  });
  if (!lista.length) return null;
  return `// Gerado por us-sync.mjs em ${new Date().toISOString()}. Fonte: ${fonte}.
// GEX por strike do ${c.indice}, em pontos do ${A}, preso na escala de preco. Verde = calls (freiam o preco), vermelho = puts (aceleram).
const STRIKES = ${JSON.stringify(lista)};
const bi = (v) => { const a = Math.abs(v), s = v < 0 ? '-' : '+'; return a >= 1e9 ? s + 'US$' + (a / 1e9).toFixed(1).replace('.', ',') + 'bi' : s + 'US$' + Math.round(a / 1e6) + 'mi'; };
export default {
  name: ${JSON.stringify(`GEX ${A} perfil de strikes - use no grafico CSV:${A}`)},
  overlay: true,
  noAutoscale: true,
  inputs: [
    { key: 'width', label: 'Largura maxima (% do grafico)', type: 'int', default: 25, min: 5, max: 60 },
    { key: 'faixa', label: 'Strikes ate (% do preco)', type: 'float', default: 4, min: 0.5, max: 12 },
    { key: 'espessura', label: 'Espessura (% do espaco entre strikes)', type: 'int', default: 35, min: 5, max: 100 },
    { key: 'estilo', label: 'Desenho', type: 'select', default: 'Eixo (gamma + a direita, - a esquerda)', options: ['Eixo (gamma + a direita, - a esquerda)', 'Barras na lateral'] },
    { key: 'modo', label: 'Mostrar', type: 'select', default: 'Liquido', options: ['Liquido', 'Calls e puts'] },
    { key: 'rotulos', label: 'Valores escritos', type: 'select', default: 'Sim', options: ['Sim', 'Nao'] },
  ],
  outputs: [{ key: 'gex', label: 'GEX', kind: 'line', color: '#26a69a' }],
  calc(bars, p) {
    const sel = STRIKES.filter((s) => s.dist <= p.faixa);
    const max = Math.max(1, ...sel.map((s) => Math.abs(s.call + s.put)));
    const maxCP = Math.max(1, ...sel.map((s) => Math.abs(s.call) + Math.abs(s.put)));
    const rows = sel.map((s) => {
      const net = s.call + s.put, forca = Math.abs(net) / max, alfa = (0.3 + 0.55 * forca).toFixed(2);
      return p.modo === 'Liquido'
        ? { price: s.price, value: net, color: net >= 0 ? 'rgba(38,166,154,' + alfa + ')' : 'rgba(239,83,80,' + alfa + ')', label: forca >= 0.3 ? s.nome + '  ' + bi(net) : '' }
        : { price: s.price, value: s.call, value2: s.put, color: 'rgba(38,166,154,0.6)', color2: 'rgba(239,83,80,0.6)', label: Math.abs(s.call) + Math.abs(s.put) >= 0.3 * maxCP ? s.nome + '  ' + bi(s.call) + ' / ' + bi(s.put) : '' };
    });
    const eixo = p.estilo.startsWith('Eixo') && p.modo === 'Liquido';
    // no eixo: tamanho pela raiz do GEX (os strikes perto do preco nao somem perto dos gigantes) e o valor escrito
    if (eixo) for (const r of rows) { const v = r.value, mx = Math.sqrt(max); r.label = Math.sqrt(Math.abs(v)) >= 0.35 * mx ? bi(v) : ''; r.value = Math.sign(v) * Math.sqrt(Math.abs(v)); }
    return { gex: bars.map(() => NaN), levelProfile: { rows, width: p.width, labels: p.rotulos === 'Sim', thickness: p.espessura / 100, ...(eixo ? { estilo: 'centro' } : {}) } };
  },
};
`;
}
// razao futuro/subjacente no MESMO minuto (o preco do subjacente da Nasdaq/Cboe pode estar parado: pre-mercado ou atraso de 15 min,
// e ai a razao saia ate 0,7% errada e os strikes ficavam deslocados ~200 pontos entre o radar e o terminal)
async function razaoComum(fSym, uSym) {
  const ler = async (s) => { const j = await json(`https://query1.finance.yahoo.com/v8/finance/chart/${encodeURIComponent(s)}?interval=1m&range=5d`, 15000); const r = j.chart.result[0], c = r.indicators.quote[0].close, m = new Map(); (r.timestamp || []).forEach((t, i) => { if (c[i] > 0) m.set(t - (t % 60), c[i]); }); return m; };
  const [f, u] = await Promise.all([ler(fSym), ler(uSym)]);
  const ts = [...u.keys()].filter((t) => f.has(t)).sort((a, b) => b - a).slice(0, 15);
  if (ts.length < 3) throw new Error('sem minutos em comum');
  const rs = ts.map((t) => f.get(t) / u.get(t)).sort((a, b) => a - b);
  return rs[Math.floor(rs.length / 2)];
}
const cacheOpcoes = {}; // NQ e MNQ usam as mesmas opcoes do NDX: baixa uma vez so
// Niveis do Radar GEX (o mesmo gex.json que o radar online mostra), ja em pontos do futuro
const RADAR_GEX = 'https://raw.githubusercontent.com/vovo301/nft-farm-adventure/claude/wonderful-curie-2umq45/dashboard-radar/gex.json';
let radarGex;
async function doRadar(A) {
  if (radarGex === undefined) { try { radarGex = await json(RADAR_GEX + '?t=' + Date.now(), 30000); } catch (e) { radarGex = null; console.log(`Radar GEX: nao baixou (${e.message})`); } }
  const a = radarGex && radarGex.ativos && radarGex.ativos[A], em = Date.parse((a && a.geradoEm) || (radarGex && radarGex.geradoEm) || '');
  if (!a || !(Date.now() - em < 4 * 864e5) || !isFinite(a.cw1)) return null;
  return { n: { ...a, spotRef: a.futRef || a.spotRef }, em: new Date(em).toISOString().slice(0, 16).replace('T', ' ') + ' UTC' };
}
async function gex(A, precoFut) {
  const rd = await doRadar(A);
  if (rd) {
    const fonte = `Radar GEX de ${rd.em} (${rd.n.fonte || 'radar'})`;
    gravarSeguro(path.join(CUSTOM, `gex-${A.toLowerCase()}.js`), indicador(A, rd.n, 1, fonte));
    const st = indicadorStrikes(A, rd.n, 1, fonte); if (st) gravarSeguro(path.join(CUSTOM, `gex-${A.toLowerCase()}-strikes.js`), st);
    const r = (v) => (isFinite(v) ? Math.round(Math.round(v / ATIVOS[A].tick) * ATIVOS[A].tick * 100) / 100 : undefined), n = rd.n;
    const nv = { flip: r(n.flip), cw1: r(n.cw1), pw1: r(n.pw1), block: r(n.block), emMin: r(n.emMin), emMax: r(n.emMax), regime: n.regime, fonte, razao: +(n.escala || 1).toFixed(5) };
    const arqH = path.join(DADOS, 'gex-historico.json'); let h = {}; try { h = JSON.parse(fs.readFileSync(arqH, 'utf8')); } catch { /* primeiro dia */ }
    const dia = new Date(Date.now() - 5 * 3600e3).toISOString().slice(0, 10);
    (h[dia] ||= {})[A] = nv; gravarSeguro(arqH, JSON.stringify(h, null, 1));
    return { ...nv, erroCboe: '' };
  }
  let o = cacheOpcoes[ATIVOS[A].cboe] || null, erroCboe = '';
  if (!o) { try { o = await opcoesCboe(A); if (o.opts.length < 50) throw new Error('poucas opcoes'); } catch (e) { erroCboe = e.message; o = null; } }
  if (!o) o = await opcoesNasdaq(A);
  cacheOpcoes[ATIVOS[A].cboe] = o;
  const n = niveis(o.opts, o.S0, 0.04, false, null); if (!n) throw new Error('sem opcoes suficientes');
  // razao futuro/subjacente: o futuro tem o premio dos juros; o SPY vale ~1/10 do S&P
  let razao = !ATIVOS[A].semConversao && precoFut > 0 ? precoFut / o.S0 : 1;
  if (!ATIVOS[A].semConversao) {
    const und = /cboe/i.test(o.fonte || '') ? ATIVOS[A].yIndice : ({ NDX: '^NDX' }[ATIVOS[A].nasdaq[0]] || ATIVOS[A].nasdaq[0]);
    try { razao = await razaoComum(await yahooDe(A), und); } catch { /* fica a razao pelo preco de agora */ }
  }
  gravarSeguro(path.join(CUSTOM, `gex-${A.toLowerCase()}.js`), indicador(A, n, razao, o.fonte));
  const st = indicadorStrikes(A, n, razao, o.fonte); if (st) gravarSeguro(path.join(CUSTOM, `gex-${A.toLowerCase()}-strikes.js`), st);
  const r = (v) => (isFinite(v) ? Math.round(Math.round(v * razao / ATIVOS[A].tick) * ATIVOS[A].tick * 100) / 100 : undefined);
  const nv = { flip: r(n.flip), cw1: r(n.cw1), pw1: r(n.pw1), block: r(n.block), emMin: r(n.emMin), emMax: r(n.emMax), regime: n.regime, fonte: o.fonte, razao: +razao.toFixed(5) };
  // historico (mesmo arquivo do gex-sync), pela data de Nova York
  const arqH = path.join(DADOS, 'gex-historico.json'); let h = {}; try { h = JSON.parse(fs.readFileSync(arqH, 'utf8')); } catch { /* primeiro dia */ }
  const dia = new Date(Date.now() - 5 * 3600e3).toISOString().slice(0, 10);
  (h[dia] ||= {})[A] = nv; gravarSeguro(arqH, JSON.stringify(h, null, 1));
  return { ...nv, erroCboe };
}

// ---------------- principal ----------------
const marca = path.join(DADOS, 'us-sync-gex.txt');
let ultimoGex = 0; try { ultimoGex = +fs.readFileSync(marca, 'utf8') || 0; } catch { /* nunca rodou */ }
const fazerGex = FORCAR_GEX || Date.now() - ultimoGex > 15 * 60e3 || Object.keys(ATIVOS).some((A) => !fs.existsSync(path.join(CUSTOM, `gex-${A.toLowerCase()}.js`)));
let algumGex = false;
for (const A of Object.keys(ATIVOS)) {
  let preco = NaN;
  try { const v = await velas(A); preco = v.preco; console.log(`${A}: ${v.n} velas de 1 min (ultima ${v.ult ? v.ult.toISOString().slice(0, 16).replace('T', ' ') + ' UTC' : '-'}, preco ${preco})`); }
  catch (e) { console.log(`${A}: sem velas do Yahoo (${e.message})`); }
  if (!fazerGex) continue;
  try { const g = await gex(A, preco); algumGex = true; console.log(`GEX ${A} (${g.fonte}): flip ${g.flip} [${g.regime}] call wall ${g.cw1} put wall ${g.pw1} key ${g.block}${g.erroCboe ? ' | Cboe: ' + g.erroCboe : ''}`); }
  catch (e) { console.log(`GEX ${A}: nao calculado (${e.message})`); }
}
if (algumGex) gravarSeguro(marca, String(Date.now()));

// ---------------- ao vivo: grafico andando sozinho ----------------
// custom/qt-vivo-us.json com as ultimas velas de 1 min do ES e do NQ, a cada 5 s (o terminal junta no grafico)
const iVivo = process.argv.indexOf('--vivo');
if (iVivo >= 0) {
  const ate = Date.now() + Math.max(10, Math.min(3600, +process.argv[iVivo + 1] || 200)) * 1000;
  const trava = path.join(DADOS, 'us-sync-vivo.json'), eu = process.pid;
  // arquivo atualizado (Atualizar extras): este processo antigo sai e o mt5-sync liga o novo em ate 15 s
  const meuArq = fileURLToPath(import.meta.url), verDe = () => { try { return (/versao: *([0-9]+)/.exec(fs.readFileSync(meuArq, 'utf8').slice(0, 200)) || [])[1] || ''; } catch { return ''; } };
  const minhaVer = verDe();
  const outro = () => {
    try {
      const t = JSON.parse(fs.readFileSync(trava, 'utf8'));
      if (!(t.pid !== eu && Date.now() - t.em < 15000)) return null;
      // o outro e de uma versao mais velha (vencimento errado, sem estimativa): fecha ele e fica este
      if (+(t.versao || 0) < +minhaVer) { try { process.kill(t.pid); console.log('Ao vivo: fechei o us-sync antigo (versao ' + (t.versao || '?') + ')'); } catch { /* ja saiu */ } return null; }
      return t;
    } catch { return null; }
  };
  const ultimas = async (A) => {
    const j = await json(`https://query1.finance.yahoo.com/v8/finance/chart/${encodeURIComponent(await yahooDe(A))}?interval=1m&range=1d${A === 'QQQ' ? '&includePrePost=true' : ''}`, 15000);
    const r = j.chart.result[0], q = r.indicators.quote[0], ts = r.timestamp || [], out = [];
    const brutas = [];
    for (let i = ts.length - 1; i >= 0 && brutas.length < 60; i--) { // as 60 ultimas velas com preco (no fim de semana o fim vem vazio)
      const o = q.open[i], h = q.high[i], l = q.low[i], c = q.close[i];
      if ([o, h, l, c].every((v) => typeof v === 'number' && isFinite(v))) brutas.unshift([ts[i] - (ts[i] % 60), o, h, l, c, q.volume[i] || 0]);
    }
    for (const [t, o, h, l, c, vol] of limparAjuste(brutas).slice(-30)) out.push({ time: t, open: o, high: h, low: l, close: c, volume: vol });
    // (sem o regularMarketPrice do Yahoo: nos futuros ele e o preco de ajuste; o preco ao vivo vem do BlackArrow)
    return { velas: out, atualizado: (r.meta.regularMarketTime || 0) * 1000, anterior: r.meta.chartPreviousClose || r.meta.previousClose || null };
  };
  // TEMPO REAL: o profit-ponte.ps1 le a planilha RTD (BlackArrow ou Profit) e grava data/profit/cotacoes.json a cada 0,5 s
  // com o ultimo preco de cada linha (ESFUT, NQFUT, MYMZ6, QQQ...). Daqui saem as velas de 1 min de agora;
  // o Yahoo (atraso de ~10 min) fica para as velas ja fechadas (com volume).
  const arqCot = path.join(DADOS, 'profit', 'cotacoes.json');
  const rt = {}; let emRT = 0;
  // diagnostico para o aviso no grafico: a ponte esta gravando? quais linhas a planilha tem?
  const diag = { cotEm: null, nomes: [], achados: {}, na: [], formula: '' };
  const lerRT = () => {
    let c; try { c = JSON.parse(fs.readFileSync(arqCot, 'utf8')); } catch { diag.cotEm = null; return false; }
    diag.cotEm = c && c.em || null; diag.nomes = Object.keys((c && c.ativos) || {}).slice(0, 30);
    diag.na = (c && c.na) || []; diag.formula = (c && c.formula) || '';
    for (const A of Object.keys(NOMES)) { let k; for (const re of NOMES[A]) { k = diag.nomes.find((n) => re.test(n)); if (k) break; } if (k) diag.achados[A] = k; else delete diag.achados[A]; }
    if (!c || !(Date.now() - c.em < 10000) || c.em === emRT) return false;
    emRT = c.em; let mudou = false;
    const nomes = Object.keys(c.ativos || {});
    for (const A of Object.keys(NOMES)) {
      if (!ATIVOS[A]) continue;
      let v = NaN, nome = '';
      for (const re of NOMES[A]) { const k = nomes.find((n) => re.test(n)); if (k && c.ativos[k][0] > 0) { v = +c.ativos[k][0]; nome = k; break; } }
      if (!(v > 0)) continue;
      const R = rt[A] || (rt[A] = { velas: [], nome, em: 0, ultV: v }), t = Math.floor(c.em / 60000) * 60;
      const u = R.velas[R.velas.length - 1];
      // vela nova so quando o preco mexe (houve negocio): com o mercado fechado nao cria velas paradas
      if (v === R.ultV && (!u || u.time !== t)) { R.em = c.em; R.nome = nome; continue; }
      R.ultV = v;
      // preco fora de 15% da ultima vela: linha errada na planilha (outro ativo/vencimento), ignora
      if (u && Math.abs(v / u.close - 1) > 0.15) continue;
      if (u && u.time === t) { u.high = Math.max(u.high, v); u.low = Math.min(u.low, v); u.close = v; }
      else { R.velas.push({ time: t, open: v, high: v, low: v, close: v, volume: 0 }); if (R.velas.length > 120) R.velas.shift(); }
      R.nome = nome; R.em = c.em; mudou = true;
    }
    return mudou;
  };
  // SEM o BlackArrow (planilha em #N/A): o Yahoo entrega os futuros com ~10 min de atraso, mas os ETFs em tempo real.
  // Os minutos que faltam sao ESTIMADOS pelo ETF (QQQ->NQ/MNQ, SPY->ES, DIA->MYM) x a razao futuro/ETF da ultima vela comum.
  const PROXY = { ES: 'SPY', NQ: 'QQQ', MNQ: 'QQQ', MYM: 'DIA', MCL: 'USO', MGC: 'GLD' };
  const etf = {};
  const lerEtf = async (s) => {
    const j = await json(`https://query1.finance.yahoo.com/v8/finance/chart/${s}?interval=1m&range=1d&includePrePost=true`, 15000);
    const r = j.chart.result[0], q = r.indicators.quote[0], ts = r.timestamp || [], m = new Map();
    for (let i = 0; i < ts.length; i++) { const c = q.close[i]; if (typeof c === 'number' && isFinite(c)) m.set(ts[i] - (ts[i] % 60), [q.open[i], q.high[i], q.low[i], c]); }
    return m;
  };
  const estimar = (A, y) => {
    const m = etf[PROXY[A]]; if (!m || !y.length) return null;
    const uy = y[y.length - 1]; let base = null;
    for (let t = uy.time; t > uy.time - 600; t -= 60) if (m.has(t)) { base = m.get(t); break; }
    if (!base) return null;
    const k = uy.close / base[3], tk = ATIVOS[A].tick, arr = (v) => Math.round((v * k) / tk) * tk;
    const novas = [...m.keys()].filter((t) => t > uy.time).sort((a, b) => a - b);
    if (!novas.length || Date.now() / 1000 - novas[novas.length - 1] > 900) return null;
    return novas.map((t) => { const [o, h, l, c] = m.get(t); return { time: t, open: arr(o ?? c), high: arr(h ?? c), low: arr(l ?? c), close: arr(c), volume: 0 }; });
  };
  const yahoo = { velas: {}, atualizado: {}, anterior: {} }; let emYahoo = 0;
  let emVer = Date.now();
  while (Date.now() < ate) {
    if (Date.now() - emVer > 15000) { emVer = Date.now(); const v = verDe(); if (v && v !== minhaVer) { console.log('Ao vivo: us-sync atualizado, reiniciando'); break; } }
    if (outro()) { console.log('Ao vivo: outro us-sync ja esta rodando'); break; }
    gravarSeguro(trava, JSON.stringify({ pid: eu, em: Date.now(), versao: minhaVer }));
    let mudou = lerRT();
    const aoVivo = Object.keys(rt).filter((A) => Date.now() - rt[A].em < 10000);
    // Yahoo: a cada 5 s sem tempo real; a cada 20 s com (so completa as velas fechadas)
    if (Date.now() - emYahoo > (aoVivo.length ? 20000 : 5000)) {
      emYahoo = Date.now();
      for (const A of Object.keys(ATIVOS)) { try { const u = await ultimas(A); yahoo.velas[A] = u.velas; yahoo.atualizado[A] = u.atualizado; if (u.anterior > 0) yahoo.anterior[A] = u.anterior; } catch { /* tenta no proximo ciclo */ } }
      for (const s of new Set(Object.keys(PROXY).filter((A) => ATIVOS[A] && !aoVivo.includes(A)).map((A) => PROXY[A]))) { try { etf[s] = await lerEtf(s); } catch { /* proximo ciclo */ } }
      mudou = true;
    }
    if (mudou) {
      const vivo = { versao: Date.now(), fonte: aoVivo.length ? 'tempo-real' : 'yahoo', velas: {}, atualizado: { ...yahoo.atualizado }, anterior: { ...yahoo.anterior }, tempoReal: {}, estimado: {}, contrato: {}, primeiro: {}, diag: { ...diag, achados: { ...diag.achados } } };
      for (const A of Object.keys(ATIVOS)) {
        vivo.contrato[A] = (escolhaContrato[A] && escolhaContrato[A].sym) || '';
        if (!ATIVOS[A].semConversao) vivo.primeiro[A] = contratosDe(A)[0];
        const y = yahoo.velas[A] || [], R = aoVivo.includes(A) ? rt[A] : null;
        // mercado fechado e sem negocios novos: mesma regra do arquivo de velas (fecha no ultimo preco do BlackArrow)
        const RF = rt[A];
        if (RF && !RF.velas.length && RF.ultV > 0 && y.length) {
          const v = fecharComBlackArrow(A, y.map((x) => [x.time, x.open, x.high, x.low, x.close, x.volume]), RF.ultV);
          vivo.velas[A] = v.map(([time, open, high, low, close, volume]) => ({ time, open, high, low, close, volume })); continue;
        }
        if (!R) {
          const e = PROXY[A] ? estimar(A, y) : null;
          if (e) { vivo.velas[A] = [...y, ...e].slice(-60); vivo.estimado[A] = PROXY[A]; vivo.atualizado[A] = (e[e.length - 1].time + 60) * 1000; }
          else if (y.length) vivo.velas[A] = y;
          continue;
        }
        // velas fechadas do Yahoo (com volume) + a ultima do Yahoo e as mais novas do tempo real
        const ultY = y.length ? y[y.length - 1].time : 0;
        const fech = y.filter((v) => v.time < ultY), m = new Map();
        for (const v of R.velas) if (v.time >= ultY) m.set(v.time, { ...v });
        if (y.length) {
          const uy = y[y.length - 1], r0 = m.get(ultY);
          if (r0) m.set(ultY, { ...uy, high: Math.max(uy.high, r0.high), low: Math.min(uy.low, r0.low), close: r0.close });
          else if (!R.velas.length || R.velas[0].time > ultY) m.set(ultY, uy);
        }
        vivo.velas[A] = [...fech, ...[...m.values()].sort((a, b) => a.time - b.time)].slice(-60);
        vivo.atualizado[A] = R.em; vivo.tempoReal[A] = R.nome;
      }
      if (Object.keys(vivo.velas).length) gravarSeguro(path.join(CUSTOM, 'qt-vivo-us.json'), JSON.stringify(vivo));
    }
    await new Promise((r) => setTimeout(r, aoVivo.length ? 500 : 1000));
  }
  try { if (JSON.parse(fs.readFileSync(trava, 'utf8')).pid === eu) fs.unlinkSync(trava); } catch { /* ok */ }
}
