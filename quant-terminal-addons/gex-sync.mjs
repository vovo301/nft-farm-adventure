// gex-sync.mjs — niveis GEX do Radar no Quant Terminal
// Coloque em quant-terminal\scripts e rode:  node scripts/gex-sync.mjs
// Usa o mesmo motor do dashboard-radar (arquivos publicos da B3, sem chave) e grava
// um indicador por ativo na pasta custom (gex-win.js, gex-wdo.js, gex-petr4.js...).
// Motor de GEX a partir de dados públicos da B3 (posição em aberto + preço de referência de cada opção).
// Usado pela função /api/gex (Vercel) e pelo script scripts/gex.mjs (gera gex.json).
//
// Método (o mesmo usado pelos serviços de GEX):
//  1. Posição em aberto por opção: arquivo DerivativesOpenPositionFile da B3.
//  2. Preço de referência por opção: arquivo TradeInformationConsolidatedFile da B3.
//  3. Volatilidade implícita de cada opção por Black-Scholes (Black-76 nas opções de dólar futuro).
//  4. GEX por strike = gamma x posição x multiplicador x S² x 1%  (calls +, puts −: dealer vendido em puts, comprado em calls).
//  5. Gamma Flip = preço em que o GEX total (recalculado em cada preço) troca de sinal; Call Wall / Put Wall = strikes de maior GEX.

const B3_FILES = 'https://arquivos.b3.com.br/api';
const B3_QUOTE = 'https://cotacao.b3.com.br/mds/api/v1/instrumentQuotation/';
const LET_CALL = 'ABCDEFGHIJKL', LET_PUT = 'MNOPQRSTUVWX', LET_FUT = 'FGHJKMNQUVXZ';

// ---------------- calendário B3 ----------------
function easter(y) {
  const a = y % 19, b = Math.floor(y / 100), c = y % 100, d = Math.floor(b / 4), e = b % 4, f = Math.floor((b + 8) / 25);
  const g = Math.floor((b - f + 1) / 3), h = (19 * a + b - d - g + 15) % 30, i = Math.floor(c / 4), k = c % 4;
  const l = (32 + 2 * e + 2 * i - h - k) % 7, m = Math.floor((a + 11 * h + 22 * l) / 451);
  return new Date(Date.UTC(y, Math.floor((h + l - 7 * m + 114) / 31) - 1, ((h + l - 7 * m + 114) % 31) + 1));
}
const _fer = {};
function feriados(y) {
  if (_fer[y]) return _fer[y];
  const s = new Set(['01-01', '04-21', '05-01', '09-07', '10-12', '11-02', '11-15', '11-20', '12-24', '12-25', '12-31'].map(md => `${y}-${md}`));
  const e = easter(y).getTime();
  [-48, -47, -2, 60].forEach(o => s.add(new Date(e + o * 864e5).toISOString().slice(0, 10)));
  return (_fer[y] = s);
}
const iso = (d) => d.toISOString().slice(0, 10);
const util = (d) => { const w = d.getUTCDay(); return w !== 0 && w !== 6 && !feriados(d.getUTCFullYear()).has(iso(d)); };
const D = (y, m, d) => new Date(Date.UTC(y, m, d));
function nthWeekday(y, m, wd, n) { const w = D(y, m, 1).getUTCDay(); return D(y, m, 1 + ((wd - w + 7) % 7) + 7 * (n - 1)); }
function prevUtil(d) { const x = new Date(d); while (!util(x)) x.setUTCDate(x.getUTCDate() - 1); return x; }
function nextUtil(d) { const x = new Date(d); while (!util(x)) x.setUTCDate(x.getUTCDate() + 1); return x; }
function duEntre(a, b) { let n = 0; const d = new Date(a); while (d < b) { d.setUTCDate(d.getUTCDate() + 1); if (util(d)) n++; } return n; }
// Vencimentos
const vIbov = (y, m) => { const d15 = D(y, m, 15); let off = 3 - d15.getUTCDay(); if (off > 3) off -= 7; if (off < -3) off += 7; return nextUtil(new Date(d15.getTime() + off * 864e5)); };
const vAcao = (y, m) => prevUtil(nthWeekday(y, m, 5, 3));
const vDolar = (y, m) => nextUtil(D(y, m, 1));
// Ano do vencimento: a próxima ocorrência do mês a partir da data do arquivo
function anoDoMes(m, ref, fnVenc) { let y = ref.getUTCFullYear(); if (fnVenc(y, m) < ref) y++; return y; }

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

// ---------------- download dos arquivos ----------------
async function getText(url, ms = 60000) {
  const c = new AbortController(); const t = setTimeout(() => c.abort(), ms);
  try { const r = await fetch(url, { signal: c.signal, headers: { 'User-Agent': 'Mozilla/5.0 (compatible; RadarGEX/1.0)' } }); if (!r.ok) throw new Error(`HTTP ${r.status} ${url}`); return await r.text(); }
  finally { clearTimeout(t); }
}
async function arquivoB3(nome, data) {
  const meta = JSON.parse(await getText(`${B3_FILES}/download/requestname?fileName=${nome}&date=${data}`, 20000));
  if (!meta.redirectUrl) throw new Error(`${nome} ${data} indisponível`);
  return getText(`${B3_FILES}/${meta.redirectUrl.replace('~/', '')}`);
}
function csv(txt) {
  const linhas = txt.split(/\r?\n/).filter(l => l.includes(';'));
  const cab = linhas[0].split(';');
  return linhas.slice(1).map(l => { const c = l.split(';'); const o = {}; cab.forEach((h, i) => o[h] = c[i]); return o; });
}
const num = (s) => { if (s === undefined || s === null || s === '') return NaN; const v = parseFloat(String(s).replace(/\./g, '').replace(',', '.')); return isFinite(v) ? v : NaN; };
async function cotacaoB3(sym) {
  try { const j = JSON.parse(await getText(B3_QUOTE + sym, 12000)); return j && j.Trad && j.Trad[0] && j.Trad[0].scty; } catch (e) { return null; }
}
async function emLotes(itens, n, fn) { const out = []; for (let i = 0; i < itens.length; i += n) out.push(...await Promise.all(itens.slice(i, i + n).map(fn))); return out; }

// ---------------- cálculo dos níveis ----------------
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

// ---------------- montagem por ativo ----------------
const ACOES = { BOVA: 'BOVA11', PETR: 'PETR4', VALE: 'VALE3', ITUB: 'ITUB4', BBDC: 'BBDC4', BBAS: 'BBAS3', B3SA: 'B3SA3', ABEV: 'ABEV3' };

