// versao: 4
// Mesmo UT Bot, com a direcao pela inclinacao da VWAP ligada: feito para o grafico de 1 minuto.
// UT Bot (ATR trailing stop, credito HPotter) com filtros contra as entradas em correcao.
// Original: compra quando o preco cruza para cima da linha de stop ATR, vende quando cruza para baixo, sempre virando a mao.
// O problema: em cada correcao da tendencia ele vira contra ela. Aqui:
//  - Filtro de tendencia: so compra acima da media longa subindo, so vende abaixo dela caindo (sinal contra vira so "saida").
//  - Horario: sem entradas no comeco e no fim do pregao.
//  - Saida: na linha de stop ATR (a propria linha do UT Bot) ou no alvo em R (opcional).
// Leitura: triangulo = entrada, X = saida. A linha muda de cor com a direcao.
const TICK = { WIN: 5, WDO: 0.5, BIT: 20 };
function qualAtivo(bars) { const c = bars[bars.length - 1].close; return c < 20000 ? 'WDO' : c < 250000 ? 'WIN' : 'BIT'; }
const diaDe = (t) => new Date((t - 10800) * 1000).toISOString().slice(0, 10);
// delta (compra agressora - venda agressora) de cada vela, pelos negocios da B3 por preco (custom/fp)
export function deltaPorVela(bars, A, FP) {
  const n = bars.length, delta = new Array(n).fill(NaN), F = FP || globalThis.QT_FP, ped = globalThis.QT_FP_PEDIR || (globalThis.QT_FP_PEDIR = new Set());
  const dias = [...new Set(bars.map((b) => diaDe(b.time)))].slice(-12);
  for (const d of dias) {
    const D = F && F.ativos && F.ativos[A] && F.ativos[A][d];
    if (!D || !D.hp) { ped.add(A + '|' + d); continue; }
    let i = 0;
    for (let m = 0; m < D.t.length; m++) {
      const t = D.t[m], h = D.hp[m]; if (!h) continue;
      while (i < n - 1 && bars[i + 1].time <= t) i++;
      if (bars[i].time > t || diaDe(bars[i].time) !== d) continue;
      let dl = 0; for (let k = 0; 1 + 3 * k < h.length; k++) dl += h[1 + 3 * k] - h[2 + 3 * k];
      delta[i] = (Number.isFinite(delta[i]) ? delta[i] : 0) + dl;
    }
  }
  // ao vivo (MT5 ou Profit pelo mt5-sync/profit-ponte): lado real do agressor, sem o atraso da B3
  const V = globalThis.QT_VIVO && globalThis.QT_VIVO.ativos && globalThis.QT_VIVO.ativos[A];
  if (V && V.t && V.hp) {
    let i = 0; const feitos = new Set();
    for (let m = 0; m < V.t.length; m++) {
      const t = V.t[m], h = V.hp[m]; if (!h) continue;
      while (i < n - 1 && bars[i + 1].time <= t) i++;
      if (bars[i].time > t) continue;
      if (!feitos.has(i)) { feitos.add(i); delta[i] = 0; } // o ao vivo substitui a B3 nessa vela
      let dl = 0; for (let k = 0; 1 + 3 * k < h.length; k++) dl += h[1 + 3 * k] - h[2 + 3 * k];
      delta[i] += dl;
    }
  }
  return delta;
}
// Big Trades: as mesmas ordens grandes do indicador Big Trades (custom/bigtrades.json), para pesar no sinal
let BT = null;
async function carregarBT() { try { const r = await fetch(new URL('bigtrades.json', import.meta.url).href + '?t=' + Date.now(), { cache: 'no-store' }); if (r.ok) BT = await r.json(); } catch (e) { /* sem dados */ } }
if (typeof fetch !== 'undefined' && typeof window !== 'undefined') { await carregarBT(); setInterval(carregarBT, 60000); }
export function bigPorVela(bars, A, dados, minimo) { // saldo das ordens grandes por vela: compra - venda (contratos)
  const n = bars.length, saldo = new Array(n).fill(0), X = dados && (dados.ativos || dados)[A]; if (!X || !X.dias) return saldo;
  const t0 = bars[0].time;
  for (const d of Object.keys(X.dias)) for (const [t, , q, lado] of X.dias[d].lista || []) {
    if (q < minimo || t < t0) continue;
    let lo = 0, hi = n - 1; while (lo < hi) { const k = (lo + hi + 1) >> 1; if (bars[k].time <= t) lo = k; else hi = k - 1; }
    saldo[lo] += lado * q;
  }
  let ult = 0; for (const d of Object.keys(X.dias)) { const L = X.dias[d].lista || []; if (L.length) ult = Math.max(ult, L[L.length - 1][0]); }
  saldo.ate = ult; // depois disso a B3 ainda nao mandou as ordens: o filtro nao bloqueia
  return saldo;
}
// ordens grandes pelo fluxo ao vivo (MT5/Profit): agressao de X ou mais contratos num preco dentro do minuto
export function grandesAoVivo(bars, A, saldo, min) {
  const V = globalThis.QT_VIVO && globalThis.QT_VIVO.ativos && globalThis.QT_VIVO.ativos[A], n = bars.length;
  if (!V || !V.t || !V.hp) return false; let usou = false;
  for (let m = 0; m < V.t.length; m++) {
    const t = V.t[m], h = V.hp[m]; if (!h || t <= (saldo.ate || 0)) continue;
    let lo = 0, hi = n - 1; while (lo < hi) { const k = (lo + hi + 1) >> 1; if (bars[k].time <= t) lo = k; else hi = k - 1; }
    for (let x = 0; 1 + 3 * x < h.length; x++) { if (h[1 + 3 * x] >= min) saldo[lo] += h[1 + 3 * x]; if (h[2 + 3 * x] >= min) saldo[lo] -= h[2 + 3 * x]; }
    usou = true; saldo.ateVivo = Math.max(saldo.ateVivo || 0, t);
  }
  return usou;
}
// stop em pontos dentro da faixa [stopMin, stopMax]: fixo, ou pela estrutura (pula se maior, alarga se menor)
function ajustarRisco(p, risco) {
  if (p.stopFixo) return p.stopFixo;
  if (p.stopMax && risco > p.stopMax) return p.riscoModo === 'limitar' ? p.stopMax : NaN;
  if (p.stopMin && risco < p.stopMin) return p.stopMin;
  return risco;
}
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
  // VWAP do dia
  const vwap = new Array(n).fill(NaN); let pv = 0, vv = 0;
  for (let i = 0; i < n; i++) {
    const b = bars[i]; if (i && diaDe(b.time) !== diaDe(bars[i - 1].time)) { pv = 0; vv = 0; }
    const v = b.volume || b.vol || 1; pv += v * (b.high + b.low + b.close) / 3; vv += v; vwap[i] = pv / vv;
  }
  // absorcao: agressao forte de um lado (delta >= X) sem recompensa (o preco nao andou) e depois o outro lado agride forte
  const abs = new Array(n).fill(0), dl = p.delta || [], X = p.deltaMin || Infinity, tk = p.tick || 0;
  for (let i = 2; i < n && isFinite(X); i++) {
    if (!(Math.abs(dl[i]) >= X)) continue;
    const lado = dl[i] > 0 ? 1 : -1; if (lado * (bars[i].close - bars[i].open) <= 0) continue; // vela a favor de quem agrediu agora
    let forte = -1;
    for (let j = i - 1; j >= Math.max(0, i - p.janelaAbs); j--) if (-lado * dl[j] >= X) { forte = j; break; }
    if (forte < 0) continue;
    // sem recompensa: depois da agressao contraria o preco nao foi mais que 2 ticks alem do extremo dela
    const ext = lado > 0 ? bars[forte].low : bars[forte].high; let andou = false;
    for (let j = forte + 1; j < i; j++) if (lado > 0 ? bars[j].low < ext - 2 * tk : bars[j].high > ext + 2 * tk) andou = true;
    if (andou) continue;
    let st = ext; for (let j = forte; j <= i; j++) st = lado > 0 ? Math.min(st, bars[j].low) : Math.max(st, bars[j].high);
    abs[i] = lado; abs.stop = abs.stop || {}; abs.stop[i] = st - lado * tk;
  }
  // exaustao: agressao forte (delta >= X) leva o preco para fora (nova maxima/minima de N velas), o volume cai e o preco
  // volta para dentro da vela da agressao -> entrada contra a agressao (funciona melhor com gamma negativo)
  const exa = new Array(n).fill(0); exa.stop = {};
  for (let k = p.exJanela; k < n && isFinite(X) && p.exaustao; k++) {
    if (!(Math.abs(dl[k]) >= X)) continue;
    const lado = dl[k] > 0 ? 1 : -1; let fora = true;
    for (let j = k - p.exJanela; j < k; j++) if (lado > 0 ? bars[j].high >= bars[k].high : bars[j].low <= bars[k].low) { fora = false; break; }
    if (!fora) continue;
    if (p.exEstica && lado * (bars[k].close - vwap[k]) < p.exEstica * atr[k]) continue; // precisa estar esticado longe da VWAP
    const vk = bars[k].volume || bars[k].vol || 0, meio = (bars[k].open + bars[k].close) / 2;
    let ext = lado > 0 ? bars[k].high : bars[k].low;
    for (let i = k + 1; i <= Math.min(n - 1, k + p.exVelas); i++) {
      const b = bars[i], v = b.volume || b.vol || 0;
      ext = lado > 0 ? Math.max(ext, b.high) : Math.min(ext, b.low);
      if (Number.isFinite(dl[i]) && lado * dl[i] >= X) break; // a agressao continuou: aceitacao, nao e exaustao
      if (v <= vk * p.exVol && (lado > 0 ? b.close < meio : b.close > meio)) { if (!exa[i]) { exa[i] = -lado; exa.stop[i] = ext + lado * tk; } break; }
    }
  }
  // agressao sem deslocamento: delta forte e o preco nao andou mais que 2 ticks alem da vela nas proximas K velas
  const semDesl = [];
  for (let i = 0; i < n - 1 && isFinite(X); i++) {
    if (!(Math.abs(dl[i]) >= X)) continue;
    const lado = dl[i] > 0 ? 1 : -1, ext = lado > 0 ? bars[i].high : bars[i].low; let andou = false;
    for (let j = i + 1; j <= Math.min(n - 1, i + p.janelaDesl); j++) if (lado > 0 ? bars[j].high > ext + 2 * tk : bars[j].low < ext - 2 * tk) andou = true;
    if (!andou && i + p.janelaDesl <= n - 1) semDesl.push({ i, lado, d: dl[i] });
  }
  // entradas e saidas
  const ops = []; let op = null;
  const fim = (i, preco, motivo) => { op.saida = i; op.ps = preco; op.motivo = motivo; ops.push(op); op = null; };
  for (let i = 1; i < n; i++) {
    const b = bars[i], virou = pos[i] !== pos[i - 1] ? pos[i] : 0;
    if (op) { // saida: stop na linha (fechamento do outro lado), alvo em R, sinal contrario, fim do dia
      const m = minutoBR(b.time), novoDia = minutoBR(bars[i - 1].time) > m;
      if (novoDia) { fim(i - 1, bars[i - 1].close, 'dia'); }
      else if (op.stop != null && (op.lado > 0 ? b.low <= op.stop : b.high >= op.stop)) fim(i, op.stop, 'stop');
      else if (op.alvo === op.alvo && (op.lado > 0 ? b.high >= op.alvo : b.low <= op.alvo)) fim(i, op.alvo, 'alvo');
      else if (virou === -op.lado && !op.tipo && !p.soAlvoStop) fim(i, b.close, 'linha');
      else if (p.fimMin && m >= p.fimMin) fim(i, b.close, 'dia');
    }
    if (op) continue;
    const m = minutoBR(b.time);
    if (exa[i] && !(p.gammaNeg && p.flip && !(bars[i].close < p.flip))) { // exaustao (com gamma negativo, quando o flip e conhecido)
      if (!p.iniMin || (m >= p.iniMin && m < p.fimEntMin)) {
        let st = exa.stop[i]; let risco = Math.abs(b.close - st); { const r0 = risco; risco = ajustarRisco(p, risco); if (!(risco > 0)) continue; if (risco !== r0) st = b.close + (st > b.close ? 1 : -1) * risco; }
        if (risco > 0) { op = { lado: exa[i], ent: i, pe: b.close, risco, stop: st, alvo: b.close + exa[i] * p.alvoAbs * risco, tipo: 'exa' }; continue; }
      }
    }
    if (abs[i] && p.absorcao) { // entrada de absorcao: stop alem do extremo da agressao, alvo em R
      if (p.iniMin && (m < p.iniMin || m >= p.fimEntMin)) continue;
      const incV = p.vwapIncl ? Math.sign(vwap[i] - vwap[Math.max(0, i - p.vwapIncl)]) : 0;
      const aFavor = p.vwapIncl ? abs[i] === incV : (abs[i] > 0 ? b.close >= vwap[i] : b.close <= vwap[i]);
      const longe = Math.abs(b.close - vwap[i]) >= (p.rejDist || Infinity) * atr[i] && (abs[i] > 0 ? b.close < vwap[i] : b.close > vwap[i]);
      if (p.absVwap && !aFavor && !longe) continue; // contra a VWAP so como rejeicao longe dela
      let st = abs.stop[i]; let risco = Math.abs(b.close - st); { const r0 = risco; risco = ajustarRisco(p, risco); if (!(risco > 0)) continue; if (risco !== r0) st = b.close + (st > b.close ? 1 : -1) * risco; }
      if (risco > 0) { op = { lado: abs[i], ent: i, pe: b.close, risco, stop: st, alvo: b.close + abs[i] * p.alvoAbs * risco, tipo: 'abs' }; continue; }
    }
    let reent = 0;
    if (!virou && p.reentrada && pos[i] && i > 0) { // reentrada: a favor da linha, o preco recua ate perto dela e a vela volta a favor
      const d = pos[i], perto = p.reentrada * atr[i], b0 = bars[i];
      const tocou = d > 0 ? b0.low <= trail[i] + perto : b0.high >= trail[i] - perto;
      if (tocou && d * (b0.close - b0.open) > 0 && d * (b0.close - bars[i - 1].close) > 0) reent = d;
    }
    if (!virou && !reent) continue;
    const dir = virou || reent;
    if (p.iniMin && (m < p.iniMin || m >= p.fimEntMin)) continue;
    if (p.tendencia === 'Ligado') {
      const sobe = b.close > ema[i] && ema[i] > ema[Math.max(0, i - p.incl)];
      const desce = b.close < ema[i] && ema[i] < ema[Math.max(0, i - p.incl)];
      if (dir > 0 ? !sobe : !desce) continue;
    }
    if (p.vwap && (dir > 0 ? b.close < vwap[i] : b.close > vwap[i])) continue;
    if (p.vwapIncl && dir !== Math.sign(vwap[i] - vwap[Math.max(0, i - p.vwapIncl)])) continue; // VWAP subindo: so compra; caindo: so venda
    if (p.soComDelta && !Number.isFinite(dl[i])) continue;
    if (p.bt && bars[i].time <= Math.max(p.bt.ate || Infinity, p.bt.ateVivo || 0)) { // Big Trades a favor nas ultimas velas (ordens grandes do lado do sinal maiores que do outro lado)
      let sd = 0; for (let j = Math.max(0, i - p.btJanela); j <= i; j++) sd += p.bt[j];
      if (dir * sd < 0 || (p.btExigir && dir * sd <= 0)) continue;
    }
    if (p.confDelta) { // peso do fluxo: agressor forte (delta >= X) a favor nas ultimas velas e pouco volume contra
      let a = 0, contra = 0, tem = false;
      for (let j = Math.max(0, i - p.confJanela); j <= i; j++) if (Number.isFinite(dl[j])) { tem = true; a = Math.max(a, dir * dl[j]); contra = Math.max(contra, -dir * dl[j]); }
      if (tem && (!(a >= X) || contra >= X)) continue; // sem delta ainda (B3 atrasada): nao bloqueia
    }
    let risco = Math.abs(b.close - trail[i]);
    if (!(risco > 0)) continue;
    risco = ajustarRisco(p, risco); if (!(risco > 0)) continue;
    op = { lado: dir, ent: i, pe: b.close, risco, stop: p.stopFixo || p.stopMax || p.stopMin ? b.close - dir * risco : null, alvo: p.alvo > 0 ? b.close + dir * p.alvo * risco : NaN };
  }
  return { trail, pos, ema, ops, vwap, semDesl, aberta: op };
}

