// versao: 2
// Perfil de volume diario: um perfil para cada dia, preso no inicio do dia.
// Area de valor (VAL ate VAH, com o POC) em azul claro; acima e abaixo dela em branco.
// Fonte: negocios da B3 por preco (custom/fp, o mesmo do footprint). Depois do ultimo minuto da B3, completa com as velas
// do grafico (tempo real; nessa parte o volume da vela e espalhado entre a maxima e a minima).
const TICK = { WIN: 5, WDO: 0.5, BIT: 20 };
const diaDe = (t) => new Date((t - 10800) * 1000).toISOString().slice(0, 10);
function qualAtivo(bars) { const c = bars[bars.length - 1].close; return c < 20000 ? 'WDO' : c < 250000 ? 'WIN' : 'BIT'; }

export default {
  name: 'Perfil de volume diario',
  overlay: true,
  noAutoscale: true,
  inputs: [
    { key: 'diasPerfil', label: 'Quantos dias', type: 'int', default: 5, min: 1, max: 30 },
    { key: 'agrupar', label: 'Agrupar precos (ticks por linha)', type: 'int', default: 3, min: 1, max: 40 },
    { key: 'largura', label: 'Largura (% do dia)', type: 'int', default: 30, min: 5, max: 100 },
    { key: 'forma', label: 'Tipo', type: 'select', default: 'Montanha', options: ['Montanha', 'Barras'] },
    { key: 'opac', label: 'Opacidade (%)', type: 'int', default: 30, min: 5, max: 100 },
    { key: 'area', label: 'Area de valor (% do volume)', type: 'int', default: 70, min: 50, max: 95 },
  ],
  outputs: [{ key: 'pv', label: 'Perfil', kind: 'line', color: '#00000000' }],
  calc(bars, p) {
    const n = bars.length, res = { pv: new Array(n).fill(NaN) };
    if (!n || typeof globalThis === 'undefined') return res;
    const A = qualAtivo(bars), tick = TICK[A], passo = tick * p.agrupar;
    const F = globalThis.QT_FP, ped = globalThis.QT_FP_PEDIR || (globalThis.QT_FP_PEDIR = new Set());
    { // um perfil por dia, preso no inicio do dia (negocios da B3; depois do ultimo minuto da B3, as velas do grafico)
      const diasP = [...new Set(bars.map((b) => diaDe(b.time)))].sort().slice(-p.diasPerfil), perfis = [];
      for (const d of diasP) {
        const c = new Map(), v = new Map(), D = F && F.ativos && F.ativos[A] && F.ativos[A][d];
        if (!D || !D.hp) ped.add(A + '|' + d);
        let ultT = 0;
        if (D && D.hp) for (let m = 0; m < D.t.length; m++) {
          const h = D.hp[m]; if (!h) continue; ultT = D.t[m];
          for (let k = 0; 1 + 3 * k < h.length; k++) { const y = Math.floor((h[0] + k * tick) / passo) * passo; c.set(y, (c.get(y) || 0) + h[1 + 3 * k]); v.set(y, (v.get(y) || 0) + h[2 + 3 * k]); }
        }
        let de = Infinity, ate = 0;
        for (const b of bars) {
          if (diaDe(b.time) !== d) continue; de = Math.min(de, b.time); ate = Math.max(ate, b.time);
          if (b.time <= ultT) continue;
          const vol = b.volume || b.vol || 0; if (!vol) continue;
          const lo = Math.floor(b.low / passo) * passo, hi = Math.floor(b.high / passo) * passo, parte = vol / (Math.round((hi - lo) / passo) + 1), mapa = b.close >= b.open ? c : v;
          for (let y = lo; y <= hi + 1e-9; y += passo) mapa.set(y, (mapa.get(y) || 0) + parte);
        }
        const ys = [...new Set([...c.keys(), ...v.keys()])].sort((a, b) => a - b);
        if (!ys.length || !isFinite(de)) continue;
        const tot = (y) => (c.get(y) || 0) + (v.get(y) || 0), soma = ys.reduce((a, y) => a + tot(y), 0);
        let iP = 0; ys.forEach((y, i) => { if (tot(y) > tot(ys[iP])) iP = i; });
        let lo = iP, hi = iP, acc = tot(ys[iP]);
        while (acc < soma * p.area / 100 && (lo > 0 || hi < ys.length - 1)) {
          const a = lo > 0 ? tot(ys[lo - 1]) : -1, b = hi < ys.length - 1 ? tot(ys[hi + 1]) : -1;
          if (a >= b) acc += tot(ys[--lo]); else acc += tot(ys[++hi]);
        }
        perfis.push({ de, ate, passo, estilo: 'area', forma: p.forma === 'Barras' ? 'barras' : 'montanha', opacidade: p.opac / 100, largura: p.largura, estender: false, rotulos: true,
          linhas: ys.map((y) => ({ p: y, c: c.get(y) || 0, v: v.get(y) || 0 })), poc: ys[iP], vah: ys[hi], val: ys[lo] });
      }
      if (perfis.length) res.perfisVolume = perfis;
    }
    return res;
  },
};
