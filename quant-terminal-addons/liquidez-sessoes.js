// versao: 1
// LIQUIDEZ DAS SESSOES + SWEEP — mapeia onde estao os stops (liquidez) e segue o movimento depois que ela e varrida.
// Zonas de liquidez (pontos fortes):
//  - Maxima e minima de cada sessao (horario de Nova York): ASIA 18h-3h, LONDRES 3h-9h30, NOVA YORK 9h30-16h.
//    Cada nivel nasce quando a sessao fecha e fica ativo ate ser varrido (linha some depois do sweep).
//  - Maxima e minima do dia anterior (PDH / PDL).
//  - Topos iguais (EQH) e fundos iguais (EQL): 2 ou mais pivos no mesmo preco (dentro da tolerancia) = stops
//    empilhados. Faixa amarela -> laranja -> vermelha conforme o numero de toques.
// Sweep = o pavio passa do nivel (pega os stops) e a vela FECHA de volta para dentro.
// Modos de sinal:
//  - "Reversao confirmada" (padrao): depois do sweep, espera o deslocamento: uma vela fechar alem da vela do sweep
//    (abaixo da minima dela no sweep de topo; acima da maxima no sweep de fundo) em ate N velas. Entra a favor da
//    virada. Stop: alem do pavio do sweep. Alvo: a proxima zona de liquidez do outro lado.
//  - "Na vela do sweep": sinal ja no fechamento da vela que varreu e voltou (mais cedo, mais falso).
//  - "Rompimento aceito": o preco fecha alem do nivel e a vela seguinte NAO volta: segue o rompimento.
// Leitura de contexto, nao garantia: confira com delta, GEX e o horario (os sweeps do inicio de Londres e de NY
// costumam ser os mais limpos).
function horaNY(t) { // horario de verao: 2o domingo de marco ate o 1o domingo de novembro
  const ms = t * 1000, ano = new Date(ms).getUTCFullYear(), dom = (mes, k) => { const d = new Date(Date.UTC(ano, mes, 1)); return Date.UTC(ano, mes, 1 + (7 - d.getUTCDay()) % 7 + 7 * (k - 1)); };
  const off = ms >= dom(2, 2) + 7 * 3600e3 && ms < dom(10, 1) + 6 * 3600e3 ? -4 : -5, d = new Date(ms + off * 3600e3);
  return { h: d.getUTCHours() + d.getUTCMinutes() / 60, dia: Math.floor((ms + off * 3600e3) / 864e5) };
}
// sessao e "dia de negociacao" (a Asia das 18h pertence ao dia seguinte, como na CME)
function sessao(t) {
  const { h, dia } = horaNY(t);
  if (h >= 18) return { s: 'ASIA', d: dia + 1 };
  if (h < 3) return { s: 'ASIA', d: dia };
  if (h < 9.5) return { s: 'LONDRES', d: dia };
  if (h < 16) return { s: 'NY', d: dia };
  return { s: 'POS', d: dia };
}
const COR = { ASIA: '#ab47bc', LONDRES: '#29b6f6', NY: '#ffca28', PD: '#eceff1' };
const NOME = { ASIA: 'Asia', LONDRES: 'Londres', NY: 'NY', PD: 'dia ant.' };
function tickDe(bars) { // menor diferenca de preco entre velas (o tick do ativo)
  let m = Infinity; for (let i = Math.max(1, bars.length - 300); i < bars.length; i++) for (const v of [bars[i].close - bars[i - 1].close, bars[i].high - bars[i].low]) { const a = Math.abs(v); if (a > 1e-9 && a < m) m = a; }
  return isFinite(m) ? m : 0.25;
}

