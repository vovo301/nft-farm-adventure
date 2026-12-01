// versao: 2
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
// AGRESSOR FORA DE POSICAO (caixa laranja com o delta): vela de 1 minuto com saldo de agressao (delta) extremo
// na PONTA do movimento, ou seja, comprador agredindo forte na maxima das ultimas N velas (comprando topo) ou
// vendedor agredindo forte na minima (vendendo fundo). Em long gamma (acima do Flip) os dealers vendem a alta e
// compram a baixa, entao esse agressor costuma ficar preso. "Delta extremo" tambem aprende sozinho: e o
// percentil escolhido do |delta| por minuto das sessoes anteriores.
// Estudo (16 a 27/11): delta por minuto no WIN mediana ~3,5k, 90% ate ~12,5k, 97% ate ~20k, 99% ate ~25k,
// maiores 31k a 48k. No WDO: mediana ~1k, 97% ate ~6k, 99% ate ~8k.
const ATIVOS_PADRAO = { WIN: 1000, WDO: 1000 };
let DADOS = null;
async function carregar() {
  try {
    const r = await fetch(new URL('bigtrades.json', import.meta.url).href + '?t=' + Date.now(), { cache: 'no-store' });
    if (r.ok) { DADOS = await r.json(); _cache.clear(); }
  } catch (e) { /* sem dados (ou rodando no servidor) */ }
}
const _cache = new Map();
await carregar();
if (typeof window !== 'undefined') setInterval(carregar, 60000);

const pct = (lista, p) => lista.length ? lista[Math.min(lista.length - 1, Math.floor(lista.length * p))] : 0;
const fmt = (q) => q >= 10000 ? Math.round(q / 1000) + 'k' : q >= 1000 ? (q / 1000).toFixed(1).replace('.0', '') + 'k' : String(q);
const diaDe = (t) => new Date((t - 10800) * 1000).toISOString().slice(0, 10); // dia em Brasilia