async function calcularGex({ data, comAcoes = true, janelaDias = 75, maxStrikesAcao = 100, log = () => {}, ibovFech = null } = {}) {
  // Data: último dia útil com arquivo publicado (tenta hoje e volta até 6 dias)
  let d0 = data ? new Date(data + 'T12:00:00Z') : new Date();
  let pos, neg, dataArq;
  for (let k = 0; k < 7; k++) {
    const d = new Date(d0.getTime() - k * 864e5); if (!util(d)) continue;
    try { pos = await arquivoB3('DerivativesOpenPositionFile', iso(d)); neg = await arquivoB3('TradeInformationConsolidatedFile', iso(d)); dataArq = d; break; }
    catch (e) { log(`sem arquivo ${iso(d)}: ${e.message}`); }
  }
  if (!pos) throw new Error('Arquivos da B3 indisponíveis');
  const ref = D(dataArq.getUTCFullYear(), dataArq.getUTCMonth(), dataArq.getUTCDate());
  const posicoes = csv(pos), negocios = csv(neg);
  const refPric = new Map(); negocios.forEach(n => { const p = num(n.RefPric); const l = num(n.LastPric); refPric.set(n.TckrSymb, isFinite(p) ? p : l); });
  const ultimo = new Map(); negocios.forEach(n => ultimo.set(n.TckrSymb, num(n.LastPric)));
  const di = await cotacaoB3('DI1F' + String(ref.getUTCFullYear() + 2).slice(2));
  const taxa = di && di.SctyQtn && isFinite(di.SctyQtn.curPrc) ? di.SctyQtn.curPrc / 100 : 0.14;
  const r = Math.log(1 + taxa);
  const T = (venc) => duEntre(ref, venc) / 252;
  // Preços do dia útil anterior (só para séries que vierem sem preço no arquivo do dia)
  let _ant = null;
  async function precosAnteriores() {
    if (_ant) return _ant;
    _ant = { ref: new Map(), data: null };
    // volta ate 10 dias uteis e para no primeiro dia que TEM precos de opcoes de dolar
    // (a B3 as vezes publica o arquivo sem nenhuma opcao de DOL/WDO, varios dias seguidos)
    const opcDolar = /^(DOL|WDO)[FGHJKMNQUVXZ]\d{2}[CP]\d{6}$/;
    for (let k = 1, uteis = 0; k <= 16 && uteis < 10; k++) {
      const d = new Date(ref.getTime() - k * 864e5); if (!util(d)) continue;
      uteis++;
      try {
        const linhas = csv(await arquivoB3('TradeInformationConsolidatedFile', iso(d)));
        if (!linhas.some(n => opcDolar.test(n.TckrSymb || '') && (num(n.RefPric) > 0 || num(n.LastPric) > 0))) { log(`sem precos de opcoes de dolar em ${iso(d)}`); continue; }
        linhas.forEach(n => { const p = num(n.RefPric), l = num(n.LastPric); _ant.ref.set(n.TckrSymb, isFinite(p) ? p : l); });
        _ant.data = iso(d); break;
      } catch (e) { log(`sem preços em ${iso(d)}`); }
    }
    return _ant;
  }
  const out = { geradoEm: new Date().toISOString(), dataArquivos: iso(ref), taxaDi: taxa, ativos: {}, avisos: [] };

  // ---- Dólar: opções de DOL (US$ 50 mil) e WDO (US$ 10 mil) sobre o futuro ----
  {
    const opts = [];
    posicoes.forEach(p => {
      const m = /^(DOL|WDO)([FGHJKMNQUVXZ])(\d{2})([CP])(\d{6})$/.exec(p.TckrSymb || ''); if (!m) return;
      const mes = LET_FUT.indexOf(m[2]), ano = 2000 + parseInt(m[3], 10), venc = vDolar(ano, mes);
      const t = T(venc); if (t <= 0 || t * 252 > janelaDias) return;
      const fut = `${m[1]}${m[2]}${m[3]}`, F = refPric.get(fut) || refPric.get(`DOL${m[2]}${m[3]}`);
      const oi = num(p.OpnIntrst), K = parseInt(m[5], 10), P = refPric.get(p.TckrSymb), call = m[4] === 'C';
      if (!(oi > 0) || !(F > 0)) return;
      opts.push({ K, T: t, call, oi, mult: m[1] === 'DOL' ? 50 : 10, P, F, venc: iso(venc), sym: p.TckrSymb, fut });
    });
    // Preço de referência do futuro vigente (o de vencimento mais próximo com opções)
    const Fs = opts.filter(o => o.T === Math.min(...opts.map(x => x.T)));
    const S0 = Fs.length ? Fs[0].F : NaN;
    // Séries sem preço no arquivo do dia: usa a IV do dia útil anterior (preço da opção e do futuro daquele dia)
    let usouAnterior = 0, dataAnt = null;
    if (opts.filter(o => o.P > 0).length < opts.length * 0.3) {
      const ant = await precosAnteriores(); dataAnt = ant.data;
      opts.forEach(o => {
        if (o.P > 0) return;
        const P = ant.ref.get(o.sym), F = ant.ref.get(o.fut) || ant.ref.get('DOL' + o.fut.slice(3));
        if (P > 0 && F > 0) { o.ivAnt = impliedVol(P, F, o.K, o.T + 1 / 252, r, o.call, true); usouAnterior++; }
      });
    }
    opts.forEach(o => { o.iv = o.P > 0 ? impliedVol(o.P, o.F, o.K, o.T, r, o.call, true) : (isFinite(o.ivAnt) ? o.ivAnt : NaN); });
    preencherIv(opts);
    const n = isFinite(S0) ? niveis(opts, S0, r, true, ref) : null;
    if (n) {
      out.ativos.WDO = { ...n, unidade: 'pontos (R$ por US$ 1.000)', fonte: 'Opções de DOL + WDO (B3)' };
      if (usouAnterior) { out.ativos.WDO.ivDe = dataAnt; out.avisos.push(`WDO: a B3 não publicou os preços das opções de dólar em ${iso(ref)}; volatilidade implícita de ${usouAnterior} séries calculada com os preços de ${dataAnt} (posições em aberto de ${iso(ref)})`); }
    }
    else out.avisos.push('WDO: dados insuficientes');
    log(`WDO: ${opts.length} opções`);
  }

  // ---- IBOV (níveis do WIN): opções de índice, strike = número x 1000 ----
  {
    const q = await cotacaoB3('IBOV'); const sq = q && q.SctyQtn;
    const S0 = ibovFech > 0 ? ibovFech : ibovFech === -1 ? NaN : (sq && isFinite(sq.curPrc) && isFinite(sq.prcFlcn) ? sq.curPrc / (1 + sq.prcFlcn / 100) : NaN); // fechamento da data do arquivo (ou o informado, para dias passados)
    const opts = [];
    posicoes.forEach(p => {
      const m = /^IBOV([A-X])(\d{2,3})(W([1-5]))?$/.exec(p.TckrSymb || ''); if (!m) return;
      const call = LET_CALL.includes(m[1]), mes = call ? LET_CALL.indexOf(m[1]) : LET_PUT.indexOf(m[1]);
      const ano = anoDoMes(mes, ref, vIbov);
      const venc = m[4] ? nextUtil(nthWeekday(ano, mes, 3, parseInt(m[4], 10))) : vIbov(ano, mes);
      const t = T(venc); if (t <= 0 || t * 252 > janelaDias) return;
      const oi = num(p.TtlPos), K = parseInt(m[2], 10) * 1000, P = refPric.get(p.TckrSymb);
      if (!(oi > 0)) return;
      opts.push({ K, T: t, call, oi, mult: 1, P, venc: iso(venc), sym: p.TckrSymb, dig: m[2].length });
    });
    // O numero no codigo da opcao NAO e sempre o strike (ex.: IBOVP15 = 150.000, IBOVL20 = 127.000, IBOVJ60 = 225.000).
    // Pega o strike oficial na descricao da B3 ("IBO/150000"); sem descricao, so confia no codigo de 3 digitos.
    let corrigidas = 0, descartadas = 0;
    await emLotes(opts, 12, async (o) => {
      const sc = await cotacaoB3(o.sym), mm = sc && /IBO\/(\d+)/.exec(sc.desc || '');
      if (mm) { const k = parseInt(mm[1], 10); if (k !== o.K) corrigidas++; o.K = k; }
      else if (o.dig < 3) { o.K = NaN; descartadas++; }
    });
    for (let k = opts.length - 1; k >= 0; k--) if (!isFinite(opts[k].K)) opts.splice(k, 1);
    log(`IBOV: ${corrigidas} strikes corrigidos pela descricao da B3, ${descartadas} sem descricao descartados`);
    opts.forEach(o => { o.iv = impliedVol(o.P, S0, o.K, o.T, r, o.call, false); });
    preencherIv(opts);
    const n = isFinite(S0) ? niveis(opts, S0, r, false, ref) : null;
    if (n) out.ativos.WIN = { ...n, unidade: 'pontos do IBOV (projetar para o WIN)', fonte: 'Opções de IBOV (B3)' };
    else out.avisos.push('IBOV/WIN: dados insuficientes');
    log(`IBOV: ${opts.length} opções`);
  }

  // ---- Ações e BOVA11: strike pela descrição de cada opção na cotação da B3 ----
  if (comAcoes) {
    for (const [raiz, tk] of Object.entries(ACOES)) {
      const S0 = ultimo.get(tk) || refPric.get(tk);
      if (!(S0 > 0)) { out.avisos.push(`${tk}: sem preço de fechamento`); continue; }
      const cand = [];
      posicoes.forEach(p => {
        const m = new RegExp(`^${raiz}([A-X])(\\d+)(W([1-5]))?$`).exec(p.TckrSymb || ''); if (!m) return;
        if (p.ISIN && !p.ISIN.slice(2, 7).startsWith(raiz)) return;
        if (raiz !== 'BOVA' && p.ISIN && p.ISIN[6] !== tk[4]) return; // separa PETR4 de PETR3 etc.
        const call = LET_CALL.includes(m[1]), mes = call ? LET_CALL.indexOf(m[1]) : LET_PUT.indexOf(m[1]);
        const ano = anoDoMes(mes, ref, vAcao);
        const venc = m[4] ? prevUtil(nthWeekday(ano, mes, 5, parseInt(m[4], 10))) : vAcao(ano, mes);
        const t = T(venc); if (t <= 0 || t * 252 > janelaDias) return;
        const oi = num(p.TtlPos); if (!(oi > 0)) return;
        cand.push({ sym: p.TckrSymb, T: t, call, oi, mult: 1, P: refPric.get(p.TckrSymb), venc: iso(venc) });
      });
      const top = cand.sort((a, b) => b.oi - a.oi).slice(0, maxStrikesAcao);
      await emLotes(top, 12, async (o) => {
        const s = await cotacaoB3(o.sym); const mm = s && /([\d.]+,\d{2})\s*$/.exec(s.desc || '');
        o.K = mm ? num(mm[1]) : NaN;
      });
      const opts = top.filter(o => isFinite(o.K));
      opts.forEach(o => { o.iv = impliedVol(o.P, S0, o.K, o.T, r, o.call, false); });
      preencherIv(opts);
      const n = niveis(opts, S0, r, false, ref);
      if (n) out.ativos[tk] = { ...n, unidade: 'R$', fonte: `Opções de ${tk} (B3, ${opts.length} séries de maior posição)` };
      else out.avisos.push(`${tk}: dados insuficientes`);
      log(`${tk}: ${opts.length}/${cand.length} opções`);
    }
  }
  // ---- Bitcoin (BIT): opcoes de BTC da Deribit (a B3 nao tem opcoes de BTC em aberto), so para o dia de hoje
  if (!data) {
    try { const bit = await gexBitcoin(posicoes, refPric, log); if (bit) out.ativos.BIT = bit; else out.avisos.push('BIT: sem dados de opcoes da Deribit'); }
    catch (e) { out.avisos.push('BIT: Deribit indisponivel (' + e.message + ')'); }
  }
  return out;
}
const MES_EN = { JAN: 0, FEB: 1, MAR: 2, APR: 3, MAY: 4, JUN: 5, JUL: 6, AUG: 7, SEP: 8, OCT: 9, NOV: 10, DEC: 11 };
async function gexBitcoin(posicoes, refPric, log = () => {}) {
  const j = JSON.parse(await getText('https://www.deribit.com/api/v2/public/get_book_summary_by_currency?currency=BTC&kind=option', 30000));
  const agora = Date.now(), opts = [];
  for (const x of j.result || []) {
    const m = /^BTC-(\d{1,2})([A-Z]{3})(\d{2})-(\d+)-([CP])$/.exec(x.instrument_name || ''); if (!m) continue;
    const venc = Date.UTC(2000 + +m[3], MES_EN[m[2]], +m[1], 8);  // vence as 08:00 UTC
    const T = (venc - agora) / (365 * 864e5), oi = +x.open_interest, iv = +x.mark_iv / 100;
    if (!(T > 0) || T > 75 / 365 || !(oi > 0) || !(iv > 0)) continue;
    opts.push({ K: +m[4], T, call: m[5] === 'C', oi, mult: 1, iv, F: +x.underlying_price });
  }
  if (opts.length < 6) return null;
  const idx = JSON.parse(await getText('https://www.deribit.com/api/v2/public/get_index_price?index_name=btc_usd', 15000));
  const S0 = idx.result && idx.result.index_price; if (!(S0 > 0)) return null;
  const n = niveis(opts, S0, 0, true, null); if (!n) return null;
  // contrato BIT vigente na B3 = o de maior posicao em aberto; dolar = WDO/DOL de maior posicao (R$ por US$ 1.000)
  const maior = (re) => posicoes.filter((p) => re.test(p.TckrSymb || '')).sort((a, b) => num(b.OpnIntrst) - num(a.OpnIntrst))[0];
  const cBit = maior(/^BIT[FGHJKMNQUVXZ]\d{2}$/), cDol = maior(/^(WDO|DOL)[FGHJKMNQUVXZ]\d{2}$/);
  const dolar = cDol ? refPric.get(cDol.TckrSymb) / 1000 : NaN, pBit = cBit ? refPric.get(cBit.TckrSymb) : NaN;
  if (!(dolar > 0)) return null;
  const e = dolar, x = (v) => (isFinite(v) ? v * e : v);
  return {
    ...n, flip: x(n.flip), emMin: x(n.emMin), emMax: x(n.emMax), pw1: x(n.pw1), cw1: x(n.cw1), block: x(n.block), sig1: x(n.sig1), spotRef: x(n.spotRef),
    strikes: n.strikes.map((k) => ({ ...k, k: k.k * e })), perfil: n.perfil.map((p) => ({ ...p, s: p.s * e })),
    usd: { flip: n.flip, pw1: n.pw1, cw1: n.cw1, block: n.block, spot: S0 }, escala: e, contratoBit: cBit ? cBit.TckrSymb : null, bitRef: pBit,
    unidade: 'R$ por 1 BTC (futuro BIT da B3)', fonte: `Opções de BTC da Deribit (${opts.length} séries), convertidas pelo dólar da B3 (${e.toFixed(4)})`,
  };
}



