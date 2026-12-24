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
    // Entradas por opção (±15% do preço): o navegador recalcula o GEX de cada strike, as walls e o regime
    // no preço ao vivo. [strike, T em anos, IV, posição x multiplicador, 1 = call / 0 = put]
    calc: { r, fut },
    opc: validas.filter(o => Math.abs(o.K / S0 - 1) <= 0.15)
      .map(o => [o.K, Math.round(o.T * 1e5) / 1e5, Math.round(o.iv * 1e4) / 1e4, o.oi * o.mult, o.call ? 1 : 0]),
    perfil: perfil.map(p => ({ s: Math.round(p.s * 100) / 100, g: Math.round(p.g) }))
  };
}

// ---------------- montagem por ativo ----------------
const ACOES = { BOVA: 'BOVA11', PETR: 'PETR4', VALE: 'VALE3', ITUB: 'ITUB4', BBDC: 'BBDC4', BBAS: 'BBAS3', B3SA: 'B3SA3', ABEV: 'ABEV3' };

export async function calcularGex({ data, comAcoes = true, janelaDias = 75, maxStrikesAcao = 100, log = () => {} } = {}) {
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
  // Mesma ideia para opções de IBOV e de ações: a B3 às vezes publica o arquivo do dia sem os preços delas.
  // Volta até 10 dias úteis e usa o primeiro dia que tem preço para essas séries (arquivos guardados por data).
  const _arqs = new Map();
  async function precosAnterioresDe(re) {
    for (let k = 1, uteis = 0; k <= 16 && uteis < 10; k++) {
      const d = new Date(ref.getTime() - k * 864e5); if (!util(d)) continue;
      uteis++;
      if (!_arqs.has(iso(d))) {
        let m = null;
        try { m = new Map(); csv(await arquivoB3('TradeInformationConsolidatedFile', iso(d))).forEach(n => { const p = num(n.RefPric), l = num(n.LastPric); m.set(n.TckrSymb, isFinite(p) ? p : l); }); }
        catch (e) { m = null; }
        _arqs.set(iso(d), m);
      }
      const m = _arqs.get(iso(d));
      if (m && [...m.entries()].some(([sym, v]) => re.test(sym) && v > 0)) return { ref: m, data: iso(d) };
    }
    return { ref: new Map(), data: null };
  }
  // IV das séries sem preço no dia: preço da opção e do ativo do dia anterior com preço (1 dia útil a mais de prazo)
  async function ivAnterior(opts, re, ativoAnt, fut, nome) {
    if (opts.filter(o => o.P > 0).length >= opts.length * 0.3) return;
    const ant = await precosAnterioresDe(re), Sa = ativoAnt(ant.ref); let n = 0;
    if (Sa > 0) opts.forEach(o => { if (o.P > 0) return; const P = ant.ref.get(o.sym); if (P > 0) { o.iv = impliedVol(P, Sa, o.K, o.T + 1 / 252, r, o.call, fut); n++; } });
    if (n) out.avisos.push(`${nome}: a B3 não publicou os preços das opções em ${iso(ref)}; volatilidade implícita de ${n} séries com os preços de ${ant.data} (posições em aberto de ${iso(ref)})`);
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
    const S0 = sq && isFinite(sq.curPrc) && isFinite(sq.prcFlcn) ? sq.curPrc / (1 + sq.prcFlcn / 100) : NaN; // fechamento da data do arquivo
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
    await ivAnterior(opts, /^IBOV[A-X]\d/, (m) => m.get('IBOV11'), false, 'IBOV/WIN');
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
      await ivAnterior(opts, new RegExp(`^${raiz}[A-X]\\d`), (m) => m.get(tk), false, tk);
      preencherIv(opts);
      const n = niveis(opts, S0, r, false, ref);
      if (n) out.ativos[tk] = { ...n, unidade: 'R$', fonte: `Opções de ${tk} (B3, ${opts.length} séries de maior posição)` };
      else out.avisos.push(`${tk}: dados insuficientes`);
      log(`${tk}: ${opts.length}/${cand.length} opções`);
    }
  }
  // ---- Bitcoin: a B3 nao tem opcoes de BTC com posicao em aberto. Usa as opcoes de BTC da Deribit (maior mercado de
  // opcoes de bitcoin) e converte os niveis para o futuro de Bitcoin da B3 (BIT, R$ por 1 BTC) pelo dolar do arquivo da B3.
  try {
    const bit = await gexBitcoin(posicoes, refPric, log);
    if (bit) out.ativos.BIT = bit; else out.avisos.push('BIT: sem dados de opcoes da Deribit');
  } catch (e) { out.avisos.push('BIT: Deribit indisponivel (' + e.message + ')'); }
  for (const tk of ['ES', 'NQ', 'MNQ', 'MYM', 'QQQ', 'EWZ', 'MCL', 'MGC']) {
    try { const u = await gexUsNasdaq(tk); if (u) out.ativos[tk] = u; else out.avisos.push(tk + ': sem opcoes da Nasdaq'); }
    catch (e) { out.avisos.push(tk + ': Nasdaq indisponivel (' + e.message + ')'); }
  }
  return out;
}