export default {
  name: 'Liquidez das sessoes + sweep (Asia, Londres, NY)',
  overlay: true,
  noAutoscale: true,
  inputs: [
    { key: 'modo', label: 'Sinal', type: 'select', default: 'Reversao confirmada (sweep + deslocamento)', options: ['Reversao confirmada (sweep + deslocamento)', 'Na vela do sweep', 'Rompimento aceito (segue o rompimento)', 'Sem sinais (so as zonas)'] },
    { key: 'sessoes', label: 'Niveis das sessoes', type: 'select', default: 'Asia, Londres e NY', options: ['Asia, Londres e NY', 'Asia e Londres', 'So NY'] },
    { key: 'pd', label: 'Maxima/minima do dia anterior', type: 'select', default: 'Sim', options: ['Sim', 'Nao'] },
    { key: 'eq', label: 'Topos/fundos iguais (EQH/EQL)', type: 'select', default: 'Sim', options: ['Sim', 'Nao'] },
    { key: 'maxEq', label: 'Iguais: mostrar as N mais perto do preco', type: 'int', default: 6, min: 1, max: 40 },
    { key: 'piv', label: 'Pivo: velas de cada lado', type: 'int', default: 5, min: 2, max: 30 },
    { key: 'tolEq', label: 'Iguais: tolerancia (% do range medio da vela)', type: 'int', default: 30, min: 5, max: 200 },
    { key: 'minTicks', label: 'Sweep: passar pelo menos X ticks do nivel', type: 'int', default: 2, min: 1, max: 200 },
    { key: 'confirmar', label: 'Reversao: deslocamento em ate N velas depois do sweep', type: 'int', default: 5, min: 1, max: 30 },
    { key: 'janelaSinal', label: 'So sinais nas sessoes', type: 'select', default: 'Londres e NY', options: ['Todas', 'Londres e NY', 'So NY'] },
    { key: 'maxDia', label: 'No maximo N sinais por dia', type: 'int', default: 4, min: 1, max: 30 },
    { key: 'dias', label: 'Mostrar os ultimos N dias', type: 'int', default: 2, min: 1, max: 10 },
    { key: 'nomes', label: 'Nome nos niveis', type: 'select', default: 'Sim', options: ['Sim', 'Nao'] },
  ],
  outputs: [
    { key: 'asiaH', label: 'Asia maxima', kind: 'line', color: COR.ASIA, lineWidth: 2 },
    { key: 'asiaL', label: 'Asia minima', kind: 'line', color: COR.ASIA, lineWidth: 2 },
    { key: 'lonH', label: 'Londres maxima', kind: 'line', color: COR.LONDRES, lineWidth: 2 },
    { key: 'lonL', label: 'Londres minima', kind: 'line', color: COR.LONDRES, lineWidth: 2 },
    { key: 'nyH', label: 'NY maxima', kind: 'line', color: COR.NY, lineWidth: 2 },
    { key: 'nyL', label: 'NY minima', kind: 'line', color: COR.NY, lineWidth: 2 },
    { key: 'pdH', label: 'Dia anterior maxima', kind: 'line', color: COR.PD, lineWidth: 1 },
    { key: 'pdL', label: 'Dia anterior minima', kind: 'line', color: COR.PD, lineWidth: 1 },
  ],
  calc(bars, p) {
    const nB = bars.length, chave = nB + '|' + (nB ? bars[0].time + '|' + bars[nB - 1].time + '|' + bars[nB - 1].high + '|' + bars[nB - 1].low : '') + '|' + JSON.stringify(p), M = globalThis.__liqMemo;
    if (M && M.chave === chave) return M.r;
    const r = calcular(bars, p); globalThis.__liqMemo = { chave, r }; return r;
  },
};