// Opções sem preço de referência válido recebem a IV mediana do mesmo vencimento
function preencherIv(opts) {
  const porT = new Map();
  opts.forEach(o => { if (isFinite(o.iv) && o.iv > 0.02 && o.iv < 2.5) { const a = porT.get(o.T) || []; a.push(o.iv); porT.set(o.T, a); } else o.iv = NaN; });
  const med = (a) => { const s = [...a].sort((x, y) => x - y); return s[Math.floor(s.length / 2)]; };
  const todas = [].concat(...porT.values());
  opts.forEach(o => { if (!isFinite(o.iv)) { const a = porT.get(o.T); o.iv = a && a.length ? med(a) : (todas.length ? med(todas) : NaN); } });
}

// ======================================================================
// Gerador dos indicadores do Quant Terminal
// ======================================================================
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { instalarDesenhos } from './qt-desenhos.mjs';

// Em qual gráfico do terminal cada nível é desenhado, e a escala para casar os preços
// o terminal recusa indicador com nome de mais de 80 caracteres: usa a forma curta quando passar
const nome80 = (longo, curto) => (longo.length <= 80 ? longo : curto.slice(0, 80));
const ALVOS = {
  WIN:    { arquivo: 'gex-win',    nome: 'GEX WIN - use no grafico ^BVSP', curto: 'GEX WIN', escala: 1,        dec: 0 },
  WDO:    { arquivo: 'gex-wdo',    nome: 'GEX WDO - use no grafico BRL=X', curto: 'GEX WDO', escala: 1 / 1000, dec: 4 },
  BIT:    { arquivo: 'gex-bitreal', nome: 'GEX BIT real - use no grafico CSV:BIT', curto: 'GEX BIT real', escala: 1, dec: 0, passo: 20 },
  BOVA11: { arquivo: 'gex-bova11', nome: 'GEX BOVA11', curto: 'GEX BOVA11',                     escala: 1,        dec: 2 },
  PETR4:  { arquivo: 'gex-petr4',  nome: 'GEX PETR4', curto: 'GEX PETR4',                      escala: 1,        dec: 2 },
  VALE3:  { arquivo: 'gex-vale3',  nome: 'GEX VALE3', curto: 'GEX VALE3',                      escala: 1,        dec: 2 },
  ITUB4:  { arquivo: 'gex-itub4',  nome: 'GEX ITUB4', curto: 'GEX ITUB4',                      escala: 1,        dec: 2 },
  BBDC4:  { arquivo: 'gex-bbdc4',  nome: 'GEX BBDC4', curto: 'GEX BBDC4',                      escala: 1,        dec: 2 },
  BBAS3:  { arquivo: 'gex-bbas3',  nome: 'GEX BBAS3', curto: 'GEX BBAS3',                      escala: 1,        dec: 2 },
  B3SA3:  { arquivo: 'gex-b3sa3',  nome: 'GEX B3SA3', curto: 'GEX B3SA3',                      escala: 1,        dec: 2 },
  ABEV3:  { arquivo: 'gex-abev3',  nome: 'GEX ABEV3', curto: 'GEX ABEV3',                      escala: 1,        dec: 2 },
};
const LINHAS = [
  { key: 'flip',  label: 'Gamma Flip', tag: 'GAMMA FLIP', color: '#fdd835', w: 2 },
  { key: 'cw1',   label: 'Call Wall',  tag: 'CALL WALL',  color: '#26a69a', w: 2 },
  { key: 'pw1',   label: 'Put Wall',   tag: 'PUT WALL',   color: '#ef5350', w: 2 },
  { key: 'block', label: 'Key Level',  tag: 'KEY LEVEL',  color: '#ab47bc', w: 2 },
  { key: 'emMax', label: 'EM max',     tag: 'EM MAX',     color: '#90a4ae', w: 1 },
  { key: 'emMin', label: 'EM min',     tag: 'EM MIN',     color: '#90a4ae', w: 1 },
  { key: 'sig1',  label: 'Sigma 1',    tag: 'SIGMA 1',    color: '#ff9800', w: 1 },
];