// qual ativo tem os mesmos precos deste grafico (evita desenhar WIN em cima de outro grafico)
function escolher(bars) {
  if (!DADOS || !bars.length) return null;
  let melhor = null, nota = 0;
  for (const [nome, A] of Object.entries(DADOS.ativos || {})) {
    let ok = 0, tot = 0;
    for (const d of Object.keys(A.dias || {}).sort().slice(-2)) {
      const L = A.dias[d].lista;
      for (let i = 0; i < L.length && tot < 300; i += Math.max(1, Math.floor(L.length / 150))) {
        const b = barra(bars, L[i][0]); if (b < 0) continue;
        tot++; if (L[i][1] >= bars[b].low - 20 * A.tick && L[i][1] <= bars[b].high + 20 * A.tick) ok++;
      }
    }
    if (tot >= 5 && ok / tot > nota) { nota = ok / tot; melhor = { nome, ...A }; }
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

// delta extremo aprendido para o dia d: percentil do |delta| por minuto das N sessoes anteriores
function deltaAuto(A, d, p, manual) {
  const chave = `D|${A.nome}|${d}|${p.pPercentil}|${p.sessoes}`;
  if (_cache.has(chave)) return _cache.get(chave);
  const ant = Object.keys(A.dias).filter((x) => x < d && A.dias[x].delta?.length).sort().slice(-p.sessoes);
  const ab = ant.flatMap((x) => A.dias[x].delta.map((v) => Math.abs(v[1]))).sort((a, b) => a - b);
  const c = ab.length ? pct(ab, p.pPercentil / 100) : manual;
  _cache.set(chave, c);
  return c;
}
const fmtD = (v) => (v > 0 ? '+' : '-') + (Math.abs(v) >= 1000 ? (Math.abs(v) / 1000).toFixed(1).replace('.0', '') + 'k' : Math.abs(v));
// comprador agredindo forte no topo / vendedor agredindo forte no fundo
function foraDePosicao(bars, A, p, dmin, zonas) {
  const n = bars.length, manual = A.nome === 'WDO' ? p.pWDO : p.pWIN, auto = String(p.pModo).startsWith('Auto');
  const N = p.pPonta, K = p.pConfirmar;
  for (const d of Object.keys(A.dias).sort()) {
    const L = A.dias[d].delta; if (!L || !L.length) continue;
    const lim = Math.max(1, auto ? deltaAuto(A, d, p, manual) : manual);
    const flip = p.pRegime === 'Todos' ? null : flipDoDia(A, d);
    // soma o delta de cada minuto na vela do grafico (em 5 min, o limite cresce com a raiz do n. de minutos)
    const porVela = new Map();
    for (const [t, v] of L) { const i = barra(bars, t); if (i >= 0) porVela.set(i, (porVela.get(i) || 0) + v); }
    const passo = n > 1 ? Math.max(60, bars[n - 1].time - bars[n - 2].time) : 60, limV = lim * Math.sqrt(passo / 60);
    for (const [i, delta] of porVela) {
      dmin[i] = limV;
      if (Math.abs(delta) < limV || i < N) continue;
      const s = Math.sign(delta), b = bars[i];
      if (flip && (p.pRegime.startsWith('So long') ? b.close < flip : b.close >= flip)) continue;
      let ponta = true;
      for (let j = i - N; j < i; j++) if (s > 0 ? bars[j].high > b.high : bars[j].low < b.low) { ponta = false; break; }
      if (!ponta) continue;
      if (K > 0) { // confirmacao: N velas seguintes sem passar da ponta
        if (i + K >= n) continue;
        let ok = true;
        for (let j = i + 1; j <= i + K; j++) if (s > 0 ? bars[j].high > b.high : bars[j].low < b.low) { ok = false; break; }
        if (!ok) continue;
      }
      const corpo = s > 0 ? Math.max(b.open, b.close) : Math.min(b.open, b.close);
      zonas.push({ de: b.time, ate: bars[Math.min(n - 1, i + K)].time, pmax: s > 0 ? b.high : corpo, pmin: s > 0 ? corpo : b.low,
        tipo: 'abs', lado: s, rotulo: `${s > 0 ? 'Comprador preso' : 'Vendedor preso'} ${fmtD(delta)}` });
    }
  }
}

export default {
  name: 'Big Trades WIN WDO (ordens grandes)',
  overlay: true,
  noAutoscale: true,
  inputs: [
    { key: 'modo', label: 'Tamanho minimo', type: 'select', default: 'Automatico (aprende com o grafico)', options: ['Automatico (aprende com o grafico)', 'Manual'] },
    { key: 'percentil', label: 'Automatico: mostrar as maiores X% (99.9 = 1 em 1000)', type: 'float', default: 99.9, min: 95, max: 99.99, step: 0.05 },
    { key: 'sessoes', label: 'Automatico: aprender com as ultimas N sessoes', type: 'int', default: 3, min: 1, max: 20 },
    { key: 'minWIN', label: 'Manual: minimo de contratos no WIN', type: 'int', default: ATIVOS_PADRAO.WIN, min: 1 },
    { key: 'minWDO', label: 'Manual: minimo de contratos no WDO', type: 'int', default: ATIVOS_PADRAO.WDO, min: 1 },
    { key: 'lado', label: 'Mostrar', type: 'select', default: 'Compradores e vendedores', options: ['Compradores e vendedores', 'So compradores', 'So vendedores'] },
    { key: 'regime', label: 'Regime de gamma (pelo Flip do dia)', type: 'select', default: 'Todos', options: ['Todos', 'So gamma positivo (acima do Flip)', 'So gamma negativo (abaixo do Flip)'] },
    { key: 'juntar', label: 'Juntar ordens do mesmo lado na mesma vela e preco', type: 'select', default: 'Sim', options: ['Sim', 'Nao'] },
    { key: 'opacidade', label: 'Opacidade (%)', type: 'int', default: 35, min: 5, max: 100 },
    { key: 'texto', label: 'Mostrar contratos na bolha', type: 'select', default: 'Sim', options: ['Sim', 'Nao'] },
    { key: 'cores', label: 'Cores', type: 'select', default: 'Ciano e magenta', options: ['Ciano e magenta', 'Verde e roxo'] },
    { key: 'tamanho', label: 'Tamanho das bolhas (%)', type: 'int', default: 100, min: 30, max: 300 },
    { key: 'presos', label: 'Agressor fora de posicao (delta extremo na ponta)', type: 'select', default: 'Mostrar', options: ['Mostrar', 'Desligado'] },
    { key: 'pRegime', label: 'Fora de posicao: regime', type: 'select', default: 'So long gamma (acima do Flip)', options: ['So long gamma (acima do Flip)', 'So short gamma (abaixo do Flip)', 'Todos'] },
    { key: 'pModo', label: 'Fora de posicao: delta minimo', type: 'select', default: 'Automatico (aprende com o grafico)', options: ['Automatico (aprende com o grafico)', 'Manual'] },
    { key: 'pPercentil', label: 'Fora de posicao automatico: percentil do delta (97 = 3% maiores)', type: 'float', default: 97, min: 80, max: 99.9, step: 0.5 },
    { key: 'pWIN', label: 'Fora de posicao manual: delta minimo WIN', type: 'int', default: 20000, min: 1 },
    { key: 'pWDO', label: 'Fora de posicao manual: delta minimo WDO', type: 'int', default: 6000, min: 1 },
    { key: 'pPonta', label: 'Fora de posicao: ponta = maxima/minima das ultimas N velas', type: 'int', default: 15, min: 3, max: 120 },
    { key: 'pConfirmar', label: 'Fora de posicao: esperar N velas sem passar da ponta (0 = na hora)', type: 'int', default: 0, min: 0, max: 20 },
  ],
  outputs: [
    { key: 'corte', label: 'Big player a partir de (contratos)', kind: 'line', color: '#00000000' },
    { key: 'dmin', label: 'Delta extremo a partir de', kind: 'line', color: '#00000000' },
  ],
  calc(bars, p) {
    const n = bars.length, corte = new Array(n).fill(NaN), itens = [];
    const dmin = new Array(n).fill(NaN), zonas = [];
    const vazio = { corte, dmin, bolhas: { itens } };
    const A = escolher(bars);
    if (!A) return vazio;
    const manual = A.nome === 'WDO' ? p.minWDO : p.minWIN;
    const auto = String(p.modo).startsWith('Auto');
    const t0 = bars[0].time, t1 = bars[n - 1].time + 86400;
    const grupos = new Map();
    for (const d of Object.keys(A.dias).sort()) {
      const L = A.dias[d].lista; if (!L.length || L[L.length - 1][0] < t0 || L[0][0] > t1) continue;
      const c = Math.max(1, auto ? corteAuto(A, d, p, manual) : manual);
      const flip = p.regime === 'Todos' ? null : flipDoDia(A, d);
      for (const [t, preco, q, lado] of L) {
        if (q < c) continue;
        if (p.lado === 'So compradores' && lado < 0) continue;
        if (p.lado === 'So vendedores' && lado > 0) continue;
        if (flip && (p.regime.includes('positivo') ? preco < flip : preco >= flip)) continue;
        const b = barra(bars, t); if (b < 0) continue;
        corte[b] = c;
        const k = p.juntar === 'Sim' ? `${b}|${preco}|${lado}` : `${b}|${preco}|${lado}|${t}`;
        const g = grupos.get(k);
        if (g) g.q += q; else grupos.set(k, { b, preco, lado, q, c });
      }
    }
    if (p.presos === 'Mostrar') foraDePosicao(bars, A, p, dmin, zonas);
    for (let i = 1; i < n; i++) { if (isNaN(corte[i])) corte[i] = corte[i - 1]; if (isNaN(dmin[i])) dmin[i] = dmin[i - 1]; }
    for (const g of grupos.values()) {
      itens.push({
        time: bars[g.b].time, p: g.preco, lado: g.lado,
        r: Math.min(1, 0.2 + 0.8 * Math.sqrt(Math.max(0, g.q / g.c - 1) / 4)),
        txt: p.texto === 'Sim' ? fmt(g.q) : '',
      });
    }
    return { corte, dmin, bolhas: { itens, zonas, discreto: false, opacidade: p.opacidade / 100, escala: p.tamanho / 100, paleta: p.cores === 'Verde e roxo' ? 'verde' : 'ciano' } };
  },
};
