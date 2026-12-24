// versao: 22
// BIG TRADES (WIN e WDO) — bolha em cada ORDEM GRANDE a mercado, no preco e no minuto em que ela entrou.
// Ordem = negocios do mesmo lado somados em ate 100 ms (uma ordem grande sai em varios negocios pequenos no
// mesmo instante). Ciano = comprador agrediu, magenta = vendedor agrediu. Dentro da bolha: os contratos.
// Os dados vem de custom/bigtrades.json, que o "Atualizar WIN e WDO" (win-sync) gera com os negocios da B3
// (atraso de ~15 min; lado do agressor estimado pela regra do tick; leilao de abertura fica de fora).
//
// MODO AUTOMATICO (aprende com o grafico): para cada pregao, olha as ultimas N sessoes do proprio ativo e acha
// o tamanho que separa os X% maiores (padrao 0,1% = percentil 99,9). Esse e o "big player" do momento: sobe em
// dia de muito volume e cai em dia fraco. So usa sessoes ANTERIORES (nada do futuro). Sem sessao anterior,
// usa o minimo manual do ativo.
// Estudo (nov/2026, B3): WIN ~900 mil ordens/dia, p99,9 ~650 a 1000 contratos; WDO ~150 mil/dia, p99,9 ~1100.
// Em gamma negativo o WIN teve corte maior (~940) que em gamma positivo (~740), mais por volume que por regime.
//
// PADRAO: bolhas so das MAIORES ordens, ~15 a 20 por dia em cada ativo (WIN: as 0,002% maiores, ~3.000 a 4.000
// contratos; WDO: as 0,2% maiores, ~900 contratos), 1 por vela, sem setas e sem filtros.
// LEITURA "NIVEIS GEX + FLUXO" (opcional): quando o preco TOCA um nivel GEX do dia (Call Wall,
// Put Wall, Flip, maior strike) vindo de longe (3x o range normal de 1 min), o indicador olha o fluxo nessa vela:
//  - SEM ordem grande empurrando o nivel -> seta de REJEICAO (COMPRA no nivel vindo de cima, VENDE vindo de baixo)
//  - COM ordem grande empurrando (agressor tentando romper) -> quadrado cinza "ROMPE?" (nao operar contra)
// Pesquisa com 20 pregoes da B3 (30/10 a 30/11), alvo 2x e stop 1x o range normal de 1 min, 60 min no maximo:
//  WDO em gamma positivo: toque nos niveis rejeitou 75% (n=24); SEM ordem grande 87% (n=15), COM 56% (n=9).
//  WIN (quase todo o periodo em gamma negativo): 43% (n=23), positivo com alvo 2:1, mas fraco; no WIN a ordem
//  grande NAO separou rejeicao de rompimento (43% com ou sem), por isso o "ROMPE?" fica so no WDO por padrao.
//  Ordem grande "sem recompensa" sozinha, fora dos niveis: SEM vantagem nos dias de teste (por isso saiu do padrao).
// Amostra pequena: e leitura de contexto, nao garantia.
// LEITURA "SEM RECOMPENSA": so fica a ordem grande em que o preco NAO deslocou a favor de quem agrediu:
// nas N velas seguintes o preco nao passou mais que a folga alem do preco da ordem e a vela N fechou de volta
// (vendedor batendo no fundo e o preco nao cai = absorvido/preso; comprador batendo no topo e o preco nao sobe).
// A bolha aparece depois que as N velas fecham.
// PRESOS NO PAVIO (bolha com anel amarelo): quem agrediu no pavio e ficou preso. Pavio de baixo = vendedores
// que venderam a mercado no fundo da vela e o preco voltou (bolha magenta); pavio de cima = compradores que
// compraram o topo e o preco voltou (bolha ciano). A bolha fica no PRECO do pavio onde esse lado mais agrediu
// (o nivel de volume) e o tamanho e o volume agredido ali. O minimo tambem aprende sozinho: percentil do
// volume agredido nos pavios das sessoes anteriores. Opcional: esperar N velas sem o preco passar do pavio.
// Estudo (24 a 30/11): volume agredido no pavio por vela no WIN mediana ~3,5k, 90% ate ~15k, 97% ate ~25k;
// no WDO mediana ~600, 90% ate ~3k, 97% ate ~5,5k.
// PADRAO (v11): ABSORCAO NO TOPO/FUNDO - so a ordem grande que NAO moveu o preco, e so no extremo:
// comprador agredindo no TOPO das ultimas velas e o preco nao sobe; vendedor agredindo no FUNDO e o preco nao cai.
// Minimo manual: WIN 1.000 contratos, WDO 300 (estudo 24/11 a 01/12 no WIN: ~1 a 20 por dia).
const ATIVOS_PADRAO = { WIN: 1000, WDO: 600, BIT: 10, ES: 40, NQ: 20, MNQ: 60, MYM: 30, QQQ: 8000, MCL: 20, MGC: 10 };
// EUA (BlackArrow, ordens = cada leitura de 0,25 s da ponte RTD): percentis do automatico (antes caiam no do WIN, 99,998%,
// e o minimo do MNQ caia no do WIN, 1.000 contratos: quase nenhuma bolha no MNQ)
const PADRAO_EUA = { pct: { ES: 99.9, NQ: 99.9, MNQ: 99.9, MYM: 99.9, QQQ: 99.9, MCL: 99.9, MGC: 99.9 }, prPct: { ES: 99.5, NQ: 99.5, MNQ: 99.5, MYM: 99.5, QQQ: 99.5, MCL: 99.5, MGC: 99.5 } };
const EUA = new Set(['ES', 'NQ', 'MNQ', 'MYM', 'QQQ', 'MCL', 'MGC']);
// "tick de leitura": as folgas em ticks foram estudadas no WIN (~20 ticks por vela de 1 min). No MNQ a vela de 1 min tem
// ~60 a 100 ticks de 0,25: 4 ticks de folga = 1 ponto, nada. Nos EUA a folga vira uma fracao do range normal da vela
// (range mediano de 1 min / 20), nunca menor que o tick do ativo.
function tickLeitura(bars, A) {
  if (!EUA.has(A.nome)) return A.tick;
  const r = bars.slice(-600).map((b) => b.high - b.low).filter((x) => x > 0).sort((a, b) => a - b);
  if (r.length < 30) return A.tick;
  return Math.max(A.tick, Math.round(r[Math.floor(r.length / 2)] / 20 / A.tick) * A.tick);
}
const deAtivo = (p, base, nome) => p[base + nome] ?? (base === 'min' ? ATIVOS_PADRAO[nome] : PADRAO_EUA[base] && PADRAO_EUA[base][nome]) ?? p[base + 'WIN']; // parametro do ativo
let DADOS = null;
let _fpVer = null, _ativos = null;
async function carregar() {
  try {
    const r = await fetch(new URL('bigtrades.json', import.meta.url).href + '?t=' + Date.now(), { cache: 'no-store' });
    let D = r.ok ? await r.json() : null;
    // ES, NQ, MYM e QQQ ao vivo (BlackArrow -> profit-ponte -> mt5-sync): custom/bigtrades-vivo.json
    try {
      const rv = await fetch(new URL('bigtrades-vivo.json', import.meta.url).href + '?t=' + Date.now(), { cache: 'no-store' });
      if (rv.ok) { const V = await rv.json(); D = D || { ativos: {} }; D.ativos = { ...(D.ativos || {}) }; for (const [k, x] of Object.entries(V.ativos || {})) if (!D.ativos[k]) D.ativos[k] = x; }
    } catch (e) { /* sem os EUA */ }
    if (D) { DADOS = D; _cache.clear(); _ativos = null; }
  } catch (e) { /* sem dados (ou rodando no servidor) */ }
}
const _cache = new Map();
await carregar();
if (typeof window !== 'undefined') setInterval(carregar, 15000); // EUA ao vivo: a cada 15 s