export default {
  name: 'UT Bot 1min + direcao pela VWAP',
  overlay: true,
  inputs: [
    { key: 'chave', label: 'Sensibilidade (Key Value: maior = menos sinais)', type: 'float', default: 2, min: 0.5, max: 10, step: 0.5 },
    { key: 'atr', label: 'Periodo do ATR', type: 'int', default: 10, min: 2, max: 100 },
    { key: 'tendencia', label: 'Filtro de tendencia (so entra a favor da media longa)', type: 'select', default: 'Ligado', options: ['Ligado', 'Desligado (original: vira a mao em todo sinal)'] },
    { key: 'media', label: 'Media longa (EMA)', type: 'int', default: 200, min: 20, max: 1000 },
    { key: 'incl', label: 'Media subindo/caindo nas ultimas N velas', type: 'int', default: 20, min: 1, max: 200 },
    { key: 'reentrada', label: 'Reentrada: a favor da linha, no recuo ate X ATR dela (0 = so na virada)', type: 'float', default: 0.5, min: 0, max: 3, step: 0.1 },
    { key: 'vwap', label: 'Filtro VWAP: compra so acima, venda so abaixo', type: 'select', default: 'Ligado', options: ['Ligado', 'Desligado'] },
    { key: 'vwapDir', label: 'Direcao pela VWAP: subindo so compra, caindo so venda', type: 'select', default: 'Ligado', options: ['Ligado', 'Desligado'] },
    { key: 'vwapMin', label: 'Direcao pela VWAP: inclinacao nos ultimos N minutos', type: 'int', default: 30, min: 5, max: 240 },
    { key: 'rejeicao', label: 'Rejeicao longe da VWAP: absorcao contra a VWAP so a X ATR dela (0 = desligado)', type: 'float', default: 0, min: 0, max: 10, step: 0.5 },
    { key: 'conf', label: 'Peso do fluxo: so entra com agressor forte a favor (delta) e pouco contra', type: 'select', default: 'Ligado', options: ['Ligado', 'Desligado'] },
    { key: 'confJanela', label: 'Peso do fluxo: olhar as ultimas N velas', type: 'int', default: 3, min: 0, max: 20 },
    { key: 'absorcao', label: 'Sinal de absorcao (agressao forte sem recompensa e o outro lado responde)', type: 'select', default: 'Ligado', options: ['Ligado', 'Desligado'] },
    { key: 'deltaWIN', label: 'Delta forte no WIN (contratos por vela)', type: 'int', default: 7000, min: 100 },
    { key: 'deltaWDO', label: 'Delta forte no WDO (contratos por vela)', type: 'int', default: 2000, min: 50 },
    { key: 'janelaAbs', label: 'Absorcao: a agressao contraria nas ultimas N velas', type: 'int', default: 5, min: 1, max: 30 },
    { key: 'alvoAbs', label: 'Absorcao: alvo em R (stop alem do extremo da agressao)', type: 'float', default: 3, min: 1, max: 10, step: 0.5 },
    { key: 'big', label: 'Peso Big Trades: so entra com ordens grandes a favor nas ultimas N velas', type: 'select', default: 'Ligado', options: ['Ligado', 'Desligado'] },
    { key: 'btJanela', label: 'Peso Big Trades: ultimas N velas', type: 'int', default: 10, min: 1, max: 60 },
    { key: 'btWIN', label: 'Peso Big Trades: ordem grande no WIN (contratos)', type: 'int', default: 1000, min: 10 },
    { key: 'btWDO', label: 'Peso Big Trades: ordem grande no WDO (contratos)', type: 'int', default: 600, min: 10 },
    { key: 'vivoWIN', label: 'Peso Big Trades ao vivo (MT5/Profit): agressao no mesmo preco no minuto, WIN', type: 'int', default: 3000, min: 10 },
    { key: 'vivoWDO', label: 'Peso Big Trades ao vivo (MT5/Profit): agressao no mesmo preco no minuto, WDO', type: 'int', default: 1000, min: 10 },
    { key: 'semDesl', label: 'Marcar agressao forte sem deslocamento (delta sem resultado)', type: 'select', default: 'Nao', options: ['Sim', 'Nao'] },
    { key: 'janelaDesl', label: 'Sem deslocamento: o preco nao passou da vela em N velas', type: 'int', default: 3, min: 1, max: 20 },
    { key: 'exaustao', label: 'Exaustao (teste): agressao leva para fora, volume cai e volta -> entra contra (so com gamma negativo)', type: 'select', default: 'Desligado', options: ['Ligado', 'Desligado'] },
    { key: 'exJanela', label: 'Exaustao: nova maxima/minima de N velas', type: 'int', default: 10, min: 2, max: 60 },
    { key: 'exVelas', label: 'Exaustao: voltar em ate N velas', type: 'int', default: 3, min: 1, max: 20 },
    { key: 'exVol', label: 'Exaustao: volume caiu para ate X vezes o da agressao', type: 'float', default: 0.5, min: 0.1, max: 1.5, step: 0.1 },
    { key: 'saida', label: 'Saida: so no alvo ou no stop (3 para 1 real) ou tambem na virada da linha', type: 'select', default: 'So alvo ou stop', options: ['So alvo ou stop', 'Tambem na virada da linha'] },
    { key: 'stopModo', label: 'Stop', type: 'select', default: 'Fixo', options: ['Fixo', 'Pela estrutura (pula se passar do maximo)', 'Pela estrutura (corta no maximo)', 'Livre (linha do UT)'] },
    { key: 'stopFixoWIN', label: 'Stop fixo WIN (pontos; 250 = R$ 50 por contrato)', type: 'float', default: 250, min: 5, max: 3000, step: 5 },
    { key: 'stopMinWIN', label: 'Stop pela estrutura WIN: minimo (pontos)', type: 'float', default: 200, min: 0, max: 3000, step: 5 },
    { key: 'stopMaxWIN', label: 'Stop pela estrutura WIN: maximo (pontos)', type: 'float', default: 250, min: 5, max: 3000, step: 5 },
    { key: 'stopFixoWDO', label: 'Stop fixo WDO (pontos; 0 = pela estrutura sem limite)', type: 'float', default: 0, min: 0, max: 100, step: 0.5 },
    { key: 'stopMaxWDO', label: 'Stop pela estrutura WDO: maximo (pontos; 0 = sem limite)', type: 'float', default: 0, min: 0, max: 100, step: 0.5 },
    { key: 'alvo', label: 'Alvo em R (0 = sai so na linha)', type: 'float', default: 3, min: 0, max: 10, step: 0.5 },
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
    const delta = A === 'BIT' ? [] : deltaPorVela(bars, A), temDelta = delta.some(Number.isFinite);
    q.delta = delta; q.tick = TICK[A]; q.deltaMin = A === 'WDO' ? p.deltaWDO : p.deltaWIN;
    q.vwap = p.vwap === 'Ligado'; q.absVwap = q.vwap; q.absorcao = p.absorcao === 'Ligado' && temDelta; q.confDelta = p.conf === 'Ligado' && temDelta;
    if (p.big === 'Ligado' && BT && A !== 'BIT') { const sb = bigPorVela(bars, A, BT, A === 'WDO' ? p.btWDO : p.btWIN); grandesAoVivo(bars, A, sb, A === 'WDO' ? p.vivoWDO : p.vivoWIN); if (sb.some((x) => x)) { q.bt = sb; q.btExigir = true; } }
    const tfMin = n > 1 ? Math.max(1, Math.round((bars[n - 1].time - bars[n - 2].time) / 60)) : 1;
    q.vwapIncl = p.vwapDir === 'Ligado' ? Math.max(1, Math.round(p.vwapMin / tfMin)) : 0; q.rejDist = p.rejeicao > 0 ? p.rejeicao : 0;
    q.exaustao = p.exaustao === 'Ligado' && temDelta;
    q.alvoAbs = p.alvo > 0 ? p.alvo : p.alvoAbs; q.soAlvoStop = p.saida === 'So alvo ou stop' && p.alvo > 0;
    q.stopFixo = 0; q.stopMin = 0; q.stopMax = 0; q.riscoModo = String(p.stopModo).includes('corta') ? 'limitar' : 'pular';
    if (A === 'WIN') { if (p.stopModo === 'Fixo') q.stopFixo = p.stopFixoWIN; else if (String(p.stopModo).startsWith('Pela')) { q.stopMin = p.stopMinWIN; q.stopMax = p.stopMaxWIN; } }
    else if (A === 'WDO') { if (p.stopModo === 'Fixo' && p.stopFixoWDO > 0) q.stopFixo = p.stopFixoWDO; else if (String(p.stopModo).startsWith('Pela') && p.stopMaxWDO > 0) q.stopMax = p.stopMaxWDO; } q.gammaNeg = true;
    { const G = BT && (BT.ativos || BT)[A] && (BT.ativos || BT)[A].gexHist, d = diaDe(bars[n - 1].time); let k0 = ''; // flip do gamma (ultimo dia antes de hoje)
      for (const k of Object.keys(G || {})) if (k < d && k > k0 && G[k].flip) k0 = k; q.flip = k0 ? G[k0].flip : null; }
    const { trail, pos, ema, ops, semDesl, aberta } = sinais(bars, q);
    const markers = [], sinaisG = [], grande = p.sinal !== 'Pequenos';
    for (const o of ops) {
      const b = bars[o.ent], s = bars[o.saida], ganho = o.lado * (o.ps - o.pe) / o.risco;
      if (grande) {
        sinaisG.push({ time: b.time, p: o.lado > 0 ? b.low : b.high, acima: o.lado < 0, dist: p.afastar, cor: o.lado > 0 ? '#00c853' : '#ff1744', txt: (o.lado > 0 ? 'COMPRA' : 'VENDA') + (o.tipo === 'abs' ? ' ABS' : o.tipo === 'exa' ? ' EXAUST' : '') });
        sinaisG.push({ time: s.time, p: o.lado > 0 ? s.high : s.low, acima: o.lado > 0, dist: p.afastar, cor: ganho > 0 ? '#00897b' : '#616161', txt: (ganho >= 0 ? '+' : '') + ganho.toFixed(1) + 'R' });
        continue;
      }
      markers.push({ time: b.time, position: o.lado > 0 ? 'belowBar' : 'aboveBar', shape: o.lado > 0 ? 'arrowUp' : 'arrowDown', color: o.lado > 0 ? '#26a69a' : '#ef5350', text: o.lado > 0 ? 'Compra' : 'Venda' });
      markers.push({ time: s.time, position: o.lado > 0 ? 'aboveBar' : 'belowBar', shape: 'circle', color: ganho > 0 ? '#26a69a' : '#9e9e9e', text: (ganho >= 0 ? '+' : '') + ganho.toFixed(1) + 'R' });
    }
    // operacao aberta agora: a entrada aparece na hora (antes so aparecia depois do alvo ou do stop)
    const nomeSinal = (o) => (o.lado > 0 ? 'COMPRA' : 'VENDA') + (o.tipo === 'abs' ? ' ABS' : o.tipo === 'exa' ? ' EXAUST' : '');
    const entradas = new Set(ops.map((o) => bars[o.ent].time));
    if (aberta) {
      const b = bars[aberta.ent]; entradas.add(b.time);
      if (grande) sinaisG.push({ time: b.time, p: aberta.lado > 0 ? b.low : b.high, acima: aberta.lado < 0, dist: p.afastar, cor: aberta.lado > 0 ? '#00c853' : '#ff1744', txt: nomeSinal(aberta) });
      else markers.push({ time: b.time, position: aberta.lado > 0 ? 'belowBar' : 'aboveBar', shape: aberta.lado > 0 ? 'arrowUp' : 'arrowDown', color: aberta.lado > 0 ? '#26a69a' : '#ef5350', text: aberta.lado > 0 ? 'Compra' : 'Venda' });
    }
    // sinal travado: se as condicoes valeram em algum momento da vela, a marca fica (mesmo que a vela feche diferente)
    if (typeof window !== 'undefined') {
      const memo = (globalThis.QT_UT_MEMO ||= {}), chave = 'ut1|' + A + '|' + (n > 1 ? bars[n - 1].time - bars[n - 2].time : 0);
      const L = (memo[chave] ||= []), ultT = bars[n - 1].time;
      if (aberta && aberta.ent === n - 1 && !L.some((x) => x.time === ultT)) L.push({ time: ultT, lado: aberta.lado, txt: nomeSinal(aberta) });
      for (const x of L) {
        if (entradas.has(x.time)) continue;
        const k = bars.findIndex((b) => b.time === x.time); if (k < 0) continue;
        const fechou = k < n - 1, b = bars[k];
        if (fechou) continue; // vela fechou sem confirmar: nao desenha (poluia o grafico)
        if (grande) sinaisG.push({ time: x.time, p: x.lado > 0 ? b.low : b.high, acima: x.lado < 0, dist: p.afastar, cor: fechou ? '#757575' : x.lado > 0 ? '#00c853' : '#ff1744', txt: x.txt + (fechou ? ' (vela fechou sem confirmar)' : '') });
        else markers.push({ time: x.time, position: x.lado > 0 ? 'belowBar' : 'aboveBar', shape: x.lado > 0 ? 'arrowUp' : 'arrowDown', color: fechou ? '#757575' : x.lado > 0 ? '#26a69a' : '#ef5350', text: fechou ? 'nao confirmou' : x.txt });
      }
      if (L.length > 200) L.splice(0, L.length - 200);
    }
    if (p.semDesl === 'Sim') for (const x of semDesl) { // vendedor forte sem resultado = absorvido em baixo (e o contrario)
      const b = bars[x.i], k = Math.abs(x.d) >= 10000 ? Math.round(x.d / 1000) + 'k' : (x.d / 1000).toFixed(1) + 'k';
      if (grande) sinaisG.push({ time: b.time, p: x.lado > 0 ? b.high : b.low, acima: x.lado > 0, dist: 6, pequeno: true, cor: x.lado > 0 ? 'rgba(0,230,118,0.9)' : 'rgba(255,82,82,0.9)', txt: (x.d > 0 ? '+' : '') + k });
      else markers.push({ time: b.time, position: x.lado > 0 ? 'aboveBar' : 'belowBar', shape: 'circle', color: x.lado > 0 ? '#00c853' : '#ff1744', text: 'Δ' + k + ' s/desl' });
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
