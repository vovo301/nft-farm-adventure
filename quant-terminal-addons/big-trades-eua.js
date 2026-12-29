// versao: 5
// BIG TRADES EUA (ES, NQ, MYM e QQQ) — ordens grandes a mercado, adaptado ao mercado americano.
// Dados: custom/bigtrades-vivo.json, que o mt5-sync grava com os negocios do BlackArrow (profit-ponte, RTD 4x/s).
// Diferencas para o Big Trades do WIN:
//  - CORTE QUE SE ADAPTA: o futuro americano negocia quase 24 h e a liquidez muda muito entre Asia, Londres e
//    o pregao de Nova York. O minimo nao e fixo: e o percentil X das ordens dos ultimos N minutos (janela movel),
//    nunca abaixo do "minimo absoluto" do ativo. Na Asia (pouco volume) aparecem ordens menores; em NY, so as grandes.
//  - JUNTA AS FATIAS: ordens do mesmo lado, no mesmo preco (ate 1 tick), em poucos segundos viram uma so (algoritmos
//    e icebergs entram fatiados).
//  - ABSORCAO: ordem grande que nao andou o preco a favor nas velas seguintes ganha uma caixa laranja (alguem
//    absorveu do outro lado). Com "So absorcao", so essas aparecem.
//  - SESSAO: filtro por sessao (horario de Nova York): Asia 18h-3h, Londres 3h-9h30, NY 9h30-16h.
// O tamanho da bolha e quantas vezes a ordem e maior que o corte do momento.
let DADOS = null;
async function carregar() {
  try {
    const r = await fetch(new URL('bigtrades-vivo.json', import.meta.url).href + '?t=' + Date.now(), { cache: 'no-store' });
    if (r.ok) DADOS = await r.json();
  } catch (e) { /* sem dados (ou rodando no servidor) */ }
}
await carregar();
if (typeof window !== 'undefined') setInterval(carregar, 10000);

// minimo absoluto (contratos; QQQ em acoes) e quantas fatias juntar
const PADRAO = { ES: 20, NQ: 10, MNQ: 30, MYM: 15, QQQ: 3000 };
const fmt = (q) => q >= 10000 ? Math.round(q / 1000) + 'k' : q >= 1000 ? (q / 1000).toFixed(1).replace('.0', '') + 'k' : String(Math.round(q));

// hora de Nova York (horario de verao: 2o domingo de marco ate o 1o domingo de novembro, as 2h)
function domingo(ano, mes, n) { const d = new Date(Date.UTC(ano, mes, 1)); const p = (7 - d.getUTCDay()) % 7; return Date.UTC(ano, mes, 1 + p + 7 * (n - 1)); }
function horaNY(t) {
  const ms = t * 1000, ano = new Date(ms).getUTCFullYear();
  const ini = domingo(ano, 2, 2) + 7 * 3600e3, fim = domingo(ano, 10, 1) + 6 * 3600e3;
  const off = ms >= ini && ms < fim ? -4 : -5, d = new Date(ms + off * 3600e3);
  return d.getUTCHours() + d.getUTCMinutes() / 60;
}
function sessao(t) { const h = horaNY(t); return h >= 9.5 && h < 16 ? 'NY' : h >= 3 && h < 9.5 ? 'Londres' : 'Asia'; }

// qual ativo tem os precos deste grafico
function escolher(bars) {
  if (!DADOS || !DADOS.ativos || !bars.length) return null;
  const c = bars[bars.length - 1].close; let melhor = null, md = Infinity;
  for (const [nome, A] of Object.entries(DADOS.ativos)) {
    const ds = Object.keys(A.dias || {}).sort(); if (!ds.length) continue;
    const L = A.dias[ds[ds.length - 1]].lista; if (!L || !L.length) continue;
    const dd = Math.abs(Math.log(c / L[L.length - 1][1])); if (dd < md) { md = dd; melhor = { nome, ...A }; }
  }
  return melhor && md < 0.03 ? melhor : null;
}
function barra(bars, t) {
  if (t < bars[0].time) return -1;
  let lo = 0, hi = bars.length - 1;
  while (lo < hi) { const m = (lo + hi + 1) >> 1; if (bars[m].time <= t) lo = m; else hi = m - 1; }
  const passo = bars.length > 1 ? bars[1].time - bars[0].time : 60;
  return lo === bars.length - 1 && t >= bars[lo].time + Math.max(passo, 3600) ? -1 : lo;
}
function quantil(ord, p) { return ord.length ? ord[Math.min(ord.length - 1, Math.floor(ord.length * p))] : 0; }