const pct = (lista, p) => lista.length ? lista[Math.min(lista.length - 1, Math.floor(lista.length * p))] : 0;
const fmt = (q) => q >= 10000 ? Math.round(q / 1000) + 'k' : q >= 1000 ? (q / 1000).toFixed(1).replace('.0', '') + 'k' : String(q);
// hora de Nova York (horario de verao: 2o domingo de marco ate o 1o domingo de novembro)
function horaNY(t) {
  const ms = t * 1000, ano = new Date(ms).getUTCFullYear(), dom = (mes, k) => { const d = new Date(Date.UTC(ano, mes, 1)); return Date.UTC(ano, mes, 1 + (7 - d.getUTCDay()) % 7 + 7 * (k - 1)); };
  const off = ms >= dom(2, 2) + 7 * 3600e3 && ms < dom(10, 1) + 6 * 3600e3 ? -4 : -5, d = new Date(ms + off * 3600e3);
  return d.getUTCHours() + d.getUTCMinutes() / 60;
}
const diaDe = (t) => new Date((t - 10800) * 1000).toISOString().slice(0, 10); // dia em Brasilia

// dias antigos (replay): o terminal carrega custom/fp/<ATIVO>-<dia>.json quando o grafico chega naquele dia
function ativos() {
  const F = globalThis.QT_FP, v = F ? F.versao : null;
  if (_ativos && v === _fpVer) return _ativos;
  _fpVer = v; _cache.clear();
  _ativos = {};
  for (const [nome, A] of Object.entries((DADOS && DADOS.ativos) || {})) {
    const extra = (F && F.ativos[nome]) || {};
    const dias = {};
    for (const [d, x] of Object.entries(extra)) if (x.lista) dias[d] = { total: x.total, lista: x.lista, delta: x.delta, pavios: x.pavios };
    _ativos[nome] = { ...A, dias: { ...dias, ...A.dias } };
  }
  return _ativos;
}
function pedir(bars) {
  if (typeof window === 'undefined' || !bars.length || !DADOS) return;
  // qual ativo: o de preco mais parecido com o deste grafico (WIN ~180 mil, BIT ~330 mil, WDO ~5,5 mil)
  const c = bars[bars.length - 1].close; let A = null, md = Infinity;
  for (const X of Object.values(ativos())) { const ds = Object.keys(X.dias).sort(); const L = ds.length ? X.dias[ds[ds.length - 1]].lista : null; if (!L || !L.length) continue; const dd = Math.abs(Math.log(c / L[L.length - 1][1])); if (dd < md) { md = dd; A = X; } }
  if (!A || md > 0.3) return; const nome = A.nome;
  const ped = globalThis.QT_FP_PEDIR || (globalThis.QT_FP_PEDIR = new Set()), vistos = new Set();
  for (let i = bars.length - 1; i >= 0 && vistos.size < 6; i--) { // o dia do grafico e os anteriores (para o automatico aprender)
    const d = diaDe(bars[i].time); if (vistos.has(d)) continue; vistos.add(d);
    if (!A.dias[d]) ped.add(nome + '|' + d);
  }
}
// qual ativo tem os mesmos precos deste grafico (evita desenhar WIN em cima de outro grafico)
function escolher(bars) {
  if (!DADOS || !bars.length) return null;
  pedir(bars);
  let melhor = null, nota = 0;
  for (const [nome, A] of Object.entries(ativos())) {
    let ok = 0, tot = 0;
    const doGrafico = [...new Set(bars.slice(-1500).map((b) => diaDe(b.time)))].filter((d) => A.dias[d]);
    for (const d of (doGrafico.length ? doGrafico : Object.keys(A.dias || {}).sort()).slice(-2)) {
      const L = A.dias[d].lista;
      for (let i = 0; i < L.length && tot < 300; i += Math.max(1, Math.floor(L.length / 150))) {
        const b = barra(bars, L[i][0]); if (b < 0) continue;
        tot++; if (L[i][1] >= bars[b].low - 20 * A.tick && L[i][1] <= bars[b].high + 20 * A.tick) ok++;
      }
    }
    // NQ e MNQ tem o MESMO preco: empate fica com o escolhido em "Ativo dos EUA" (padrao MNQ)
    const pref = escolher.pref || 'MNQ', empate = melhor && Math.abs(ok / tot - nota) < 0.03 && ((melhor.nome === 'NQ' && nome === 'MNQ') || (melhor.nome === 'MNQ' && nome === 'NQ'));
    if (tot >= 5 && (empate ? nome === pref : ok / tot > nota)) { nota = Math.max(nota, ok / tot); melhor = { nome, ...A }; }
  }
  return nota >= 0.6 ? melhor : null;
}
function barra(bars, t) { // indice da vela que contem o instante t
  if (t < bars[0].time) return -1;
  let lo = 0, hi = bars.length - 1;
  while (lo < hi) { const m = (lo + hi + 1) >> 1; if (bars[m].time <= t) lo = m; else hi = m - 1; }
  const passo = bars.length > 1 ? Math.min(...[1, 2, 3].filter((k) => k < bars.length).map((k) => bars[k].time - bars[k - 1].time)) : 60;
  return lo === bars.length - 1 && t >= bars[lo].time + Math.max(passo, 86400) ? -1 : lo;
}
// corte aprendido para o dia d: os X% maiores das N sessoes anteriores
function corteAuto(A, d, p, manual) {
  const chave = `${A.nome}|${d}|${p.percentil}|${p.sessoes}`;
  if (_cache.has(chave)) return _cache.get(chave);
  const ant = Object.keys(A.dias).filter((x) => x < d).sort().slice(-p.sessoes);
  let c = manual;
  if (ant.length) {
    let total = 0; const qs = [];
    for (const x of ant) { total += A.dias[x].total; for (const o of A.dias[x].lista) qs.push(o[2]); }
    qs.sort((a, b) => b - a);
    const k = Math.floor(total * (1 - p.percentil / 100));
    c = k < qs.length ? qs[k] : A.piso; // abaixo do piso guardado, fica o piso
  }
  _cache.set(chave, c);
  return c;
}
function flipDoDia(A, d) {
  let k0 = '';
  for (const k of Object.keys(A.gexHist || {})) if (k < d && k > k0 && A.gexHist[k].flip) k0 = k;
  return k0 ? A.gexHist[k0].flip : null;
}

