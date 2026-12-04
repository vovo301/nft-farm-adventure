// versao: 1
// HVN - nos de volume (estilo mapa de liquidez). Le o volume por preco de cada minuto (o mesmo do footprint,
// custom/fp/<ATIVO>-<dia>.json, dados da B3) e marca os precos onde o volume acumulado do dia ficou bem acima do
// normal. Cada no vira uma linha (amarelo -> laranja -> vermelho = mais forte) que segue para a direita ate ser
// CONSUMIDO (o preco atravessa e fecha alem dele). Quem agrediu no no e perdeu fica preso:
//  - no com mais venda agressora que o preco rompeu para cima  -> caixa VENDEDORES PRESOS
//  - no com mais compra agressora que o preco rompeu para baixo -> caixa COMPRADORES PRESOS
// Absorcao forte: no com muito volume onde o preco nao andou (range pequeno enquanto o volume entrava) -> linha grossa.
const TICK = { WIN: 5, WDO: 0.5, BIT: 20 };
const diaDe = (t) => new Date((t - 10800) * 1000).toISOString().slice(0, 10);
function qualAtivo(bars) { const c = bars[bars.length - 1].close; return c < 20000 ? 'WDO' : c < 250000 ? 'WIN' : 'BIT'; }

export default {
  name: 'HVN nos de volume (consumidos e presos)',
  overlay: true,
  noAutoscale: true,
  inputs: [
    { key: 'dias', label: 'Dias de nos (os nao consumidos seguem para os dias seguintes)', type: 'int', default: 3, min: 1, max: 10 },
    { key: 'agrupar', label: 'Agrupar precos (ticks por no)', type: 'int', default: 3, min: 1, max: 40 },
    { key: 'forca', label: 'No = volume acima de X vezes a mediana do dia', type: 'float', default: 4, min: 1.5, max: 20, step: 0.5 },
    { key: 'afastar', label: 'O preco precisa se afastar X ticks do no (depois ele volta para testar)', type: 'int', default: 30, min: 2, max: 400 },
    { key: 'consumo', label: 'Consumido: fechar X ticks alem do no', type: 'int', default: 6, min: 1, max: 100 },
    { key: 'presos', label: 'Marcar vendedores/compradores presos', type: 'select', default: 'Sim', options: ['Sim', 'Nao'] },
    { key: 'dominio', label: 'Presos: lado agressor com pelo menos X% do volume do no', type: 'int', default: 55, min: 50, max: 90 },
    { key: 'maxNos', label: 'No maximo N nos por dia (os mais fortes)', type: 'int', default: 12, min: 1, max: 60 },
  ],
  outputs: [{ key: 'hvn', label: 'HVN', kind: 'line', color: '#00000000' }],
  calc(bars, p) {
    const n = bars.length, vazio = { hvn: new Array(n).fill(NaN) };
    if (!n || typeof globalThis === 'undefined') return vazio;
    const A = qualAtivo(bars), tick = TICK[A], passo = tick * p.agrupar;
    const F = globalThis.QT_FP, ped = globalThis.QT_FP_PEDIR || (globalThis.QT_FP_PEDIR = new Set());
    const dias = [...new Set(bars.map((b) => diaDe(b.time)))].sort().slice(-p.dias);
    const dados = {};
    for (const d of dias) { const x = F && F.ativos && F.ativos[A] && F.ativos[A][d]; if (x && x.hp) dados[d] = x; else ped.add(A + '|' + d); }
    // indice das velas do grafico por tempo (para conferir o consumo com o preco do proprio grafico)
    const linhas = [], zonas = [];
    let vivos = []; // nos ainda nao consumidos: { p, de, f, lado, ab, viu }
    for (const d of dias) {
      const D = dados[d];
      if (D) {
        // volume acumulado por no ao longo do dia; o no "nasce" quando passa de forca x mediana dos precos negociados
        const vol = new Map(), compra = new Map(), venda = new Map(), nasc = new Map(), faixa = new Map();
        for (let m = 0; m < D.t.length; m++) {
          const h = D.hp[m]; if (!h) continue;
          let hi = -Infinity, lo = Infinity;
          for (let k = 0; 1 + 3 * k < h.length; k++) {
            const pr = h[0] + k * tick, c = h[1 + 3 * k], v = h[2 + 3 * k]; if (!(c + v)) continue;
            const y = Math.floor(pr / passo) * passo;
            vol.set(y, (vol.get(y) || 0) + c + v); compra.set(y, (compra.get(y) || 0) + c); venda.set(y, (venda.get(y) || 0) + v);
            hi = Math.max(hi, pr); lo = Math.min(lo, pr);
          }
          if (m % 5 !== 4 && m !== D.t.length - 1) continue; // confere a cada 5 minutos
          const vs = [...vol.values()].sort((a, b) => a - b), med = vs[Math.floor(vs.length / 2)] || 1;
          for (const [y, v] of vol) if (!nasc.has(y) && v >= p.forca * med && v >= (vol.get(y - passo) || 0) && v >= (vol.get(y + passo) || 0)) {
            nasc.set(y, D.t[m]); faixa.set(y, { hi, lo });
          }
        }
        const maxV = Math.max(1, ...[...nasc.keys()].map((y) => vol.get(y)));
        const novos = [...nasc.keys()].sort((a, b) => vol.get(b) - vol.get(a)).slice(0, p.maxNos);
        for (const y of novos) {
          const v = vol.get(y), c = compra.get(y), s = venda.get(y), fx = faixa.get(y);
          const lado = s / v * 100 >= p.dominio ? -1 : c / v * 100 >= p.dominio ? 1 : 0; // -1 venda dominou, +1 compra dominou
          const absorcao = fx && fx.hi - fx.lo <= passo * 2; // muito volume e o preco parado
          vivos.push({ p: y + passo / 2, de: nasc.get(y), f: v / maxV, lado, abs: absorcao, viu: 0 });
        }
      }
      // consumo pelas velas do grafico desse dia
      const dist = p.consumo * tick;
      for (let i = 0; i < n; i++) {
        const b = bars[i]; if (diaDe(b.time) !== d) continue;
        for (const no of vivos) {
          if (no.ate || b.time <= no.de) continue;
          if (!no.viu) { if (Math.abs(b.close - no.p) > p.afastar * tick) no.viu = Math.sign(b.close - no.p); continue; } // o preco precisa se afastar do no antes
          if ((b.close - no.p) * no.viu < -dist) { // atravessou e fechou do outro lado: consumido
            no.ate = b.time;
            const subiu = b.close > no.p;
            if (p.presos === 'Sim' && ((subiu && no.lado < 0) || (!subiu && no.lado > 0))) {
              const z = { de: b.time, ate: null, pmin: no.p - passo / 2, pmax: no.p + passo / 2, rotulo: subiu ? 'VENDEDORES PRESOS' : 'COMPRADORES PRESOS', lado: subiu ? 1 : -1 };
              zonas.push(z);
            }
          } else if ((b.close - no.p) * no.viu > dist) { /* voltou para o lado de antes: defendido, segue */ }
        }
        for (const z of zonas) { // a caixa de presos termina quando o preco volta para dentro do no
          if (z.ate || b.time <= z.de) continue;
          if (z.lado > 0 ? b.close < z.pmin : b.close > z.pmax) z.ate = b.time;
        }
      }
      for (const no of vivos) if (no.ate) linhas.push(no);
      vivos = vivos.filter((no) => !no.ate);
    }
    linhas.push(...vivos);
    return { ...vazio, nos: { linhas: linhas.map((x) => ({ de: x.de, ate: x.ate || null, p: x.p, f: x.f, abs: x.abs })), zonas } };
  },
};