export default {
  name: 'Big Trades EUA (ES NQ MYM QQQ, adaptativo)',
  overlay: true,
  noAutoscale: true,
  inputs: [
    { key: 'pct', label: 'Corte: as maiores X% das ordens da janela (maior = menos bolhas)', type: 'float', default: 99, min: 80, max: 99.99, step: 0.1 },
    { key: 'janela', label: 'Janela movel do corte (minutos)', type: 'int', default: 60, min: 5, max: 720 },
    { key: 'minES', label: 'Minimo absoluto ES (contratos)', type: 'int', default: PADRAO.ES, min: 1 },
    { key: 'minNQ', label: 'Minimo absoluto NQ (contratos)', type: 'int', default: PADRAO.NQ, min: 1 },
    { key: 'minMYM', label: 'Minimo absoluto MYM (contratos)', type: 'int', default: PADRAO.MYM, min: 1 },
    { key: 'minQQQ', label: 'Minimo absoluto QQQ (acoes)', type: 'int', default: PADRAO.QQQ, min: 1 },
    { key: 'juntar', label: 'Juntar fatias do mesmo lado e preco em ate (segundos, 0 = nao)', type: 'float', default: 2, min: 0, max: 30, step: 0.5 },
    { key: 'sessao', label: 'Sessao (horario de Nova York)', type: 'select', default: 'Todas', options: ['Todas', 'So NY (9h30-16h)', 'NY e Londres (3h-16h)', 'So Asia (18h-3h)'] },
    { key: 'leitura', label: 'Mostrar', type: 'select', default: 'Todas as ordens grandes', options: ['Todas as ordens grandes', 'So absorcao (nao andou a favor)'] },
    { key: 'absTexto', label: 'Absorcao: escrever o nome na caixa', type: 'select', default: 'Nao', options: ['Sim', 'Nao'] },
    { key: 'absVelas', label: 'Absorcao: velas seguintes para conferir', type: 'int', default: 3, min: 1, max: 30 },
    { key: 'absTicks', label: 'Absorcao: andou no maximo X ticks a favor', type: 'int', default: 4, min: 0, max: 200 },
    { key: 'lado', label: 'Lado', type: 'select', default: 'Compradores e vendedores', options: ['Compradores e vendedores', 'So compradores', 'So vendedores'] },
    { key: 'dias', label: 'Mostrar os ultimos N dias do grafico (menos = mais leve)', type: 'int', default: 1, min: 1, max: 6 },
    { key: 'maxDia2', label: 'No maximo N bolhas por dia (as maiores; 0 = sem limite)', type: 'int', default: 10, min: 0, max: 500 },
    { key: 'minMNQ', label: 'Minimo absoluto MNQ (contratos)', type: 'int', default: PADRAO.MNQ, min: 1 },
    { key: 'porvela', label: 'Bolhas por vela (maximo, as maiores)', type: 'int', default: 3, min: 1, max: 10 },
    { key: 'opac', label: 'Opacidade (%)', type: 'int', default: 30, min: 5, max: 100 },
    { key: 'tam', label: 'Tamanho das bolhas (%)', type: 'int', default: 45, min: 30, max: 300 },
    { key: 'cores', label: 'Cores', type: 'select', default: 'Ciano e magenta', options: ['Ciano e magenta', 'Verde e roxo', 'Azul e laranja (Bookmap)'] },
    { key: 'texto', label: 'Mostrar contratos na bolha', type: 'select', default: 'Sim', options: ['Sim', 'Nao'] },
  ],
  outputs: [{ key: 'corte', label: 'Corte do momento (contratos)', kind: 'line', color: '#00000000' }],
  calc(bars, p) {
    // o terminal chama a cada tick: mesmo numero de velas, mesmos dados e parametros = devolve o calculo anterior
    const nB = bars.length, chave = nB + '|' + (nB ? bars[0].time + '|' + bars[nB - 1].time : '') + '|' + JSON.stringify(p), M = globalThis.__bteMemo;
    if (M && M.dados === DADOS && M.chave === chave) return M.r;
    const r = calcBTE(bars, p); globalThis.__bteMemo = { dados: DADOS, chave, r }; return r;
  },
};
function calcBTE(bars, p) {
  {
    const n = bars.length, corte = new Array(n).fill(NaN), itens = [], zonas = [], markers = [];
    const paleta = p.cores === 'Verde e roxo' ? 'verde' : String(p.cores).startsWith('Azul') ? 'bookmap' : 'ciano';
    const saida = () => ({ corte, markers, bolhas: { itens, zonas, discreto: p.absTexto !== 'Sim', opacidade: (p.opac ?? 30) / 100, escala: (p.tam ?? 45) / 100, paleta } });
    if (!n) return saida();
    const A = escolher(bars);
    if (!A) return saida();
    const tick = A.tick || 0.25, minAbs = p['min' + A.nome] ?? PADRAO[A.nome] ?? 1;
    // todas as ordens guardadas (dias em ordem), dentro do periodo do grafico
    const diaNY = (t) => Math.floor((t - 5 * 3600) / 86400), dU = diaNY(bars[n - 1].time);
    const t0 = Math.max(bars[0].time, (dU - Math.max(1, p.dias ?? 1) + 1) * 86400 + 5 * 3600 - 7 * 3600), t1 = bars[n - 1].time + 3600; // sessao abre 18h NY
    let ord = [];
    for (const d of Object.keys(A.dias).sort()) for (const o of A.dias[d].lista || []) if (o[0] >= t0 - p.janela * 60 && o[0] <= t1) ord.push(o);
    ord.sort((a, b) => a[0] - b[0]);
    // 1) junta as fatias: mesmo lado, ate 1 tick de distancia, dentro de "juntar" segundos da fatia anterior
    if (p.juntar > 0) {
      const out = []; const abertas = { 1: null, '-1': null };
      for (const [t, preco, q, lado] of ord) {
        const g = abertas[lado];
        if (g && t - g.fim <= p.juntar && Math.abs(preco - g.pm) <= tick + 1e-9) { g.pq += preco * q; g.q += q; g.fim = t; g.pm = g.pq / g.q; continue; }
        if (g) out.push([g.ini, Math.round(g.pm / tick) * tick, g.q, Number(lado)]);
        abertas[lado] = { ini: t, fim: t, q, pq: preco * q, pm: preco };
      }
      for (const lado of [1, -1]) { const g = abertas[lado]; if (g) out.push([g.ini, Math.round(g.pm / tick) * tick, g.q, lado]); }
      ord = out.sort((a, b) => a[0] - b[0]);
    }
    // 2) corte adaptativo: percentil das ordens dos ultimos "janela" minutos (janela movel, sempre >= minimo absoluto)
    const W = p.janela * 60, P = p.pct / 100, grandes = [];
    // contagem por tamanho (arvore de Fenwick): o percentil sai em log(n), sem reordenar a janela a cada ordem
    const TOP = 1 << 16, fw = new Int32Array(TOP + 1), idx = (q) => Math.min(TOP, Math.max(1, Math.round(q)));
    const add = (q, v) => { for (let i = idx(q); i <= TOP; i += i & -i) fw[i] += v; };
    const kth = (k) => { let pos = 0; for (let b = TOP; b; b >>= 1) if (pos + b <= TOP && fw[pos + b] < k) { pos += b; k -= fw[pos]; } return pos + 1; };
    let ini = 0, nj = 0;
    for (let i = 0; i < ord.length; i++) {
      const [t, , q] = ord[i];
      while (ini < i && ord[ini][0] < t - W) { add(ord[ini++][2], -1); nj--; }
      const c = Math.max(minAbs, nj >= 20 ? kth(Math.min(nj, Math.floor(nj * P) + 1)) : minAbs);
      if (q >= c) grandes.push({ o: ord[i], c });
      add(q, 1); nj++;
    }
    // corte do momento em cada vela (para a linha de dados)
    { let k = 0; for (let i = 0; i < n; i++) { while (k < grandes.length && grandes[k].o[0] < bars[i].time + 60) k++; if (k) corte[i] = grandes[k - 1].c; } }
    // 3) filtros, absorcao e bolhas
    const okSessao = (t) => { const s = sessao(t); return p.sessao === 'Todas' || (p.sessao.startsWith('So NY') ? s === 'NY' : p.sessao.startsWith('NY e Londres') ? s !== 'Asia' : s === 'Asia'); };
    const porBar = new Map();
    for (const { o, c } of grandes) {
      const [t, preco, q, lado] = o;
      if (!lado || !okSessao(t)) continue;
      if (p.lado === 'So compradores' && lado < 0) continue;
      if (p.lado === 'So vendedores' && lado > 0) continue;
      const b = barra(bars, t); if (b < 0) continue;
      // absorcao: nas proximas velas o preco nao andou mais que absTicks a favor do agressor
      let abs = null;
      if (b + p.absVelas < n) {
        let mx = -Infinity; for (let k = b + 1; k <= b + p.absVelas; k++) mx = Math.max(mx, lado > 0 ? bars[k].high - preco : preco - bars[k].low);
        abs = mx <= p.absTicks * tick + 1e-9;
      }
      if (p.leitura.startsWith('So absorcao') && !abs) continue;
      (porBar.get(b) || porBar.set(b, []).get(b)).push({ t, preco, q, lado, c, abs });
    }
    const sel = [];
    for (const [b, L] of porBar) { L.sort((x, y) => y.q - x.q); for (const x of L.slice(0, p.porvela)) sel.push({ b, x }); }
    if (p.maxDia2 > 0) { // so as N maiores (em vezes o corte) de cada dia: milhares de bolhas travam o grafico
      const dia = (t) => new Date((t - 5 * 3600) * 1000).toISOString().slice(0, 10), pd = {};
      for (const s of sel) (pd[dia(bars[s.b].time)] ||= []).push(s);
      sel.length = 0; for (const L of Object.values(pd)) sel.push(...L.sort((a, b) => b.x.q / b.x.c - a.x.q / a.x.c).slice(0, p.maxDia2));
    }
    {
      for (const { b, x } of sel) {
        const vezes = x.q / x.c;
        itens.push({ time: bars[b].time, p: x.preco, lado: x.lado, r: Math.min(1, 0.3 + 0.35 * Math.log2(1 + vezes)), txt: p.texto === 'Sim' ? fmt(x.q) : '' });
        if (x.abs) zonas.push({ de: bars[b].time, ate: bars[Math.min(n - 1, b + p.absVelas)].time, pmin: x.preco - tick, pmax: x.preco + tick, tipo: 'abs', lado: x.lado, rotulo: x.lado > 0 ? 'ABSORÇÃO compra' : 'ABSORÇÃO venda' });
      }
    }
    return saida();
  }
}