// volume minimo no pavio aprendido para o dia d: percentil do volume agredido nos pavios das N sessoes anteriores
function pavioAuto(A, d, p, manual) {
  const chave = `P|${A.nome}|${d}|${p.pPercentil}|${p.sessoes}`;
  if (_cache.has(chave)) return _cache.get(chave);
  const ant = Object.keys(A.dias).filter((x) => x < d && A.dias[x].pavios?.length).sort().slice(-p.sessoes);
  const v = [];
  for (const x of ant) for (const r of A.dias[x].pavios) { if (r[1] > 0) v.push(r[1]); if (r[4] > 0) v.push(r[4]); }
  v.sort((a, b) => a - b);
  const c = v.length ? pct(v, p.pPercentil / 100) : manual;
  _cache.set(chave, c);
  return c;
}
// quem agrediu no pavio e o preco voltou: bolha no nivel do pavio com mais agressao desse lado
function presos(bars, A, p, dmin, itens) {
  const n = bars.length, manual = deAtivo(p, 'p', A.nome), auto = String(p.pModo).startsWith('Auto');
  const K = p.pConfirmar, pav = p.pPavio * A.tick;
  for (const d of Object.keys(A.dias).sort()) {
    const L = A.dias[d].pavios; if (!L || !L.length) continue;
    const lim = Math.max(1, auto ? pavioAuto(A, d, p, manual) : manual);
    const flip = p.pRegime === 'Todos' ? null : flipDoDia(A, d);
    for (const [t, uB, uS, uP, dS, dB, dP] of L) {
      const i = barra(bars, t); if (i < 0 || bars[i].time !== t) continue; // so no grafico de 1 minuto
      dmin[i] = lim;
      const b = bars[i];
      if (flip && (p.pRegime.startsWith('So long') ? b.close < flip : b.close >= flip)) continue;
      for (const [s, q, outro, preco] of [[1, uB, uS, uP], [-1, dS, dB, dP]]) {
        if (q < lim || q * 100 < p.pDomina * (q + outro)) continue;
        const tamPavio = s > 0 ? b.high - Math.max(b.open, b.close) : Math.min(b.open, b.close) - b.low;
        if (tamPavio < pav - 1e-9) continue;
        if (K > 0) { // o preco nao pode voltar alem do pavio nas K velas seguintes
          if (i + K >= n) continue;
          let ok = true;
          for (let j = i + 1; j <= i + K; j++) if (s > 0 ? bars[j].high > b.high : bars[j].low < b.low) { ok = false; break; }
          if (!ok) continue;
        }
        itens.push({ time: b.time, p: preco, lado: s, preso: true,
          r: Math.min(1, 0.15 + 0.6 * Math.sqrt(Math.max(0, q / lim - 1) / 3)),
          txt: p.texto === 'Sim' ? fmt(q) : '' });
      }
    }
  }
}