// Contrato vigente do WIN: vence na quarta mais próxima do dia 15 dos meses pares
function codigoWin(hoje) {
  const LET = 'FGHJKMNQUVXZ';
  for (let k = 0; k < 14; k++) {
    const y = hoje.getUTCFullYear() + Math.floor((hoje.getUTCMonth() + k) / 12), m = (hoje.getUTCMonth() + k) % 12;
    if (m % 2 !== 1) continue;
    // no dia util anterior ao vencimento e no proprio dia o volume ja esta no seguinte: troca automatica
    const prox = D(hoje.getUTCFullYear(), hoje.getUTCMonth(), hoje.getUTCDate()); do prox.setUTCDate(prox.getUTCDate() + 1); while (!util(prox));
    if (vIbov(y, m) > prox) return 'WIN' + LET[m] + String(y).slice(2);
  }
  return null;
}

const fmt = (v, dec) => Number(v).toLocaleString('pt-BR', { minimumFractionDigits: dec, maximumFractionDigits: dec });

function indicador(alvo, a, dataArq, extra) {
  const outputs = [], valores = {}, etiquetas = [];
  for (const L of LINHAS) {
    const v = a[L.key];
    if (!(typeof v === 'number' && isFinite(v))) continue;
    const y = alvo.passo ? Math.round(v * alvo.escala / alvo.passo) * alvo.passo : Math.round(v * alvo.escala * 10000) / 10000;
    let label = `${L.label} ${fmt(y, alvo.dec)}`;
    if (extra && extra.ratio) label += ` (WIN ${fmt(Math.round(v * extra.ratio / 5) * 5, 0)})`;
    if (L.key === 'flip') label += ` [${a.regime}]`;
    outputs.push({ key: L.key, label, kind: 'line', color: L.color, lineWidth: L.w });
    valores[L.key] = y;
    let tag = `${L.tag} ${fmt(y, alvo.dec)}`;
    if (L.key === 'flip') tag += ` · ${a.regime}`;
    etiquetas.push({ price: y, color: L.color, label: tag, text: L.key === 'pw1' || L.key === 'block' ? '#ffffff' : '#0b0e14' });
  }
  const nota = extra && extra.ratio
    ? `// Niveis em pontos do IBOV. Entre parenteses, o mesmo nivel em pontos do ${extra.win} (WIN/IBOV = ${extra.ratio.toFixed(5)}).\n`
    : '';
  return `// Gerado por gex-sync.mjs em ${new Date().toISOString()} com os arquivos da B3 de ${dataArq}.
// Regime ${a.regime}. Fonte: ${a.fonte}. Rode "node scripts/gex-sync.mjs" de novo para atualizar.
${nota}export default {
  name: ${JSON.stringify(nome80(alvo.nome.replace(alvo.curto, alvo.curto + ' niveis') + ' (' + alvo.curto + ')', alvo.curto + ' niveis (' + alvo.curto + ')'))},
  overlay: true,
  noAutoscale: true, // as linhas de GEX nao espremem os candles (a escala segue o preco)
  inputs: [
    { key: 'nomes', label: 'Nomes nos niveis', type: 'select', default: 'Principais', options: ['Principais', 'Todos', 'Nenhum'] },
  ],
  outputs: ${JSON.stringify(outputs, null, 2).replace(/\n/g, '\n  ')},
  calc(bars, p) {
    const v = ${JSON.stringify(valores)};
    const tags = ${JSON.stringify(etiquetas)};
    const principais = /^(GAMMA FLIP|CALL WALL|PUT WALL|KEY LEVEL)/;
    const out = {};
    for (const k of Object.keys(v)) out[k] = bars.map(() => v[k]);
    out.levelLines = p.nomes === 'Nenhum' ? [] : tags.filter((t) => p.nomes === 'Todos' || principais.test(t.label));
    return out;
  },
};
`;
}