// EWZ (opcoes nos EUA): calculado no NAVEGADOR de quem abre o Radar, com a cadeia publica da Cboe (atraso de 15 min).
// (a Cboe nao atende servidores de nuvem, entao isto nao roda no GitHub)
export async function gexEwzCboe() {
  const r = await fetch('https://cdn.cboe.com/api/global/delayed_quotes/options/EWZ.json');
  if (!r.ok) throw new Error('Cboe HTTP ' + r.status);
  const d = (await r.json()).data || {};
  const S0 = +d.current_price || +d.close; if (!(S0 > 0)) return null;
  const agora = Date.now(), opts = [];
  for (const o of d.options || []) {
    const m = /^EWZ(\d{2})(\d{2})(\d{2})([CP])(\d{8})$/.exec(o.option || ''); if (!m) continue;
    const venc = Date.UTC(2000 + +m[1], +m[2] - 1, +m[3], 21);
    const T = (venc - agora) / (365 * 864e5), oi = +o.open_interest, iv = +o.iv;
    if (!(T > 0) || T > 75 / 365 || !(oi > 0) || !(iv > 0)) continue;
    opts.push({ K: +m[5] / 1000, T, call: m[4] === 'C', oi, mult: 100, iv });
  }
  if (opts.length < 6) return null;
  const n = niveis(opts, S0, 0.04, false, null); if (!n) return null;
  return { ...n, unidade: 'US$', fonte: `Opções de EWZ (Cboe, ${opts.length} séries, atraso de 15 min, calculado no navegador)`, geradoEm: new Date().toISOString() };
}

// ES e NQ (CME): opcoes do S&P 500 (SPX/SPXW) e do Nasdaq 100 (NDX/NDXP) da Cboe, calculadas no NAVEGADOR (atraso de 15 min).
// Os niveis saem em pontos do indice e sao convertidos para o futuro pela razao futuro/indice de agora (se houver a cotacao do futuro).
const US_CBOE = {
  ES: { arq: '_SPX', re: /^SPXW?(\d{2})(\d{2})(\d{2})([CP])(\d{8})$/, nome: 'S&P 500 (SPX)' },
  NQ: { arq: '_NDX', re: /^NDXP?(\d{2})(\d{2})(\d{2})([CP])(\d{8})$/, nome: 'Nasdaq 100 (NDX)' },
  // MNQ (micro Nasdaq): mesmo preco do NQ, mesmas opcoes do NDX
  MNQ: { arq: '_NDX', re: /^NDXP?(\d{2})(\d{2})(\d{2})([CP])(\d{8})$/, nome: 'Nasdaq 100 (NDX)' },
  // MYM (micro Dow, CME): opções do DIA (ETF = Dow / 100), convertidas para o futuro pela razão futuro/DIA (~100)
  MYM: { arq: 'DIA', re: /^DIA(\d{2})(\d{2})(\d{2})([CP])(\d{8})$/, nome: 'DIA (Dow Jones)', razao: 100, passo: 1 },
  // QQQ (ETF do Nasdaq 100): níveis no próprio QQQ, em US$
  QQQ: { arq: 'QQQ', re: /^QQQ(\d{2})(\d{2})(\d{2})([CP])(\d{8})$/, nome: 'QQQ (Nasdaq 100)', passo: 0.01 },
};
export async function gexUsCboe(tk, precoFut, escala) {
  const c = US_CBOE[tk]; if (!c) return null;
  const r = await fetch(`https://cdn.cboe.com/api/global/delayed_quotes/options/${c.arq}.json`);
  if (!r.ok) throw new Error('Cboe HTTP ' + r.status);
  const d = (await r.json()).data || {};
  const S0 = +d.current_price || +d.close; if (!(S0 > 0)) return null;
  const agora = Date.now(), opts = [];
  for (const o of d.options || []) {
    const m = c.re.exec(o.option || ''); if (!m) continue;
    const T = (Date.UTC(2000 + +m[1], +m[2] - 1, +m[3], 21) - agora) / (365 * 864e5), K = +m[5] / 1000, oi = +o.open_interest, iv = +o.iv;
    if (!(T > 0) || T > 75 / 365 || !(oi > 0) || !(iv > 0) || Math.abs(K / S0 - 1) > 0.15) continue;
    opts.push({ K, T, call: m[4] === 'C', oi, mult: 100, iv });
  }
  if (opts.length < 6) return null;
  const n = niveis(opts, S0, 0.04, false, null); if (!n) return null;
  const k0 = c.razao || 1, passo = c.passo || 0.25;
  // escala do servidor (futuro x subjacente no mesmo minuto) e melhor que o preco de agora / S0 da Cboe (15 min atrasado)
  const e = escala > 0 && Math.abs(escala / k0 - 1) < 0.05 ? escala : precoFut > 0 && Math.abs(precoFut / (S0 * k0) - 1) < 0.05 ? precoFut / S0 : 1, x = (v) => (isFinite(v) ? Math.round(v * e / passo) * passo : v);
  return {
    ...n, flip: x(n.flip), emMin: x(n.emMin), emMax: x(n.emMax), pw1: x(n.pw1), cw1: x(n.cw1), block: x(n.block), sig1: x(n.sig1), spotRef: x(n.spotRef),
    strikes: n.strikes.map((k) => ({ ...k, k: x(k.k) })), perfil: n.perfil.map((p) => ({ ...p, s: x(p.s) })),
    indice: { flip: n.flip, pw1: n.pw1, cw1: n.cw1, block: n.block, spot: S0 }, escala: e, geradoEm: new Date().toISOString(),
    unidade: e !== 1 ? `pontos do ${tk} (futuro)` : `pontos do ${c.nome} (sem cotação do ${tk})`,
    fonte: `Opções do ${c.nome} (Cboe, ${opts.length} séries, atraso de 15 min, calculado no navegador)` + (e !== 1 ? `, convertidas para o ${tk} pela razão ${e.toFixed(5)}` : ''),
  };
}