// toque nos niveis GEX do dia + fluxo de ordens grandes na vela do toque
function niveisGex(bars, A, p, markers, itens) {
  const n = bars.length; if (n < 30) return;
  const dias = new Map();
  for (let i = 0; i < n; i++) { const d = diaDe(bars[i].time); (dias.get(d) || dias.set(d, []).get(d)).push(i); }
  const lista = [...dias.keys()].sort();
  const manual = deAtivo(p, 'min', A.nome);
  for (let k = 1; k < lista.length; k++) {
    const d = lista[k], I = dias.get(d), Ip = dias.get(lista[k - 1]);
    const rg = Ip.map((i) => bars[i].high - bars[i].low).sort((a, b) => a - b), R = rg[Math.floor(rg.length / 2)];
    if (!(R > 0)) continue;
    let k0 = ''; for (const x of Object.keys(A.gexHist || {})) if (x < d && x > k0) k0 = x;
    if (!k0) continue;
    const g = A.gexHist[k0];
    if (p.gRegime !== 'Todos' && (p.gRegime.includes('positivo') ? g.regime !== 'AMO' : g.regime !== 'AMP')) continue;
    const niveis = [['CW', g.cw1], ['PW', g.pw1]];
    if (!p.gNiveis.startsWith('So')) niveis.push(['FLIP', g.flip], ['STRIKE', g.block]);
    // ordens grandes do dia (p99,9 aprendido) por vela
    const O = A.dias[d]; const porBar = new Map();
    if (O) {
      const thr = Math.max(1, corteAuto(A, d, { percentil: 99.9, sessoes: p.sessoes }, manual));
      for (const [t, preco, q, lado] of O.lista) { if (q < thr) continue; const b = barra(bars, t); if (b >= 0) (porBar.get(b) || porBar.set(b, []).get(b)).push([preco, q, lado]); }
    }
    const usados = new Set();
    for (const [nome, L] of niveis) {
      if (!(L > 0) || usados.has(L)) continue; usados.add(L);
      const nomes = niveis.filter((x) => x[1] === L).map((x) => x[0]).join('/');
      let longe = Math.abs(bars[I[0]].open - L) >= p.gLonge * R, toques = 0;
      for (let j = 1; j < I.length && toques < p.gToques; j++) {
        const i = I[j], b = bars[i];
        if (!longe) { if (Math.abs(b.close - L) >= p.gLonge * R) longe = true; continue; }
        if (!(b.low <= L && b.high >= L)) continue;
        toques++; longe = false;
        const dir = bars[i - 1].close > L ? 1 : -1; // rejeicao = voltar para o lado de onde veio
        const usaRompe = p.gRompe === 'WIN e WDO' || (p.gRompe.startsWith('So no WDO') && A.nome === 'WDO');
        const empurra = usaRompe ? (porBar.get(i) || []).filter((o) => o[2] === -dir) : [];
        if (empurra.length) {
          markers.push({ time: b.time, position: dir > 0 ? 'belowBar' : 'aboveBar', shape: 'square', color: '#90a4ae', text: `ROMPE? ${nomes}` });
          const maior = empurra.sort((x, y) => y[1] - x[1])[0];
          itens.push({ time: b.time, p: maior[0], lado: maior[2], r: 0.5, txt: p.texto === 'Sim' ? fmt(maior[1]) : '' });
        } else {
          markers.push({ time: b.time, position: dir > 0 ? 'belowBar' : 'aboveBar', shape: dir > 0 ? 'arrowUp' : 'arrowDown', color: dir > 0 ? '#00e5ff' : '#ff40ff', text: `${dir > 0 ? 'COMPRA' : 'VENDE'} ${nomes}`, size: 2 });
        }
      }
    }
  }
}