// Mapa de calor do gamma: para cada coluna de N minutos, recalcula o GEX de cada strike no preco daquele momento
// (o gamma cresce perto do preco e cai longe dele) com as opcoes em aberto do dia (posicao da B3 da vespera).
// No dia de hoje soma as opcoes negociadas (custom/gex-opcoes-dia.json, do win-sync, ~15 min de atraso) e marca
// onde entraram ("niveis sendo adicionados"). Um no que o preco atravessou e seguiu em frente vai apagando (consumido).
function indicadorMapa(ativo, dias, passo) {
  const W = ativo === 'WIN';
  return `// Gerado por gex-sync.mjs em ${new Date().toISOString()}. Opcoes de ${Object.keys(dias).sort().join(', ')}.
// Mapa de calor do GEX: ciano = gamma positivo (o dealer freia o preco), magenta = gamma negativo (o dealer acelera).
// Mais claro = mais gamma. Cada dia usa a posicao em aberto da vespera (B3); o gamma e recalculado a cada coluna.
const DIAS = ${JSON.stringify(dias)};
const PASSO = ${passo}, ATIVO = ${JSON.stringify(ativo)};
const nd = (x) => Math.exp(-x * x / 2) / 2.5066282746;
function gamma(S, K, T, r, v, fut) {
  const F = fut ? S : S * Math.exp(r * T), d1 = (Math.log(F / K) + 0.5 * v * v * T) / (v * Math.sqrt(T));
  return (fut ? Math.exp(-r * T) : 1) * nd(d1) / (S * v * Math.sqrt(T));
}
const diaDe = (t) => new Date((t - 10800) * 1000).toISOString().slice(0, 10);
function uteis(a, b) { let n = 0; const d = new Date(a + 'T12:00:00Z'), f = new Date(b + 'T12:00:00Z'); while (d < f) { d.setUTCDate(d.getUTCDate() + 1); const w = d.getUTCDay(); if (w && w < 6) n++; } return n; }
const CHAVES = Object.keys(DIAS).sort();
let HOJE = null;
async function carregar() {
  try { const r = await fetch(new URL('gex-opcoes-dia.json', import.meta.url).href + '?t=' + Date.now(), { cache: 'no-store' }); if (r.ok) HOJE = await r.json(); } catch (e) { /* sem o arquivo */ }
}
await carregar();
if (typeof window !== 'undefined') setInterval(carregar, 60000);
const bi = (v) => { const a = Math.abs(v), sg = v < 0 ? '-' : ''; return a >= 1e9 ? sg + (a / 1e9).toFixed(1).replace('.', ',') + 'bi' : sg + Math.round(a / 1e6) + 'mi'; };
export default {
  name: ${JSON.stringify('GEX mapa de calor ' + ativo + ' (use no grafico CSV:' + ativo + ')')},
  overlay: true,
  noAutoscale: true,
  inputs: [
    { key: 'forma', label: 'Forma', type: 'select', default: 'Blocos (como no exemplo)', options: ['Blocos (como no exemplo)', 'Elipses (bolhas deitadas)', 'Faixas continuas'] },
    { key: 'coluna', label: 'Largura de cada bloco (minutos)', type: 'int', default: 5, min: 1, max: 60 },
    { key: 'dias', label: 'Dias para tras', type: 'int', default: 5, min: 1, max: 15 },
    { key: 'faixa', label: 'Strikes ate (% do preco)', type: 'float', default: ${W ? 3 : 2}, min: 0.5, max: 10, step: 0.5 },
    { key: 'minimo', label: 'Esconder strikes com menos de X% do maior', type: 'int', default: 6, min: 0, max: 60 },
    { key: 'consumo', label: 'No consumido (preco atravessou e seguiu)', type: 'select', default: 'Apagar', options: ['Apagar', 'Nao apagar'] },
    { key: 'consDist', label: 'Consumido: seguir pelo menos X% alem do strike', type: 'float', default: ${W ? 0.12 : 0.08}, min: 0.01, max: 2, step: 0.01 },
    { key: 'novos', label: 'Opcoes negociadas hoje (B3, ~15 min de atraso)', type: 'select', default: 'Somar ao mapa e marcar', options: ['Somar ao mapa e marcar', 'So marcar', 'Nao usar'] },
    { key: 'hist', label: 'Histograma do gamma na lateral (agora)', type: 'select', default: 'Sim', options: ['Sim', 'Nao'] },
    { key: 'histLarg', label: 'Histograma: largura (% do grafico)', type: 'int', default: 16, min: 6, max: 40 },
    { key: 'espessura', label: 'Espessura (% do espaco entre strikes)', type: 'int', default: 60, min: 10, max: 100 },
    { key: 'opacidade', label: 'Opacidade (%)', type: 'int', default: 85, min: 10, max: 100 },
    { key: 'contraste', label: 'Contraste (menor = mostra os strikes fracos)', type: 'float', default: ${W ? 0.6 : 0.4}, min: 0.2, max: 2, step: 0.1 },
    { key: 'cores', label: 'Cores', type: 'select', default: 'Ciano e magenta', options: ['Ciano e magenta', 'Verde e vermelho'] },
  ],
  outputs: [{ key: 'gexTotal', label: 'GEX total no preco', kind: 'line', color: '#00000000' }],
  calc(bars, p) {
    const n = bars.length, tot = new Array(n).fill(NaN);
    if (!n || !CHAVES.length) return { gexTotal: tot };
    const diasGraf = [...new Set(bars.map((b) => diaDe(b.time)))].sort().slice(-p.dias), ok = new Set(diasGraf);
    const H = HOJE && HOJE.ativos && HOJE.ativos[ATIVO] && p.novos !== 'Nao usar' ? HOJE : null;
    const colunas = [], novos = [], todos = [];
    let i = 0, diaAtual = null, estado = null, extra = null, ptr = 0;
    while (i < n) {
      const d = diaDe(bars[i].time);
      if (!ok.has(d)) { i++; continue; }
      let k = null; for (const c of CHAVES) if (c < d) k = c; // posicao em aberto da vespera
      const snap = k && DIAS[k];
      if (d !== diaAtual) { diaAtual = d; estado = new Map(); extra = new Map(); ptr = 0; }
      const t0 = bars[i].time, bloco = Math.floor(((t0 - 10800) % 86400) / (60 * p.coluna));
      let j = i, hi = bars[i].high, lo = bars[i].low;
      while (j + 1 < n && diaDe(bars[j + 1].time) === d && Math.floor(((bars[j + 1].time - 10800) % 86400) / (60 * p.coluna)) === bloco) { j++; hi = Math.max(hi, bars[j].high); lo = Math.min(lo, bars[j].low); }
      if (snap) {
        const Sg = bars[j].close, S = Sg / snap.escala, min = ((bars[j].time - 10800) % 86400) / 60;
        const passou = (uteis(k, d) - 1 + Math.max(0, Math.min(1, (min - 540) / 570))) / 252;
        const porK = new Map(); let total = 0;
        const somar = (K, T, call, oim, iv, mapa) => {
          const Te = T - passou; if (Te <= 0.1 / 252) return 0; // ja venceu
          const g = (call ? 1 : -1) * gamma(S, K, Te, snap.r, iv, snap.fut) * oim * S * S * 0.01;
          total += g;
          if (mapa && Math.abs(K / S - 1) * 100 <= p.faixa) { const y = Math.round(K * snap.escala / PASSO) * PASSO; mapa.set(y, (mapa.get(y) || 0) + g); }
          return g;
        };
        for (const [K, T, call, oim, iv] of snap.opcoes) somar(K, T, call, oim, iv, porK);
        // opcoes negociadas hoje ate o fim deste bloco: entram como posicao nova a partir dali
        if (H && d === H.data && H.ativos[ATIVO].snap === k) {
          const L = H.ativos[ATIVO].itens, ivDe = new Map(snap.opcoes.map((o) => [o[0] + '|' + o[2] + '|' + o[1], o[4]]));
          const marca = new Map();
          while (ptr < L.length && L[ptr][0] <= bars[j].time) {
            const [t, K, call, q, T] = L[ptr++]; if (t < t0 - 60 * p.coluna * 3) { const c = K + '|' + call + '|' + T; extra.set(c, (extra.get(c) || 0) + q); continue; }
            const c = K + '|' + call + '|' + T; extra.set(c, (extra.get(c) || 0) + q);
            const iv = ivDe.get(c) || 0.2, Te = T - passou; if (Te <= 0.1 / 252) continue;
            const g = (call ? 1 : -1) * gamma(S, K, Te, snap.r, iv, snap.fut) * q * S * S * 0.01, y = Math.round(K * snap.escala / PASSO) * PASSO;
            const m = marca.get(y) || { g: 0, q: 0 }; m.g += g; m.q += q; marca.set(y, m);
          }
          if (p.novos.startsWith('Somar')) for (const [c, q] of extra) { const [K, call, T] = c.split('|').map(Number); somar(K, T, call, q, ivDe.get(c) || 0.2, porK); }
          for (const [y, m] of marca) novos.push({ t: t0, ate: bars[j].time, p: y, g: m.g, q: m.q });
        }
        // no consumido: o preco atravessou o strike e seguiu pelo menos consDist% para o outro lado
        const dist = Sg * p.consDist / 100, cel = [];
        for (const [y, g] of porK) {
          let e = estado.get(y);
          if (!e) { e = { lado: Math.sign(bars[i].open - y) || 1, toque: false, cons: false }; estado.set(y, e); }
          if (!e.cons && p.consumo === 'Apagar') {
            if (lo <= y && hi >= y) e.toque = true;
            const ate = (bars[j].close - y) * e.lado;
            if (e.toque && ate < -dist) e.cons = true;          // atravessou e seguiu: consumido
            else if (e.toque && ate > dist) e.toque = false;    // tocou e voltou: defendido (continua aceso)
          }
          cel.push([y, g, e.cons ? 0.18 : 1]);
          todos.push(Math.abs(g));
        }
        colunas.push({ de: t0, ate: bars[j].time, cel });
        for (let q = i; q <= j; q++) tot[q] = total;
      }
      i = j + 1;
    }
    if (!colunas.length) return { gexTotal: tot };
    todos.sort((a, b) => a - b);
    const max = todos[Math.floor(todos.length * 0.98)] || todos[todos.length - 1];
    const ks = [...new Set(colunas[colunas.length - 1].cel.map((c) => c[0]))].sort((a, b) => a - b);
    let gap = Infinity; for (let q = 1; q < ks.length; q++) gap = Math.min(gap, ks[q] - ks[q - 1]);
    const vm = p.cores === 'Verde e vermelho';
    const ult = colunas[colunas.length - 1].cel, mx = Math.max(1, ...ult.map((c) => Math.abs(c[1])));
    const levelProfile = p.hist === 'Sim' ? { estilo: 'centro', width: p.histLarg, labels: true, thickness: 0.8,
      rows: ult.map(([pr, g]) => ({ price: pr, value: g, label: Math.abs(g) >= 0.04 * mx ? bi(g) : '', color: g >= 0 ? (vm ? 'rgba(38,166,154,0.85)' : 'rgba(64,224,208,0.85)') : (vm ? 'rgba(239,83,80,0.85)' : 'rgba(214,20,90,0.85)') })) } : undefined;
    const forma = p.forma.startsWith('Elip') ? 'elipse' : p.forma.startsWith('Faixas') ? 'faixa' : 'bloco';
    return { gexTotal: tot, levelProfile, mapaCalor: { colunas, novos, max, minimo: p.minimo / 100, gap: isFinite(gap) ? gap : PASSO * 10, opacidade: p.opacidade / 100, espessura: p.espessura / 100, gama: p.contraste, forma, corPos: vm ? '38,166,154' : '64,224,208', corNeg: vm ? '239,83,80' : '255,20,147' } };
  },
};
`;
}

