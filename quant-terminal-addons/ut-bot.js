// versao: 2
// UT Bot (ATR trailing stop, credito HPotter) com filtros contra as entradas em correcao.
// Original: compra quando o preco cruza para cima da linha de stop ATR, vende quando cruza para baixo, sempre virando a mao.
// O problema: em cada correcao da tendencia ele vira contra ela. Aqui:
//  - Filtro de tendencia: so compra acima da media longa subindo, so vende abaixo dela caindo (sinal contra vira so "saida").
//  - Horario: sem entradas no comeco e no fim do pregao.
//  - Saida: na linha de stop ATR (a propria linha do UT Bot) ou no alvo em R (opcional).
// Leitura: triangulo = entrada, X = saida. A linha muda de cor com a direcao.
const TICK = { WIN: 5, WDO: 0.5, BIT: 20 };
function qualAtivo(bars) { const c = bars[bars.length - 1].close; return c < 20000 ? 'WDO' : c < 250000 ? 'WIN' : 'BIT'; }
const minutoBR = (t) => (((t - 10800) % 86400) + 86400) % 86400 / 60;

export function sinais(bars, p) {
  const n = bars.length, trail = new Array(n).fill(NaN), pos = new Array(n).fill(0);
  const atr = new Array(n).fill(NaN), ema = new Array(n).fill(NaN);
  let tr = 0, e = bars[0] ? bars[0].close : 0; const ke = 2 / (p.media + 1);
  for (let i = 0; i < n; i++) {
    const b = bars[i], pc = i ? bars[i - 1].close : b.close;
    const t = Math.max(b.high - b.low, Math.abs(b.high - pc), Math.abs(b.low - pc));
    tr = i < p.atr ? (tr * i + t) / (i + 1) : (tr * (p.atr - 1) + t) / p.atr; atr[i] = tr; // RMA como o atr() do Pine
    e = i ? e + ke * (b.close - e) : b.close; ema[i] = e;
  }
  for (let i = 0; i < n; i++) {
    const s = bars[i].close, s1 = i ? bars[i - 1].close : s, prev = i ? trail[i - 1] : 0, loss = p.chave * atr[i];
    const pv = Number.isFinite(prev) ? prev : 0;
    trail[i] = s > pv && s1 > pv ? Math.max(pv, s - loss) : s < pv && s1 < pv ? Math.min(pv, s + loss) : s > pv ? s - loss : s + loss;
    pos[i] = s1 < pv && s > pv ? 1 : s1 > pv && s < pv ? -1 : i ? pos[i - 1] : 0;
  }
  // entradas e saidas
  const ops = []; let op = null;
  const fim = (i, preco, motivo) => { op.saida = i; op.ps = preco; op.motivo = motivo; ops.push(op); op = null; };
  for (let i = 1; i < n; i++) {
    const b = bars[i], virou = pos[i] !== pos[i - 1] ? pos[i] : 0;
    if (op) { // saida: stop na linha (fechamento do outro lado), alvo em R, sinal contrario, fim do dia
      const m = minutoBR(b.time), novoDia = minutoBR(bars[i - 1].time) > m;
      if (novoDia) { fim(i - 1, bars[i - 1].close, 'dia'); }
      else if (p.alvo > 0 && (op.lado > 0 ? b.high >= op.alvo : b.low <= op.alvo)) fim(i, op.alvo, 'alvo');
      else if (virou === -op.lado) fim(i, b.close, 'linha');
      else if (p.fimMin && m >= p.fimMin) fim(i, b.close, 'dia');
    }
    if (!virou || op) continue;
    const m = minutoBR(b.time);
    if (p.iniMin && (m < p.iniMin || m >= p.fimEntMin)) continue;
    if (p.tendencia === 'Ligado') {
      const sobe = b.close > ema[i] && ema[i] > ema[Math.max(0, i - p.incl)];
      const desce = b.close < ema[i] && ema[i] < ema[Math.max(0, i - p.incl)];
      if (virou > 0 ? !sobe : !desce) continue;
    }
    const risco = Math.abs(b.close - trail[i]);
    if (!(risco > 0)) continue;
    op = { lado: virou, ent: i, pe: b.close, risco, alvo: p.alvo > 0 ? b.close + virou * p.alvo * risco : NaN };
  }
  return { trail, pos, ema, ops };
}

