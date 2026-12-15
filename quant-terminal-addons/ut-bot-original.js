// versao: 1
// UT Bot Alerts ORIGINAL (TradingView, QuantNomad / Yo_adriiiiaan; linha de stop ATR do HPotter), sem filtros.
// Regras iguais ao Pine:
//   nLoss = Key Value x ATR(Periodo)   (ATR de Wilder, igual ao atr() do Pine)
//   linha de stop: acompanha o preco a nLoss de distancia e so anda a favor; vira quando o preco cruza a linha
//   Buy  = preco acima da linha e cruzou para cima dela nesta vela
//   Sell = preco abaixo da linha e cruzou para baixo dela nesta vela
//   Opcao Heikin Ashi: usa o fechamento do Heikin Ashi no lugar do fechamento normal (como no original)
// O sinal vale no FECHAMENTO da vela (a vela que ainda esta se formando pode mudar de sinal ate fechar).
function atrWilder(bars, n) {
  const out = new Array(bars.length).fill(NaN);
  let soma = 0, atr = NaN;
  for (let i = 0; i < bars.length; i++) {
    const b = bars[i], c1 = i > 0 ? bars[i - 1].close : b.close;
    const tr = i > 0 ? Math.max(b.high - b.low, Math.abs(b.high - c1), Math.abs(b.low - c1)) : b.high - b.low;
    if (i < n) { soma += tr; if (i === n - 1) atr = soma / n; }
    else atr = (atr * (n - 1) + tr) / n;
    out[i] = atr;
  }
  return out;
}
function fechamentoHA(bars) {
  const out = []; let ho = NaN, hc = NaN;
  for (let i = 0; i < bars.length; i++) {
    const b = bars[i], c = (b.open + b.high + b.low + b.close) / 4;
    ho = i === 0 ? (b.open + b.close) / 2 : (ho + hc) / 2; hc = c;
    out.push(c);
  }
  return out;
}
export function utBot(bars, chave, periodo, heikin) {
  const n = bars.length, src = heikin ? fechamentoHA(bars) : bars.map((b) => b.close), atr = atrWilder(bars, periodo);
  const trail = new Array(n).fill(NaN), pos = new Array(n).fill(0), buy = new Array(n).fill(false), sell = new Array(n).fill(false);
  let t1 = 0, p1 = 0;
  for (let i = 0; i < n; i++) {
    const s = src[i], s1 = i > 0 ? src[i - 1] : s, nLoss = chave * atr[i];
    if (!Number.isFinite(nLoss)) { trail[i] = NaN; continue; }
    let t;
    if (s > t1 && s1 > t1) t = Math.max(t1, s - nLoss);
    else if (s < t1 && s1 < t1) t = Math.min(t1, s + nLoss);
    else t = s > t1 ? s - nLoss : s + nLoss;
    const p = s1 < t1 && s > t1 ? 1 : s1 > t1 && s < t1 ? -1 : p1;
    // ema(src, 1) = src: crossover(src, linha) e crossover(linha, src)
    const tAnt = i > 0 && Number.isFinite(trail[i - 1]) ? trail[i - 1] : NaN;
    buy[i] = Number.isFinite(tAnt) && s > t && s1 <= tAnt;
    sell[i] = Number.isFinite(tAnt) && s < t && s1 >= tAnt;
    trail[i] = t; pos[i] = p; t1 = t; p1 = p;
  }
  return { trail, pos, buy, sell, src };
}

export default {
  name: 'UT Bot Alerts (original)',
  overlay: true,
  inputs: [
    { key: 'chave', label: 'Key Value (sensibilidade: maior = menos sinais)', type: 'float', default: 1, min: 0.1, max: 20, step: 0.1 },
    { key: 'atr', label: 'ATR Period', type: 'int', default: 10, min: 1, max: 200 },
    { key: 'heikin', label: 'Sinais pelo Heikin Ashi', type: 'select', default: 'Nao', options: ['Nao', 'Sim'] },
    { key: 'linha', label: 'Mostrar a linha de stop ATR', type: 'select', default: 'Sim', options: ['Sim', 'Nao'] },
  ],
  outputs: [
    { key: 'compra', label: 'Linha (preco acima: comprado)', kind: 'line', color: '#26a69a' },
    { key: 'venda', label: 'Linha (preco abaixo: vendido)', kind: 'line', color: '#ef5350' },
  ],
  calc(bars, p) {
    const n = bars.length;
    if (n < 3) return { compra: [], venda: [] };
    const { trail, buy, sell, src } = utBot(bars, p.chave, Math.max(1, Math.round(p.atr)), p.heikin === 'Sim');
    const markers = [];
    for (let i = 0; i < n; i++) {
      if (buy[i]) markers.push({ time: bars[i].time, position: 'belowBar', shape: 'arrowUp', color: '#00c853', text: 'Buy' });
      if (sell[i]) markers.push({ time: bars[i].time, position: 'aboveBar', shape: 'arrowDown', color: '#ff1744', text: 'Sell' });
    }
    const mostrar = p.linha !== 'Nao';
    return {
      compra: trail.map((v, i) => (mostrar && src[i] > v ? v : NaN)),
      venda: trail.map((v, i) => (mostrar && src[i] <= v ? v : NaN)),
      markers,
    };
  },
};