export default {
  name: 'Big Trades WIN WDO (ordens grandes)',
  overlay: true,
  noAutoscale: true,
  inputs: [
    { key: 'modo', label: 'Tamanho minimo', type: 'select', default: 'Manual', options: ['Automatico (aprende com o grafico)', 'Manual'] },
    { key: 'pctWIN', label: 'Automatico WIN: mostrar as maiores X% (maior = menos bolhas)', type: 'float', default: 99.998, min: 95, max: 99.9999, step: 0.001 },
    { key: 'pctWDO', label: 'Automatico WDO: mostrar as maiores X% (maior = menos bolhas)', type: 'float', default: 99.8, min: 95, max: 99.9999, step: 0.001 },
    { key: 'pctBIT', label: 'Automatico BIT (bitcoin): mostrar as maiores X% (maior = menos bolhas)', type: 'float', default: 99.9, min: 90, max: 99.9999, step: 0.001 },
    { key: 'porvela', label: 'Bolhas grandes por vela (maximo, as maiores)', type: 'int', default: 2, min: 1, max: 10 },
    { key: 'sessoes', label: 'Automatico: aprender com as ultimas N sessoes', type: 'int', default: 3, min: 1, max: 20 },
    { key: 'minWIN', label: 'Manual: minimo de contratos no WIN', type: 'int', default: ATIVOS_PADRAO.WIN, min: 1 },
    { key: 'minWDO', label: 'Manual: minimo de contratos no WDO', type: 'int', default: ATIVOS_PADRAO.WDO, min: 1 },
    { key: 'minBIT', label: 'Manual: minimo de contratos no BIT (bitcoin)', type: 'int', default: ATIVOS_PADRAO.BIT, min: 1 },
    { key: 'minES', label: 'Manual: minimo de contratos no ES (BlackArrow)', type: 'int', default: ATIVOS_PADRAO.ES, min: 1 },
    { key: 'minNQ', label: 'Manual: minimo de contratos no NQ (BlackArrow)', type: 'int', default: ATIVOS_PADRAO.NQ, min: 1 },
    { key: 'minMNQ', label: 'Manual: minimo de contratos no MNQ (BlackArrow)', type: 'int', default: ATIVOS_PADRAO.MNQ, min: 1 },
    { key: 'pctMNQ', label: 'Automatico MNQ: mostrar as maiores X% (maior = menos bolhas)', type: 'float', default: PADRAO_EUA.pct.MNQ, min: 90, max: 99.9999, step: 0.01 },
    { key: 'diasEua', label: 'EUA: mostrar os ultimos N dias (menos = mais leve)', type: 'int', default: 1, min: 1, max: 6 },
    { key: 'tamEua', label: 'EUA: tamanho das bolhas (%)', type: 'int', default: 45, min: 20, max: 300 },
    { key: 'maxDiaEua2', label: 'EUA: no maximo N bolhas por dia (as maiores; 0 = sem limite)', type: 'int', default: 10, min: 0, max: 500 },
    { key: 'ativoEua', label: 'Grafico do Nasdaq: dados do', type: 'select', default: 'MNQ', options: ['MNQ', 'NQ'] },
    { key: 'minMYM', label: 'Manual: minimo de contratos no MYM (BlackArrow)', type: 'int', default: ATIVOS_PADRAO.MYM, min: 1 },
    { key: 'minMCL', label: 'Manual: minimo de contratos no MCL (BlackArrow)', type: 'int', default: ATIVOS_PADRAO.MCL, min: 1 },
    { key: 'minMGC', label: 'Manual: minimo de contratos no MGC (BlackArrow)', type: 'int', default: ATIVOS_PADRAO.MGC, min: 1 },
    { key: 'minQQQ', label: 'Manual: minimo de acoes no QQQ (BlackArrow)', type: 'int', default: ATIVOS_PADRAO.QQQ, min: 1 },
    { key: 'leitura', label: 'Leitura', type: 'select', default: 'Bolhas das ordens grandes', options: ['Automatico: preso no pavio/topo (nao passou do ultimo topo)', 'Bolhas das ordens grandes', 'So agressao sem recompensa (preco nao deslocou)', 'Niveis GEX + fluxo (setas)'] },
    { key: 'prPctWIN', label: 'Preso automatico WIN: maiores X% das ordens', type: 'float', default: 99.99, min: 95, max: 99.9999, step: 0.001 },
    { key: 'prPctWDO', label: 'Preso automatico WDO: maiores X% das ordens', type: 'float', default: 99.5, min: 90, max: 99.9999, step: 0.01 },
    { key: 'prPctBIT', label: 'Preso automatico BIT: maiores X% das ordens', type: 'float', default: 99.5, min: 90, max: 99.9999, step: 0.01 },
    { key: 'prPavio', label: 'Preso: ordem ate X ticks da maxima (comprador) / minima (vendedor) da vela', type: 'int', default: 3, min: 0, max: 50 },
    { key: 'prJanela', label: 'Preso: ultimo topo/fundo = N velas antes', type: 'int', default: 20, min: 3, max: 300 },
    { key: 'prPerto', label: 'Preso: ordem no maximo X ticks abaixo do ultimo topo (acima do fundo)', type: 'int', default: 2, min: 0, max: 100 },
    { key: 'prDesloc', label: 'Preso: o preco nao pode passar mais que X ticks do ultimo topo/fundo', type: 'int', default: 6, min: 0, max: 100 },
    { key: 'gRegime', label: 'Niveis GEX: regime', type: 'select', default: 'Todos', options: ['Todos', 'So gamma positivo (dia AMO)', 'So gamma negativo (dia AMP)'] },
    { key: 'gNiveis', label: 'Niveis GEX: quais', type: 'select', default: 'Call Wall, Put Wall, Flip e maior strike', options: ['Call Wall, Put Wall, Flip e maior strike', 'So Call Wall e Put Wall'] },
    { key: 'gLonge', label: 'Niveis GEX: vir de pelo menos N x o range normal de 1 min', type: 'float', default: 3, min: 0.5, max: 20, step: 0.5 },
    { key: 'gToques', label: 'Niveis GEX: toques marcados por nivel por dia', type: 'int', default: 3, min: 1, max: 10 },
    { key: 'gRompe', label: 'Niveis GEX: "ROMPE?" quando ordem grande empurra o nivel', type: 'select', default: 'So no WDO (onde ajudou)', options: ['So no WDO (onde ajudou)', 'WIN e WDO', 'Nao usar'] },
    { key: 'velas', label: 'Sem recompensa: velas seguintes para conferir', type: 'int', default: 3, min: 1, max: 30 },
    { key: 'folga', label: 'Sem recompensa: deslocamento maximo a favor (ticks)', type: 'int', default: 4, min: 0, max: 200 },
    { key: 'extremo', label: 'Sem recompensa: onde', type: 'select', default: 'So no topo (compradores) ou no fundo (vendedores)', options: ['So no topo (compradores) ou no fundo (vendedores)', 'Em qualquer preco'] },
    { key: 'janela', label: 'Topo/fundo local: N velas antes (+ as velas seguintes conferidas)', type: 'int', default: 5, min: 1, max: 200 },
    { key: 'tolTopo', label: 'Topo/fundo: tolerancia (ticks)', type: 'int', default: 2, min: 0, max: 50 },
    { key: 'contexto', label: 'Filtro testado (20 pregoes, alvo 3R)', type: 'select', default: 'Ligado: WIN depois das 10h a favor do dia; WDO >= 900 perto de nivel', options: ['Ligado: WIN depois das 10h a favor do dia; WDO >= 900 perto de nivel', 'Desligado'] },
    { key: 'maxDia', label: 'Filtro testado: no maximo N sinais por dia', type: 'int', default: 3, min: 1, max: 50 },
    { key: 'lado', label: 'Mostrar', type: 'select', default: 'Compradores e vendedores', options: ['Compradores e vendedores', 'So compradores', 'So vendedores'] },
    { key: 'regime', label: 'Regime de gamma (pelo Flip do dia)', type: 'select', default: 'Todos', options: ['Todos', 'So gamma positivo (acima do Flip)', 'So gamma negativo (abaixo do Flip)'] },
    { key: 'juntar', label: 'Juntar ordens do mesmo lado na mesma vela e preco', type: 'select', default: 'Sim', options: ['Sim', 'Nao'] },
    { key: 'opacidade', label: 'Opacidade (%)', type: 'int', default: 35, min: 5, max: 100 },
    { key: 'texto', label: 'Mostrar contratos na bolha', type: 'select', default: 'Sim', options: ['Sim', 'Nao'] },
    { key: 'cores', label: 'Cores', type: 'select', default: 'Ciano e magenta', options: ['Ciano e magenta', 'Verde e roxo', 'Azul e branco (estilo Bookmap)'] },
    { key: 'tamanho', label: 'Tamanho das bolhas (%)', type: 'int', default: 100, min: 30, max: 300 },
    { key: 'presos', label: 'Presos no pavio (bolha com anel)', type: 'select', default: 'Desligado', options: ['Mostrar', 'Desligado'] },
    { key: 'pRegime', label: 'Presos: regime', type: 'select', default: 'Todos', options: ['Todos', 'So long gamma (acima do Flip)', 'So short gamma (abaixo do Flip)'] },
    { key: 'pModo', label: 'Presos: volume minimo no pavio', type: 'select', default: 'Automatico (aprende com o grafico)', options: ['Automatico (aprende com o grafico)', 'Manual'] },
    { key: 'pPercentil', label: 'Presos automatico: percentil (95 = 5% maiores)', type: 'float', default: 95, min: 50, max: 99.9, step: 0.5 },
    { key: 'pWIN', label: 'Presos manual: minimo WIN (contratos no pavio)', type: 'int', default: 15000, min: 1 },
    { key: 'pWDO', label: 'Presos manual: minimo WDO (contratos no pavio)', type: 'int', default: 3000, min: 1 },
    { key: 'pBIT', label: 'Presos manual: minimo BIT (contratos no pavio)', type: 'int', default: 100, min: 1 },
    { key: 'pPavio', label: 'Presos: pavio minimo (ticks)', type: 'int', default: 3, min: 1, max: 100 },
    { key: 'pDomina', label: 'Presos: lado preso com pelo menos X% do volume do pavio', type: 'int', default: 55, min: 0, max: 100 },
    { key: 'pConfirmar', label: 'Presos: esperar N velas sem passar do pavio (0 = na hora)', type: 'int', default: 2, min: 0, max: 20 },
  ],
  outputs: [
    { key: 'corte', label: 'Big player a partir de (contratos)', kind: 'line', color: '#00000000' },
    { key: 'dmin', label: 'Preso a partir de (contratos no pavio)', kind: 'line', color: '#00000000' },
  ],
  calc(bars, p) {
    // o terminal chama a cada tick: com o mesmo numero de velas, os mesmos dados e os mesmos parametros, devolve o
    // calculo anterior (as bolhas so mudam quando chega vela nova ou ordens novas, a cada 15 s)
    const nB = bars.length, chave = nB + '|' + (nB ? bars[0].time + '|' + bars[nB - 1].time : '') + '|' + JSON.stringify(p);
    const M = globalThis.__btMemo;
    if (M && M.dados === DADOS && M.fp === (globalThis.QT_FP && globalThis.QT_FP.versao) && M.chave === chave) return M.r;
    const r = calcBT(bars, p);
    globalThis.__btMemo = { dados: DADOS, fp: globalThis.QT_FP && globalThis.QT_FP.versao, chave, r };
    return r;
  },
};
function calcBT(bars, p) {
  {
    const n = bars.length, corte = new Array(n).fill(NaN), itens = [];
    const dmin = new Array(n).fill(NaN);
    const vazio = { corte, dmin, bolhas: { itens } };
    escolher.pref = p.ativoEua === 'NQ' ? 'NQ' : 'MNQ';
    const A0 = escolher(bars);
    if (!A0) return vazio;
    let A = { ...A0, tick: tickLeitura(bars, A0) }; // nos EUA: folgas em fracao do range normal (ver tickLeitura)
    if (EUA.has(A.nome)) { // EUA: so os ultimos N dias (o resto fica de fora do calculo e do desenho) e bolhas menores
      // (o automatico continua aprendendo com as sessoes anteriores: elas so nao sao desenhadas)
      A = { ...A, mostrar: new Set([...new Set(bars.map((b) => diaDe(b.time)))].slice(-Math.max(1, p.diasEua ?? 1))) };
      p = { ...p, tamanho: p.tamEua ?? 45, opacidade: Math.min(p.opacidade, 30) };
    }
    const manual = deAtivo(p, 'min', A.nome);
    const auto = String(p.modo).startsWith('Auto');
    p = { ...p, percentil: deAtivo(p, 'pct', A.nome) };
    const t0 = bars[0].time, t1 = bars[n - 1].time + 86400;
    const markers = [];
    if (String(p.leitura).startsWith('Niveis')) {
      niveisGex(bars, A, p, markers, itens);
      if (p.presos === 'Mostrar') presos(bars, A, p, dmin, itens);
      return { corte, dmin, markers, bolhas: { itens, opacidade: p.opacidade / 100, escala: p.tamanho / 100, paleta: p.cores === 'Verde e roxo' ? 'verde' : String(p.cores).startsWith('Azul') ? 'bookmap' : 'ciano' } };
    }
    const preso = String(p.leitura).startsWith('Automatico'), grupos = new Map(), semRecompensa = String(p.leitura).startsWith('So');
    // filtro testado (dados da B3, 20 pregoes, stop no topo/fundo, alvo 3R): WIN so depois das 10h e a favor do dia
    // (compra com o preco acima da abertura, venda abaixo); WDO so ordens >= 900 perto de um nivel (maxima/minima de
    // ontem, abertura ou VWAP do dia, ate 3 ticks)
    const ctxOn = String(p.contexto || 'Ligado').startsWith('Ligado') && (semRecompensa || preso), ctx = ctxOn ? new Array(n) : null;
    if (ctxOn) {
      let d0 = null, pv = 0, vv = 0, ab = 0, hi = -Infinity, lo = Infinity, pH = NaN, pL = NaN;
      for (let i = 0; i < n; i++) {
        const B = bars[i], d = diaDe(B.time);
        if (d !== d0) { if (d0 !== null) { pH = hi; pL = lo; } d0 = d; pv = 0; vv = 0; ab = B.open; hi = -Infinity; lo = Infinity; }
        const v = B.volume > 0 ? B.volume : 1; pv += v * (B.high + B.low + B.close) / 3; vv += v; hi = Math.max(hi, B.high); lo = Math.min(lo, B.low);
        ctx[i] = { ab, pH, pL, vwap: pv / vv };
      }
    }
    const passaCtx = (b, preco, lado, q) => {
      if (!ctxOn) return true;
      const c = ctx[b], dir = -lado; // a operacao e contra o agressor absorvido
      if (A.nome === 'WDO') { const t = 3 * A.tick + 1e-9; return (preso || q >= 900) && [c.pH, c.pL, c.ab, c.vwap].some((x) => isFinite(x) && Math.abs(preco - x) <= t); }
      if (A.nome === 'WIN') return ((bars[b].time - 10800) % 86400) / 60 >= 600 && dir * (bars[b].close - c.ab) > 0;
      if (EUA.has(A.nome)) { const h = horaNY(bars[b].time); return h >= 9.5 && h < 16; } // EUA: so no pregao de NY (liquidez de verdade)
      return true;
    };
    for (const d of Object.keys(A.dias).sort()) {
      if (A.mostrar && !A.mostrar.has(d)) continue;
      const L = A.dias[d].lista; if (!L.length || L[L.length - 1][0] < t0 || L[0][0] > t1) continue;
      const c = Math.max(1, preso ? corteAuto(A, d, { ...p, percentil: deAtivo(p, 'prPct', A.nome) }, manual) : auto ? corteAuto(A, d, p, manual) : manual);
      const flip = p.regime === 'Todos' ? null : flipDoDia(A, d);
      for (const [t, preco, q, lado] of L) {
        if (q < c) continue;
        if (p.lado === 'So compradores' && lado < 0) continue;
        if (p.lado === 'So vendedores' && lado > 0) continue;
        if (flip && (p.regime.includes('positivo') ? preco < flip : preco >= flip)) continue;
        const b = barra(bars, t); if (b < 0) continue;
        corte[b] = c;
        if (preso) { // preso no pavio/topo: comprador no topo da vela, perto/acima do ultimo topo, e o preco nao passou dele
          const K = p.velas; if (b + K >= n) continue;
          const tk = A.tick + 1e-9, B0 = bars[b];
          if (lado > 0 ? preco < B0.high - p.prPavio * tk : preco > B0.low + p.prPavio * tk) continue;
          let ref = lado > 0 ? -Infinity : Infinity;
          for (let j = Math.max(0, b - p.prJanela); j < b; j++) ref = lado > 0 ? Math.max(ref, bars[j].high) : Math.min(ref, bars[j].low);
          if (!isFinite(ref)) continue;
          if (lado > 0 ? preco < ref - p.prPerto * tk : preco > ref + p.prPerto * tk) continue;
          const lim = lado > 0 ? Math.max(ref, preco) + p.prDesloc * tk : Math.min(ref, preco) - p.prDesloc * tk;
          let passou = false;
          for (let j = b + 1; j <= b + K; j++) if (lado > 0 ? bars[j].high > lim : bars[j].low < lim) { passou = true; break; }
          if (passou || lado * (bars[b + K].close - preco) > 0) continue;
        } else if (semRecompensa) { // o preco nao pode ter andado a favor do agressor

          const K = p.velas; if (b + K >= n) continue;
          if (String(p.extremo || 'So').startsWith('So')) { // comprador no topo / vendedor no fundo LOCAL: N velas antes e as K seguintes
            // (no repique de uma queda o topo fica abaixo das maximas de antes: por isso a janela curta + as velas de depois)
            let hi = -Infinity, lo = Infinity;
            for (let j = Math.max(0, b - (p.janela ?? 5)); j <= b + K; j++) { hi = Math.max(hi, bars[j].high); lo = Math.min(lo, bars[j].low); }
            const tol = (p.tolTopo ?? 2) * A.tick + 1e-9;
            if (lado > 0 ? preco < hi - tol : preco > lo + tol) continue;
          }
          let ext = lado > 0 ? -Infinity : Infinity;
          for (let j = b; j <= b + K; j++) ext = lado > 0 ? Math.max(ext, bars[j].high) : Math.min(ext, bars[j].low);
          if (lado * (ext - preco) > p.folga * A.tick + 1e-9) continue;
          if (lado * (bars[b + K].close - preco) > 0) continue;
        }
        if (!passaCtx(b, preco, lado, q)) continue;
        const k = p.juntar === 'Sim' ? `${b}|${preco}|${lado}` : `${b}|${preco}|${lado}|${t}`;
        const g = grupos.get(k);
        if (g) g.q += q; else grupos.set(k, { b, preco, lado, q, c });
      }
    }
    if (p.presos === 'Mostrar') presos(bars, A, p, dmin, itens);
    // aviso: o grafico ja tem velas de hoje mas os negocios da B3 nao chegaram (ou pararam) -> sem bolhas nao quer dizer "sem ordem grande"
    const ult = bars[n - 1], dU = diaDe(ult.time), LU = A.dias[dU] && A.dias[dU].lista, hU = ((ult.time - 10800) % 86400) / 60;
    const tUlt = LU && LU.length ? LU[LU.length - 1][0] : 0;
    if (typeof window !== 'undefined' && !EUA.has(A.nome) && hU >= 9 * 60 + 40 && hU <= 18 * 60 + 30 && ult.time - tUlt > 45 * 60) {
      markers.push({ time: ult.time, position: 'aboveBar', shape: 'square', color: '#ffb300', text: tUlt ? `Big Trades: negocios da B3 parados desde ${new Date((tUlt - 10800) * 1000).toISOString().slice(11, 16)}` : `Big Trades: ainda sem os negocios de hoje da B3 (${A.nome})` });
    }
    for (let i = 1; i < n; i++) { if (isNaN(corte[i])) corte[i] = corte[i - 1]; if (isNaN(dmin[i])) dmin[i] = dmin[i - 1]; }
    // so as maiores de cada vela
    const porVela = new Map();
    for (const g of grupos.values()) (porVela.get(g.b) || porVela.set(g.b, []).get(g.b)).push(g);
    const escolhidos = [];
    for (const L of porVela.values()) escolhidos.push(...L.sort((x, y) => y.q - x.q).slice(0, p.porvela));
    if (EUA.has(A.nome) && p.maxDiaEua2 > 0) { // EUA: so as N maiores de cada dia (milhares de bolhas travam o grafico)
      const porDia = {};
      for (const g of escolhidos) (porDia[diaDe(bars[g.b].time)] ||= []).push(g);
      escolhidos.length = 0;
      for (const L of Object.values(porDia)) escolhidos.push(...L.sort((x, y) => y.q / y.c - x.q / x.c).slice(0, p.maxDiaEua2));
    }
    if (ctxOn) { // so os N primeiros sinais de cada dia
      escolhidos.sort((x, y) => x.b - y.b); const porDia = {}, fica = [];
      for (const g of escolhidos) { const d = diaDe(bars[g.b].time); if ((porDia[d] = (porDia[d] || 0) + 1) <= p.maxDia) fica.push(g); }
      escolhidos.length = 0; escolhidos.push(...fica);
    }
    for (const g of escolhidos) {
      itens.push({
        time: bars[g.b].time, p: g.preco, lado: g.lado,
        r: Math.min(1, 0.15 + 0.85 * Math.log(Math.max(1, g.q / g.c)) / Math.log(20)), // proporcional: 1x o minimo = pequena, 20x = maxima
        txt: p.texto === 'Sim' ? fmt(g.q) : '',
      });
    }
    return { corte, dmin, markers, bolhas: { itens, opacidade: p.opacidade / 100, escala: p.tamanho / 100, paleta: p.cores === 'Verde e roxo' ? 'verde' : String(p.cores).startsWith('Azul') ? 'bookmap' : 'ciano' } };
  }
}