export default {
  name: 'UT Bot filtrado (tendencia + horario)',
  overlay: true,
  inputs: [
    { key: 'chave', label: 'Sensibilidade (Key Value: maior = menos sinais)', type: 'float', default: 2, min: 0.5, max: 10, step: 0.5 },
    { key: 'atr', label: 'Periodo do ATR', type: 'int', default: 10, min: 2, max: 100 },
    { key: 'tendencia', label: 'Filtro de tendencia (so entra a favor da media longa)', type: 'select', default: 'Ligado', options: ['Ligado', 'Desligado (original: vira a mao em todo sinal)'] },
    { key: 'media', label: 'Media longa (EMA)', type: 'int', default: 200, min: 20, max: 1000 },
    { key: 'incl', label: 'Media subindo/caindo nas ultimas N velas', type: 'int', default: 20, min: 1, max: 200 },
    { key: 'alvo', label: 'Alvo em R (0 = sai so na linha)', type: 'float', default: 0, min: 0, max: 10, step: 0.5 },
    { key: 'horario', label: 'Horario de entradas (WIN/WDO)', type: 'select', default: '09:15 as 17:00', options: ['09:15 as 17:00', 'Qualquer horario'] },
    { key: 'sinal', label: 'Sinais: grandes (seta e etiqueta) ou pequenos (marcador padrao)', type: 'select', default: 'Grandes', options: ['Grandes', 'Pequenos'] },
    { key: 'afastar', label: 'Sinais: distancia da vela (pixels)', type: 'int', default: 14, min: 2, max: 80 },
    { key: 'resumo', label: 'Mostrar resultado no grafico', type: 'select', default: 'Sim', options: ['Sim', 'Nao'] },
  ],
  outputs: [
    { key: 'compra', label: 'Linha UT (comprado)', kind: 'line', color: '#26a69a' },
    { key: 'venda', label: 'Linha UT (vendido)', kind: 'line', color: '#ef5350' },
    { key: 'ema', label: 'Media longa', kind: 'line', color: '#ffb300' },
  ],
  calc(bars, p) {
    const n = bars.length, vazio = { compra: [], venda: [], ema: [] };
    if (n < 3) return vazio;
    const A = qualAtivo(bars), hora = p.horario.startsWith('09') && A !== 'BIT';
    const q = { ...p, tendencia: p.tendencia.startsWith('Ligado') ? 'Ligado' : 'Desligado', iniMin: hora ? 9 * 60 + 15 : 0, fimEntMin: 17 * 60, fimMin: hora ? 18 * 60 : 0 };
    const { trail, pos, ema, ops } = sinais(bars, q);
    const markers = [], sinaisG = [], grande = p.sinal !== 'Pequenos';
    for (const o of ops) {
      const b = bars[o.ent], s = bars[o.saida], ganho = o.lado * (o.ps - o.pe) / o.risco;
      if (grande) {
        sinaisG.push({ time: b.time, p: o.lado > 0 ? b.low : b.high, acima: o.lado < 0, dist: p.afastar, cor: o.lado > 0 ? '#00c853' : '#ff1744', txt: o.lado > 0 ? 'COMPRA' : 'VENDA' });
        sinaisG.push({ time: s.time, p: o.lado > 0 ? s.high : s.low, acima: o.lado > 0, dist: p.afastar, cor: ganho > 0 ? '#00897b' : '#616161', txt: (ganho >= 0 ? '+' : '') + ganho.toFixed(1) + 'R' });
        continue;
      }
      markers.push({ time: b.time, position: o.lado > 0 ? 'belowBar' : 'aboveBar', shape: o.lado > 0 ? 'arrowUp' : 'arrowDown', color: o.lado > 0 ? '#26a69a' : '#ef5350', text: o.lado > 0 ? 'Compra' : 'Venda' });
      markers.push({ time: s.time, position: o.lado > 0 ? 'aboveBar' : 'belowBar', shape: 'circle', color: ganho > 0 ? '#26a69a' : '#9e9e9e', text: (ganho >= 0 ? '+' : '') + ganho.toFixed(1) + 'R' });
    }
    if (p.resumo === 'Sim' && ops.length) {
      const rs = ops.map((o) => o.lado * (o.ps - o.pe) / o.risco), g = rs.filter((r) => r > 0);
      const pf = g.reduce((a, b) => a + b, 0) / Math.max(1e-9, -rs.filter((r) => r <= 0).reduce((a, b) => a + b, 0));
      markers.push({ time: bars[n - 1].time, position: 'aboveBar', shape: 'square', color: '#90a4ae', text: `UT: ${ops.length} op, acerto ${Math.round(100 * g.length / ops.length)}%, fator ${pf.toFixed(2)}, total ${rs.reduce((a, b) => a + b, 0).toFixed(1)}R` });
    }
    markers.sort((a, b) => a.time - b.time);
    return {
      compra: trail.map((v, i) => (pos[i] > 0 ? v : NaN)),
      venda: trail.map((v, i) => (pos[i] < 0 ? v : NaN)),
      ema: q.tendencia === 'Ligado' ? ema : new Array(n).fill(NaN),
      markers,
      ...(grande ? { nos: { sinais: sinaisG } } : {}),
    };
  },
};
