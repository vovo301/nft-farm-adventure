// versao: 1
// Mapa de calor do BOOK (estilo Bookmap): as ordens paradas de compra e de venda ao longo do tempo, em tempo real.
// Fonte: a ponte do Profit (Livro de Ofertas exportado para o Excel numa aba "livro WIN") ou o robo QT_Fluxo 1.10 no MT5
// tira uma foto do book a cada 2 s; o mt5-sync junta por minuto
// (media das fotos) em custom/qt-book.json. Quanto mais clara a faixa, mais contratos parados naquele preco.
//  - ciano = compra parada (bid)   - laranja = venda parada (ask)
//  - anel com "+N": no de liquidez que acabou de aparecer no book (N contratos, bem acima do normal)
// Sem a ponte do Profit (ou o MT5) ligada, o mapa fica vazio (a B3 nao divulga o book).
const TICK = { WIN: 5, WDO: 0.5, BIT: 20 };
function qualAtivo(bars) { const c = bars[bars.length - 1].close; return c < 20000 ? 'WDO' : c < 250000 ? 'WIN' : 'BIT'; }
let BOOK = null;
async function carregar() {
  try { const r = await fetch(new URL('qt-book.json', import.meta.url).href + '?t=' + Date.now(), { cache: 'no-store' }); if (r.ok) BOOK = await r.json(); } catch (e) { /* sem book */ }
}
if (typeof window !== 'undefined') { await carregar(); setInterval(carregar, 3000); }

export default {
  name: 'Mapa de calor do book (Profit ao vivo)',
  overlay: true,
  noAutoscale: true,
  inputs: [
    { key: 'contraste', label: 'Contraste (maior = so as ordens grandes acendem)', type: 'float', default: 0.6, min: 0.2, max: 2, step: 0.1 },
    { key: 'minimo', label: 'Esconder abaixo de X% da maior ordem', type: 'int', default: 6, min: 0, max: 80 },
    { key: 'opacidade', label: 'Opacidade (%)', type: 'int', default: 85, min: 10, max: 100 },
    { key: 'novos', label: 'Marcar nos de liquidez novos (anel +N)', type: 'select', default: 'Sim', options: ['Sim', 'Nao'] },
    { key: 'forca', label: 'No novo: X vezes a mediana do book', type: 'float', default: 5, min: 2, max: 30, step: 0.5 },
  ],
  outputs: [{ key: 'bk', label: 'Book', kind: 'line', color: '#00000000' }],
  calc(bars, p) {
    const n = bars.length, res = { bk: new Array(n).fill(NaN) };
    if (!n) return res;
    const A = qualAtivo(bars), B = BOOK && BOOK.ativos && BOOK.ativos[A];
    if (!B || !B.t || !B.t.length) {
      if (typeof window !== 'undefined') res.markers = [{ time: bars[n - 1].time, position: 'aboveBar', shape: 'square', color: '#ffb300', text: 'Mapa do book: sem dados (ligue o tempo real do Profit com a aba "livro WIN" na planilha)' }];
      return res;
    }
    const tick = B.tick || TICK[A];
    // junta os minutos em cada vela do grafico (maior quantidade parada de cada preco na vela)
    const porVela = new Map(); let i = 0;
    for (let k = 0; k < B.t.length; k++) {
      const t = B.t[k], L = B.m[k];
      while (i < n - 1 && bars[i + 1].time <= t) i++;
      if (bars[i].time > t) continue;
      let col = porVela.get(i); if (!col) porVela.set(i, (col = new Map()));
      for (let j = 1; j < L.length; j++) { if (!L[j]) continue; const pr = Math.round((L[0] + (j - 1) * tick) * 100) / 100, v = L[j], a = col.get(pr); if (a === undefined || Math.abs(v) > Math.abs(a)) col.set(pr, v); }
    }
    // a foto mais recente vai na ultima vela (tempo real)
    if (B.agora && B.agora.niveis && bars[n - 1].time <= B.agora.t + 120) {
      const col = porVela.get(n - 1) || new Map(); for (const [pr, v] of B.agora.niveis) col.set(pr, v); porVela.set(n - 1, col);
    }
    const todos = []; for (const col of porVela.values()) for (const v of col.values()) todos.push(Math.abs(v));
    if (!todos.length) return res;
    todos.sort((a, b) => a - b);
    const max = todos[Math.floor(todos.length * 0.985)] || todos[todos.length - 1], med = todos[Math.floor(todos.length / 2)] || 1;
    const colunas = [], novos = [], vistos = new Map();
    for (const [b, col] of [...porVela].sort((x, y) => x[0] - y[0])) {
      const cel = [];
      for (const [pr, v] of col) {
        cel.push([pr, Math.max(-max, Math.min(max, v))]);
        if (p.novos === 'Sim' && Math.abs(v) >= p.forca * med) { // no novo: primeira vela em que o preco passa da forca
          const ult = vistos.get(pr);
          if (ult === undefined || b - ult > 3) novos.push({ t: bars[b].time, ate: bars[b].time, p: pr, g: v, q: Math.abs(v) >= 1000 ? (Math.abs(v) / 1000).toFixed(1) + 'k' : String(Math.abs(v)) });
          vistos.set(pr, b);
        }
      }
      colunas.push({ de: bars[b].time, ate: bars[b].time, cel });
    }
    res.mapaCalor = { colunas, max, gap: tick, espessura: 1, opacidade: p.opacidade / 100, minimo: p.minimo / 100, gama: p.contraste, forma: 'bloco', corPos: '0,200,255', corNeg: '255,140,0', novos };
    return res;
  },
};