// Perfil de strikes: barras presas na escala de preço, crescendo para a esquerda conforme o GEX.
const FAIXA_PADRAO = 8; // % acima e abaixo do preço
const bi = (v) => { const a = Math.abs(v), s = v < 0 ? '-' : '+'; return a >= 1e9 ? `${s}${fmt(a / 1e9, 1)}bi` : `${s}${fmt(a / 1e6, 0)}mi`; };
function indicadorStrikes(alvo, a, dataArq, extra) {
  const S0 = a.spotRef;
  const lista = (a.strikes || []).filter((e) => e.call || e.put).sort((x, y) => y.k - x.k)
    .map((e) => {
      const y = alvo.passo ? Math.round(e.k * alvo.escala / alvo.passo) * alvo.passo : Math.round(e.k * alvo.escala * 10000) / 10000;
      const win = extra && extra.ratio ? ` | WIN ${fmt(Math.round(e.k * extra.ratio / 5) * 5, 0)}` : '';
      return { price: y, call: e.call, put: e.put, dist: Math.abs(e.k / S0 - 1) * 100, nome: `${fmt(y, alvo.dec)}${win}` };
    });
  if (!lista.length) return null;
  return `// Gerado por gex-sync.mjs em ${new Date().toISOString()} com os arquivos da B3 de ${dataArq}.
// Perfil de GEX por strike, preso na escala de preço. Verde = calls (freiam o preço), vermelho = puts (aceleram).
// Quanto maior o GEX, mais a barra cresce para a esquerda. Precisa do desenho "level-profile" que o gex-sync instala.
const STRIKES = ${JSON.stringify(lista.map(({ price, call, put, dist, nome }) => ({ price, call: Math.round(call), put: Math.round(put), dist: Math.round(dist * 100) / 100, nome })))};
const bi = (v) => { const a = Math.abs(v), s = v < 0 ? '-' : '+'; return a >= 1e9 ? s + (a / 1e9).toFixed(1).replace('.', ',') + 'bi' : s + Math.round(a / 1e6) + 'mi'; };
export default {
  name: ${JSON.stringify(nome80(alvo.nome.replace(alvo.curto, alvo.curto + ' perfil de strikes') + ' (' + alvo.curto + ' strikes)', alvo.curto + ' perfil de strikes (' + alvo.curto + ' strikes)'))},
  overlay: true,
  noAutoscale: true, // as linhas de GEX nao espremem os candles (a escala segue o preco)
  inputs: [
    { key: 'width', label: 'Largura maxima (% do grafico)', type: 'int', default: 25, min: 5, max: 60 },
    { key: 'faixa', label: 'Strikes ate (% do preco)', type: 'float', default: ${FAIXA_PADRAO}, min: 1, max: 12 },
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


const aqui = path.dirname(fileURLToPath(import.meta.url));
const pasta = process.env.GEX_OUT || path.join(aqui, '..', 'custom');
if (!fs.existsSync(pasta)) { console.error(`Nao achei a pasta custom em ${pasta}. Coloque este arquivo dentro de quant-terminal\\scripts.`); process.exit(1); }

const perfil = instalarDesenhos(process.env.GEX_ROOT || path.join(aqui, '..'));
if (perfil === 'instalado') console.log('Desenhos extras instalados no terminal.');
else if (perfil !== 'ok') console.log('Aviso: os desenhos extras nao foram instalados (' + perfil + ').');
console.log('Baixando os arquivos da B3 e calculando o GEX (pode levar 1 a 2 minutos)...');
const out = await calcularGex({ log: () => {} });

// Razão WIN/IBOV agora, para mostrar cada nível também em pontos do WIN
let extraWin = null;
try {
  const win = codigoWin(new Date());
  const [qi, qw] = await Promise.all([cotacaoB3('IBOV'), cotacaoB3(win)]);
  const pi = qi && qi.SctyQtn && qi.SctyQtn.curPrc, pw = qw && qw.SctyQtn && qw.SctyQtn.curPrc;
  if (pi > 0 && pw > 0) extraWin = { win, ratio: pw / pi, pi, pw };
} catch (e) { /* sem cotação ao vivo: só os pontos do IBOV */ }

const feitos = [];
for (const [tk, a] of Object.entries(out.ativos)) {
  const alvo = ALVOS[tk]; if (!alvo) continue;
  const ex = tk === 'WIN' ? extraWin : null;
  fs.writeFileSync(path.join(pasta, alvo.arquivo + '.js'), indicador(alvo, a, out.dataArquivos, ex));
  const st = indicadorStrikes(alvo, a, out.dataArquivos, ex);
  if (st) fs.writeFileSync(path.join(pasta, alvo.arquivo + '-strikes.js'), st);
  // WIN de verdade (grafico CSV:WIN, feito pelo win-sync): os mesmos niveis convertidos pela razao WIN/IBOV de agora
  if (tk === 'WIN' && extraWin) {
    const real = { arquivo: 'gex-winreal', nome: `GEX WIN real - use no grafico CSV:WIN`, curto: 'GEX WIN real', escala: extraWin.ratio, dec: 0, passo: 5 };
    fs.writeFileSync(path.join(pasta, real.arquivo + '.js'), indicador(real, a, out.dataArquivos, null));
    const st2 = indicadorStrikes(real, a, out.dataArquivos, null);
    if (st2) fs.writeFileSync(path.join(pasta, real.arquivo + '-strikes.js'), st2);
    feitos.push('WIN real');
  }
  // WDO de verdade (grafico CSV:WDO): os niveis ja estao em pontos do dolar futuro, de meio em meio ponto
  if (tk === 'WDO') {
    const real = { arquivo: 'gex-wdoreal', nome: `GEX WDO real - use no grafico CSV:WDO`, curto: 'GEX WDO real', escala: 1, dec: 1, passo: 0.5 };
    fs.writeFileSync(path.join(pasta, real.arquivo + '.js'), indicador(real, a, out.dataArquivos, null));
    const st2 = indicadorStrikes(real, a, out.dataArquivos, null);
    if (st2) fs.writeFileSync(path.join(pasta, real.arquivo + '-strikes.js'), st2);
    feitos.push('WDO real');
  }
  feitos.push(`${tk} (${a.regime})`);
}
// Histórico diário dos níveis (data/gex-historico.json), em pontos do WIN e do WDO de verdade, para o win-sync
// saber o regime de gamma (acima ou abaixo do Flip) de cada dia, e não só o de hoje.
// "node scripts/gex-sync.mjs --historico 5" também calcula e guarda os 5 dias anteriores.
const arqHist = path.join(process.env.GEX_ROOT || path.join(aqui, '..'), 'data', 'gex-historico.json');
function guardarHistorico(o, ratio) {
  let hist = {};
  try { hist = JSON.parse(fs.readFileSync(arqHist, 'utf8')); } catch { /* primeiro dia */ }
  const nv = (a, r, passo) => Object.fromEntries(['flip', 'cw1', 'pw1', 'block'].filter((k) => Number.isFinite(a[k]))
    .map((k) => [k, Math.round(a[k] * r / passo) * passo]));
  const dia = {};
  if (o.ativos.WIN && ratio) dia.WIN = { ...nv(o.ativos.WIN, ratio, 5), regime: o.ativos.WIN.regime };
  if (o.ativos.WDO) dia.WDO = { ...nv(o.ativos.WDO, 1, 0.5), regime: o.ativos.WDO.regime };
  if (o.ativos.BIT) dia.BIT = { ...nv(o.ativos.BIT, 1, 20), regime: o.ativos.BIT.regime };
  if (!Object.keys(dia).length) return;
  hist[o.dataArquivos] = dia;
  fs.mkdirSync(path.dirname(arqHist), { recursive: true });
  fs.writeFileSync(arqHist, JSON.stringify(hist, null, 1));
}
// Mapa de calor do gamma: as opcoes de cada dia em data/gex-mapa.json (ultimos 15 dias) e o indicador gex-mapa-*.js
const arqMapa = path.join(process.env.GEX_ROOT || path.join(aqui, '..'), 'data', 'gex-mapa.json');
function guardarMapa(o, ratio) {
  let h = {}; try { h = JSON.parse(fs.readFileSync(arqMapa, 'utf8')); } catch { /* primeiro dia */ }
  const dia = {};
  if (o.ativos.WIN && o.ativos.WIN.mapa && ratio) dia.WIN = { escala: ratio, ...o.ativos.WIN.mapa };
  if (o.ativos.WDO && o.ativos.WDO.mapa) dia.WDO = { escala: 1, ...o.ativos.WDO.mapa };
  if (!Object.keys(dia).length) return;
  h[o.dataArquivos] = dia;
  for (const k of Object.keys(h).sort().slice(0, -15)) delete h[k];
  fs.mkdirSync(path.dirname(arqMapa), { recursive: true }); fs.writeFileSync(arqMapa, JSON.stringify(h));
}
function gravarMapas() {
  let h = {}; try { h = JSON.parse(fs.readFileSync(arqMapa, 'utf8')); } catch { return; }
  for (const [a, arq, passo] of [['WIN', 'gex-mapa-win', 5], ['WDO', 'gex-mapa-wdo', 0.5]]) {
    const dias = Object.fromEntries(Object.entries(h).filter(([, v]) => v[a]).map(([d, v]) => [d, v[a]]));
    if (Object.keys(dias).length) fs.writeFileSync(path.join(pasta, arq + '.js'), indicadorMapa(a, dias, passo));
  }
}
try { guardarMapa(out, extraWin && extraWin.ratio); } catch (e) { console.log('Aviso: nao consegui guardar o mapa de calor (' + e.message + ').'); }
try { guardarHistorico(out, extraWin && extraWin.ratio); } catch (e) { console.log('Aviso: nao consegui guardar o historico de niveis (' + e.message + ').'); }
if (process.argv[2] === '--historico') {
  const nDias = Math.max(1, Math.min(30, parseInt(process.argv[3] || '5', 10) || 5));
  // fechamento do Ibovespa de cada dia (Yahoo), porque a cotação da B3 só tem o de hoje
  const fech = {};
  try {
    const r = await fetch('https://query1.finance.yahoo.com/v8/finance/chart/%5EBVSP?interval=1d&range=3mo', { headers: { 'User-Agent': 'Mozilla/5.0 (compatible; RadarGEX/1.0)' } });
    const j = (await r.json()).chart.result[0], c = j.indicators.quote[0].close;
    j.timestamp.forEach((t, k) => { if (Number.isFinite(c[k])) fech[new Date((t - 10800) * 1000).toISOString().slice(0, 10)] = c[k]; });
  } catch (e) { console.log('Historico: sem fechamentos do Ibovespa (' + e.message + '); o WIN dos dias passados fica de fora.'); }
  let d = new Date(out.dataArquivos + 'T12:00:00Z');
  for (let k = 0; k < nDias; k++) {
    d = new Date(d.getTime() - 864e5); while (!util(d)) d = new Date(d.getTime() - 864e5);
    try {
      const o = await calcularGex({ data: iso(d), comAcoes: false, log: () => {}, ibovFech: fech[iso(d)] || -1 });
      guardarHistorico(o, extraWin && extraWin.ratio);
      const rr = o.ativos.WIN && fech[o.dataArquivos] && extraWin ? extraWin.ratio : null; // razao WIN/IBOV de hoje (aproximada para os dias passados)
      try { guardarMapa(o, rr); } catch { /* sem mapa nesse dia */ }
      console.log(`Historico: niveis de ${o.dataArquivos} guardados (WIN ${o.ativos.WIN ? o.ativos.WIN.regime : '-'}, WDO ${o.ativos.WDO ? o.ativos.WDO.regime : '-'})`);
      d = new Date(o.dataArquivos + 'T12:00:00Z');
    } catch (e) { console.log(`Historico: sem arquivos da B3 perto de ${iso(d)} (${e.message})`); }
  }
}

try { gravarMapas(); feitos.push('mapa de calor'); } catch (e) { console.log('Aviso: mapa de calor nao gravado (' + e.message + ').'); }
console.log(`Pronto. Niveis da B3 de ${out.dataArquivos}: ${feitos.join(', ')}`);
if (extraWin) console.log(`${extraWin.win} ${fmt(extraWin.pw, 0)} / IBOV ${fmt(extraWin.pi, 0)} = ${extraWin.ratio.toFixed(5)}`);
if (out.avisos.length) console.log('Avisos: ' + out.avisos.join(' | '));
console.log('Recarregue a pagina do terminal (Ctrl+F5) e procure "GEX" em Indicators.');

// ES e NQ (CME): o mesmo botao "Atualizar niveis de GEX do dia" recalcula os niveis deles (us-sync.mjs --gex)
try {
  const us = path.join(aqui, 'us-sync.mjs');
  if (fs.existsSync(us)) {
    console.log('Calculando o GEX do ES e do NQ...');
    const { spawnSync } = await import('node:child_process');
    const r = spawnSync(process.execPath, [us, '--gex'], { cwd: path.join(aqui, '..'), env: { ...process.env, QT_ROOT: process.env.GEX_ROOT || path.join(aqui, '..'), ELECTRON_RUN_AS_NODE: '1' }, encoding: 'utf8', timeout: 180000, windowsHide: true });
    for (const l of String(r.stdout || '').split('\n')) if (/^GEX /.test(l)) console.log(l);
  } else console.log('ES e NQ: falta o us-sync.mjs (use Atualizar extras pela internet).');
} catch (e) { console.log('ES e NQ: GEX nao calculado (' + e.message + ').'); }