// ES e NQ no servidor (GitHub/Vercel), onde a Cboe nao responde: cadeia da Nasdaq (SPY para o ES, NDX para o NQ),
// IV pelo preco medio de cada opcao; niveis convertidos para o futuro pela razao futuro/subjacente (Yahoo)
// contrato atual (o que vence primeiro, como no BlackArrow): o "NQ=F" do Yahoo passa para o proximo uns dias antes do vencimento
function terceiraSexta(ano, mes) { const d1 = new Date(Date.UTC(ano, mes, 1)).getUTCDay(); return Date.UTC(ano, mes, 1 + ((5 - d1 + 7) % 7) + 14, 13, 30); }
export function contratoAtual(raiz, agora = Date.now()) {
  if (raiz === 'MCL' || raiz === 'MGC') return raiz + '=F'; // petroleo (mensal) e ouro (bimestral): o continuo do Yahoo
  const d = new Date(agora), suf = raiz === 'MYM' ? '.CBT' : '.CME';
  for (let k = 0; k < 8; k++) {
    const m0 = d.getUTCMonth() + k, ano = d.getUTCFullYear() + Math.floor(m0 / 12), mes = m0 % 12;
    if (mes % 3 === 2 && terceiraSexta(ano, mes) > agora) return raiz + 'HMUZ'[(mes - 2) / 3] + String(ano).slice(2) + suf;
  }
  return raiz + '=F';
}
const US_NASDAQ = {
  ES: { sym: 'SPY', classe: 'etf', fut: 'ES=F', nome: 'SPY (S&P 500)' }, NQ: { sym: 'NDX', classe: 'index', fut: 'NQ=F', nome: 'Nasdaq 100 (NDX)' },
  MNQ: { sym: 'NDX', classe: 'index', fut: 'MNQ=F', nome: 'Nasdaq 100 (NDX)' },
  MYM: { sym: 'DIA', classe: 'etf', fut: 'MYM=F', nome: 'DIA (Dow Jones)', passo: 1 },
  QQQ: { sym: 'QQQ', classe: 'etf', fut: null, nome: 'QQQ (Nasdaq 100)', passo: 0.01 },
  EWZ: { sym: 'EWZ', classe: 'etf', fut: null, nome: 'EWZ (Brasil)', passo: 0.01 },
  // micro petroleo e micro ouro: opcoes dos ETFs (USO e GLD) convertidas para o futuro pela razao no mesmo minuto
  MCL: { sym: 'USO', classe: 'etf', fut: 'MCL=F', nome: 'USO (petróleo WTI)', passo: 0.01 },
  MGC: { sym: 'GLD', classe: 'etf', fut: 'MGC=F', nome: 'GLD (ouro)', passo: 0.1 },
};
const MES_US = { Jan: 0, Feb: 1, Mar: 2, Apr: 3, May: 4, Jun: 5, Jul: 6, Aug: 7, Sep: 8, Oct: 9, Nov: 10, Dec: 11 };
export async function gexUsNasdaq(tk) {
  const c = US_NASDAQ[tk], hoje = new Date(), ate = new Date(Date.now() + 75 * 864e5);
  const j = JSON.parse(await getText(`https://api.nasdaq.com/api/quote/${c.sym}/option-chain?assetclass=${c.classe}&limit=10000&money=all&fromdate=${iso(hoje)}&todate=${iso(ate)}`, 60000));
  const d = j.data || {}, S0 = parseFloat(String(d.lastTrade || '').replace(/[^0-9.]/g, '').replace(/^\./, '')); if (!(S0 > 0)) return null;
  const n = (v) => { const x = parseFloat(String(v || '').replace(/,/g, '')); return isFinite(x) ? x : NaN; };
  const agora = Date.now(), opts = []; let ano = hoje.getUTCFullYear();
  for (const r of (d.table && d.table.rows) || []) {
    if (r.expirygroup) { const y = /(\d{4})/.exec(r.expirygroup); if (y) ano = +y[1]; continue; }
    const m = /^([A-Z][a-z]{2}) (\d{1,2})$/.exec(r.expiryDate || ''); if (!m) continue;
    const T = (Date.UTC(ano, MES_US[m[1]], +m[2], 21) - agora) / (365 * 864e5), K = n(r.strike);
    if (!(T > 0) || !(K > 0) || Math.abs(K / S0 - 1) > 0.15) continue;
    for (const [call, p] of [[true, 'c_'], [false, 'p_']]) {
      const oi = n(r[p + 'Openinterest']), bid = n(r[p + 'Bid']), ask = n(r[p + 'Ask']), last = n(r[p + 'Last']);
      if (!(oi > 0)) continue;
      opts.push({ K, T, call, oi, mult: 100, iv: impliedVol(bid > 0 && ask > 0 ? (bid + ask) / 2 : last, S0, K, T, 0.04, call, false) });
    }
  }
  preencherIv(opts);
  const nv = niveis(opts, S0, 0.04, false, null); if (!nv) return null;
  let fut = NaN;
  if (c.fut) try { const y = JSON.parse(await getText(`https://query1.finance.yahoo.com/v8/finance/chart/${encodeURIComponent(contratoAtual(c.fut.replace('=F', '')))}?interval=1d&range=1d`, 15000)); fut = y.chart.result[0].meta.regularMarketPrice; } catch (e) { /* sem futuro: fica no indice */ }
  // razao no MESMO minuto (futuro x subjacente no Yahoo): o S0 da Nasdaq pode estar parado (pre-mercado/atraso) e deslocava os strikes
  let e = fut > 0 ? fut / S0 : 1;
  if (c.fut) try {
    const ler = async (s) => { const y = JSON.parse(await getText(`https://query1.finance.yahoo.com/v8/finance/chart/${encodeURIComponent(s)}?interval=1m&range=5d`, 15000)).chart.result[0], cl = y.indicators.quote[0].close, m = new Map(); (y.timestamp || []).forEach((t, i) => { if (cl[i] > 0) m.set(t - (t % 60), cl[i]); }); return m; };
    const [F, U] = await Promise.all([ler(contratoAtual(c.fut.replace('=F', ''))), ler(c.sym === 'NDX' ? '^NDX' : c.sym)]);
    const ts = [...U.keys()].filter((t) => F.has(t)).sort((a, b) => b - a).slice(0, 15);
    if (ts.length >= 3) { const rs = ts.map((t) => F.get(t) / U.get(t)).sort((a, b) => a - b); e = rs[Math.floor(rs.length / 2)]; }
  } catch (err) { /* fica a razao pelo preco de agora */ }
  const passo = c.passo || 0.25, x = (v) => (isFinite(v) ? Math.round(v * e / passo) * passo : v);
  return {
    ...nv, flip: x(nv.flip), emMin: x(nv.emMin), emMax: x(nv.emMax), pw1: x(nv.pw1), cw1: x(nv.cw1), block: x(nv.block), sig1: x(nv.sig1), spotRef: x(nv.spotRef),
    strikes: nv.strikes.map((k) => ({ ...k, k: x(k.k) })), perfil: nv.perfil.map((p) => ({ ...p, s: x(p.s) })),
    escala: e, futRef: fut, geradoEm: new Date().toISOString(),
    unidade: fut > 0 ? `pontos do ${tk} (futuro)` : `pontos do ${c.nome}`,
    fonte: `Opções do ${c.nome} (Nasdaq, ${opts.length} séries)` + (fut > 0 ? `, convertidas para o ${tk} pela razão ${e.toFixed(4)}` : ''),
  };
}

const MES_EN = { JAN: 0, FEB: 1, MAR: 2, APR: 3, MAY: 4, JUN: 5, JUL: 6, AUG: 7, SEP: 8, OCT: 9, NOV: 10, DEC: 11 };
export async function gexBitcoin(posicoes, refPric, log = () => {}) {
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