function calcular(bars, p) {
  const n = bars.length, out = {};
  for (const o of ['asiaH', 'asiaL', 'lonH', 'lonL', 'nyH', 'nyL', 'pdH', 'pdL']) out[o] = new Array(n).fill(NaN);
  const sinais = [], linhas = [], zonas = [];
  out.nos = { sinais, linhas, zonas };
  if (n < 20) return out;
  const tick = tickDe(bars), minPassa = p.minTicks * tick;
  const rngs = bars.slice(-500).map((b) => b.high - b.low).sort((a, b) => a - b), rMed = rngs[Math.floor(rngs.length / 2)] || tick;
  const usar = { ASIA: p.sessoes !== 'So NY', LONDRES: p.sessoes !== 'So NY', NY: p.sessoes !== 'Asia e Londres' };
  const ss = bars.map((b) => sessao(b.time));
  const dMostrar = ss[n - 1].d - p.dias + 1;
  const okSinal = (s) => p.janelaSinal === 'Todas' || (p.janelaSinal === 'So NY' ? s === 'NY' : s === 'LONDRES' || s === 'NY');

  // niveis ativos: { tipo:'H'|'L', p, nome, chave (output), f, de, ate, varrido }
  const ativos = [], todos = [];
  const novoNivel = (tipo, preco, nome, chaveOut, f, i) => { const L = { tipo, p: preco, nome, out: chaveOut, f, de: i, ate: null }; ativos.push(L); todos.push(L); return L; };
  // sessao corrente acumulando
  let atual = null, dia = null; const diaHL = {};
  // pivos para EQH/EQL
  const k = p.piv, pivH = [], pivL = [];
  const tolEq = rMed * p.tolEq / 100;
  // sweeps esperando confirmacao
  let pend = [];
  const sinaisDia = {};
  const alvoDe = (dir, preco) => { // proxima liquidez do outro lado
    let m = null; for (const L of ativos) if (L.ate == null && (dir > 0 ? L.tipo === 'H' && L.p > preco : L.tipo === 'L' && L.p < preco) && (!m || Math.abs(L.p - preco) < Math.abs(m.p - preco))) m = L; return m;
  };
  const sinal = (i, dir, preco, stop, txt, base) => {
    const d = ss[i].d; if (d < dMostrar || !okSinal(ss[i].s)) return;
    if ((sinaisDia[d] = (sinaisDia[d] || 0) + 1) > p.maxDia) return;
    const alvo = alvoDe(dir, preco), r = Math.abs(preco - stop);
    const a = alvo ? ` alvo ${fmt(alvo.p, tick)} (${alvo.nome})` : r > 0 ? ` alvo ${fmt(preco + dir * 2 * r, tick)} (2R)` : '';
    sinais.push({ time: bars[i].time, p: dir > 0 ? bars[i].low : bars[i].high, acima: dir < 0, txt: `${dir > 0 ? 'COMPRA' : 'VENDE'} ${txt}`, cor: dir > 0 ? '#00c853' : '#ff1744' });
    sinais.push({ time: bars[i].time, p: dir > 0 ? bars[i].low : bars[i].high, acima: dir > 0, txt: `stop ${fmt(stop, tick)}${a}`, cor: '#b0bec5', pequeno: true, dist: 4 });
    void base;
  };

  for (let i = 0; i < n; i++) {
    const b = bars[i], S = ss[i];
    // 1) fecha sessao/dia e cria os niveis
    if (!atual || atual.s !== S.s || atual.d !== S.d) {
      if (atual && usar[atual.s]) {
        const pre = { ASIA: 'asia', LONDRES: 'lon', NY: 'ny' }[atual.s];
        novoNivel('H', atual.h, NOME[atual.s] + ' max', pre + 'H', 1, i);
        novoNivel('L', atual.l, NOME[atual.s] + ' min', pre + 'L', 1, i);
      }
      atual = S.s === 'POS' ? null : { s: S.s, d: S.d, h: -Infinity, l: Infinity };
    }
    if (dia !== S.d) {
      if (dia !== null && diaHL[dia] && p.pd === 'Sim') { novoNivel('H', diaHL[dia].h, 'Dia ant. max', 'pdH', 1, i); novoNivel('L', diaHL[dia].l, 'Dia ant. min', 'pdL', 1, i); }
      dia = S.d;
    }
    const D = diaHL[S.d] || (diaHL[S.d] = { h: -Infinity, l: Infinity }); D.h = Math.max(D.h, b.high); D.l = Math.min(D.l, b.low);
    if (atual) { atual.h = Math.max(atual.h, b.high); atual.l = Math.min(atual.l, b.low); }

    // 2) pivo confirmado na vela i-k -> topos/fundos iguais
    if (p.eq === 'Sim' && i >= 2 * k) {
      const j = i - k, bj = bars[j]; let topo = true, fundo = true;
      for (let m = j - k; m <= j + k; m++) { if (m === j) continue; if (bars[m].high >= bj.high) topo = false; if (bars[m].low <= bj.low) fundo = false; }
      const juntar = (lista, preco, tipo) => {
        const g = lista.find((x) => x.L.ate == null && Math.abs(x.p - preco) <= tolEq);
        if (g) { g.toques++; g.p = tipo === 'H' ? Math.max(g.p, preco) : Math.min(g.p, preco); g.L.p = g.p; g.L.f = Math.min(1, 0.35 + 0.25 * (g.toques - 1)); g.L.nome = (tipo === 'H' ? 'EQH' : 'EQL') + ' x' + g.toques; if (g.toques === 2) { ativos.push(g.L); todos.push(g.L); } }
        else lista.push({ p: preco, toques: 1, L: { tipo, p: preco, nome: '', out: null, f: 0.35, de: j, ate: null, eq: true } });
      };
      if (topo) juntar(pivH, bj.high, 'H');
      if (fundo) juntar(pivL, bj.low, 'L');
    }

    // 3) sweeps confirmando (modo reversao)
    if (pend.length) {
      const fica = [];
      for (const w of pend) {
        if (i - w.i > p.confirmar) continue;
        if (w.dir < 0 ? b.close < w.ref : b.close > w.ref) sinal(i, w.dir, b.close, w.stop, `sweep ${w.nome}`, w);
        else if (w.dir < 0 ? b.high > w.stop : b.low < w.stop) continue; // fez nova maxima/minima: sweep falhou
        else fica.push(w);
      }
      pend = fica;
    }

    // 4) niveis ativos: sweep ou rompimento nesta vela
    for (const L of ativos) {
      if (L.ate != null || L.de >= i) continue;
      const passouH = L.tipo === 'H' && b.high >= L.p + minPassa, passouL = L.tipo === 'L' && b.low <= L.p - minPassa;
      if (!passouH && !passouL) continue;
      const voltou = L.tipo === 'H' ? b.close < L.p : b.close > L.p;
      L.ate = i; // nivel consumido (a linha termina aqui)
      const forte = L.f >= 0.6;
      if (p.modo.startsWith('Sem') || !forte) continue;
      const dir = L.tipo === 'H' ? -1 : 1;
      if (voltou && p.modo.startsWith('Reversao')) pend.push({ i, dir, ref: dir < 0 ? b.low : b.high, stop: dir < 0 ? b.high + tick : b.low - tick, nome: L.nome });
      else if (voltou && p.modo.startsWith('Na vela')) sinal(i, dir, b.close, dir < 0 ? b.high + tick : b.low - tick, `sweep ${L.nome}`, L);
      else if (!voltou && p.modo.startsWith('Rompimento') && i + 1 < n) {
        const nx = bars[i + 1], seg = L.tipo === 'H' ? nx.low > L.p : nx.high < L.p; // a vela seguinte nao voltou ao nivel
        if (seg) sinal(i + 1, -dir, nx.close, L.p + dir * 2 * tick, `rompeu ${L.nome}`, L); // stop do outro lado do nivel rompido
      }
    }
  }

  // EQH/EQL ativas: so as N mais perto do preco (o resto polui)
  const px = bars[n - 1].close, eqVivas = new Set(todos.filter((L) => L.eq && L.nome && L.ate == null).sort((x, y) => Math.abs(x.p - px) - Math.abs(y.p - px)).slice(0, p.maxEq));
  // 5) desenho: linhas de sessao/dia anterior nos outputs (do nascimento ao sweep), EQH/EQL como faixas
  for (const L of todos) {
    const ini = L.de, fim = L.ate == null ? n - 1 : L.ate;
    if (ss[fim].d < dMostrar) continue;
    if (L.out) { for (let i = Math.max(ini, 0); i <= fim; i++) if (ss[i].d >= dMostrar - 1) out[L.out][i] = L.p; if (ini > 0) out[L.out][ini - 1] = NaN; }
    else if (L.eq && L.nome && (L.ate == null ? eqVivas.has(L) : ss[fim].d === ss[n - 1].d)) linhas.push({ de: bars[ini].time, ate: bars[fim].time, p: L.p, f: L.f, meia: Math.max(tick, tolEq / 2), opac: L.ate == null ? 0.3 : 0.12, txt: p.nomes === 'Sim' ? L.nome + (L.ate == null ? '' : ' varrido') : '', zerado: L.ate != null });
  }
  // nome dos niveis ainda ativos, na ultima vela
  if (p.nomes === 'Sim') for (const L of todos) if (L.out && L.ate == null) sinais.push({ time: bars[n - 1].time, p: L.p, acima: L.tipo === 'H', txt: L.nome, cor: COR[{ asia: 'ASIA', lon: 'LONDRES', ny: 'NY', pd: 'PD' }[L.out.slice(0, -1)]], pequeno: true, dist: 2 });
  return out;
}
function fmt(v, tick) { const dec = tick >= 1 ? 0 : tick >= 0.1 ? 1 : 2; return Number(v).toLocaleString('pt-BR', { minimumFractionDigits: dec, maximumFractionDigits: dec }); }
