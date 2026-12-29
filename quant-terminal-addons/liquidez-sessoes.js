// versao: 9
// LIQUIDEZ DAS SESSOES + SWEEP — mapeia onde estao os stops (liquidez) e segue o movimento depois que ela e varrida.
// SESSOES (horario de Nova York): ASIA 18h-3h, LONDRES 3h-9h30, NOVA YORK 9h30-16h. Fundo colorido + caixa com a
// faixa (maxima/minima) de cada sessao e os pontos de range.
// ZONAS DE LIQUIDEZ (pontos fortes, viram linha com nome e somem quando varridas):
//  - maxima/minima de cada sessao, do dia anterior (PDH/PDL) e da semana anterior (PWH/PWL)
//  - topos iguais (EQH) e fundos iguais (EQL): 2 ou mais pivos no mesmo preco = stops empilhados
// ZONAS DE RETORNO (onde o preco costuma voltar):
//  - FVG (vazio de 3 velas): a caixa diminui conforme o preco preenche e some quando consumida; vela que fecha alem
//    dele o inverte: IFVG do outro lado (tracejado), que tambem fica ate ser consumido
//  - ORDER BLOCK: a ultima vela contraria antes de um deslocamento que rompeu a estrutura; vale ate o preco fechar alem
//  - abertura da meia-noite e das 9h30 de NY (linhas tracejadas; acima da meia-noite = premio, abaixo = desconto)
// SINAL: sweep = o pavio passa do nivel e a vela FECHA de volta. "Reversao confirmada": em ate N velas uma vela fecha
// alem da vela do sweep -> COMPRA/VENDE. Desenha a operacao: caixa vermelha (risco ate o stop alem do pavio) e verde
// (ate o alvo: a proxima liquidez do outro lado, ou 2R), linha de 1R, e marca o resultado (alvo / stop).
// Filtros opcionais: volume da vela do sweep acima da media, EMA 200 a favor, so em Londres/NY.
// PAINEL: sessao atual, vies do dia, cada nivel (ativo com distancia, ou varrido e a hora) e o ultimo sinal.
// Leitura de contexto, nao garantia: confira com delta e GEX.
function horaNY(t) { // horario de verao dos EUA: 2o domingo de marco ate o 1o domingo de novembro
  const ms = t * 1000, ano = new Date(ms).getUTCFullYear(), dom = (mes, k) => { const d = new Date(Date.UTC(ano, mes, 1)); return Date.UTC(ano, mes, 1 + (7 - d.getUTCDay()) % 7 + 7 * (k - 1)); };
  const off = ms >= dom(2, 2) + 7 * 3600e3 && ms < dom(10, 1) + 6 * 3600e3 ? -4 : -5, d = new Date(ms + off * 3600e3);
  return { h: d.getUTCHours() + d.getUTCMinutes() / 60, dia: Math.floor((ms + off * 3600e3) / 864e5) };
}
function sessao(t) { // a Asia das 18h ja e do dia de negociacao seguinte (como na CME)
  const { h, dia } = horaNY(t);
  if (h >= 18) return { s: 'ASIA', d: dia + 1, h, cal: dia };
  if (h < 3) return { s: 'ASIA', d: dia, h, cal: dia };
  if (h < 9.5) return { s: 'LONDRES', d: dia, h, cal: dia };
  if (h < 16) return { s: 'NY', d: dia, h, cal: dia };
  return { s: 'POS', d: dia, h, cal: dia };
}
const RGB = { ASIA: '171,71,188', LONDRES: '41,182,246', NY: '255,202,40', PD: '236,239,241', PW: '255,138,101', EQ: '255,112,40' };
const NOME = { ASIA: 'Asia', LONDRES: 'Londres', NY: 'NY', PD: 'Dia ant.', PW: 'Semana ant.' };
const hBR = (t) => new Date((t - 3 * 3600) * 1000).toISOString().slice(11, 16); // hora de Brasilia
function tickDe(bars) {
  let m = Infinity; for (let i = Math.max(1, bars.length - 300); i < bars.length; i++) for (const v of [bars[i].close - bars[i - 1].close, bars[i].high - bars[i].low]) { const a = Math.abs(v); if (a > 1e-9 && a < m) m = a; }
  return isFinite(m) ? m : 0.25;
}
const fmtP = (v, tick) => { const dec = tick >= 1 ? 0 : tick >= 0.1 ? 1 : 2; return Number(v).toLocaleString('pt-BR', { minimumFractionDigits: dec, maximumFractionDigits: dec }); };

export default {
  name: 'Liquidez das sessoes + sweep (Asia, Londres, NY)',
  overlay: true,
  noAutoscale: true,
  inputs: [
    { key: 'modo', label: 'Sinal', type: 'select', default: 'Reversao confirmada (sweep + deslocamento)', options: ['Reversao confirmada (sweep + deslocamento)', 'Na vela do sweep', 'Rompimento aceito (segue o rompimento)', 'Sem sinais (so as zonas)'] },
    { key: 'sessoes', label: 'Niveis das sessoes', type: 'select', default: 'Asia, Londres e NY', options: ['Asia, Londres e NY', 'Asia e Londres', 'So NY'] },
    { key: 'fundo', label: 'Fundo e caixa de cada sessao', type: 'select', default: 'Sim', options: ['Sim', 'So a caixa', 'Nao'] },
    { key: 'pd', label: 'Maxima/minima do dia anterior', type: 'select', default: 'Sim', options: ['Sim', 'Nao'] },
    { key: 'pw', label: 'Maxima/minima da semana anterior', type: 'select', default: 'Sim', options: ['Sim', 'Nao'] },
    { key: 'aberturas', label: 'Abertura da meia-noite e das 9h30 de NY', type: 'select', default: 'Sim', options: ['Sim', 'Nao'] },
    { key: 'eq', label: 'Topos/fundos iguais (EQH/EQL)', type: 'select', default: 'Sim', options: ['Sim', 'Nao'] },
    { key: 'fvg', label: 'FVG (vazios)', type: 'select', default: 'Sim', options: ['Sim', 'Nao'] },
    { key: 'ob', label: 'Order blocks', type: 'select', default: 'Sim', options: ['Sim', 'Nao'] },
    { key: 'maxZonas3', label: 'FVG/IFVG/order blocks: mostrar os N mais perto do preco DE CADA LADO (compra e venda)', type: 'int', default: 4, min: 1, max: 30 },
    { key: 'fvgMin', label: 'FVG: tamanho minimo (% do range medio da vela)', type: 'int', default: 60, min: 10, max: 500 },
    { key: 'maxEq2', label: 'Iguais: mostrar as N mais perto do preco', type: 'int', default: 2, min: 1, max: 40 },
    { key: 'piv', label: 'Pivo: velas de cada lado', type: 'int', default: 5, min: 2, max: 30 },
    { key: 'tolEq', label: 'Iguais: tolerancia (% do range medio da vela)', type: 'int', default: 30, min: 5, max: 200 },
    { key: 'minTicks', label: 'Sweep: passar pelo menos X ticks do nivel', type: 'int', default: 2, min: 1, max: 200 },
    { key: 'confirmar', label: 'Reversao: deslocamento em ate N velas depois do sweep', type: 'int', default: 5, min: 1, max: 30 },
    { key: 'filtroVol', label: 'Filtro: volume da vela do sweep >= X vezes a media de 20 (0 = desligado)', type: 'float', default: 0, min: 0, max: 5, step: 0.1 },
    { key: 'filtroTend2', label: 'Filtro de tendencia (EMA 200: menos sinais, acerto maior no teste do MNQ)', type: 'select', default: 'Nenhum', options: ['Nenhum', 'EMA 200 a favor'] },
    { key: 'janelaSinal', label: 'So sinais nas sessoes', type: 'select', default: 'Londres e NY', options: ['Todas', 'Londres e NY', 'So NY'] },
    { key: 'maxDia', label: 'No maximo N sinais por dia', type: 'int', default: 4, min: 1, max: 30 },
    { key: 'operacao2', label: 'Desenhar a operacao (caixas de risco/alvo, 1R e resultado)', type: 'select', default: 'Nao', options: ['Sim', 'Nao'] },
    { key: 'maxR', label: 'Alvo na proxima liquidez se estiver ate X R (senao 2R)', type: 'float', default: 5, min: 1, max: 20, step: 0.5 },
    { key: 'painel', label: 'Painel de status', type: 'select', default: 'Esquerda', options: ['Esquerda', 'Direita', 'Nao'] },
    { key: 'dias', label: 'Zonas: mostrar os ultimos N dias', type: 'int', default: 2, min: 1, max: 10 },
    { key: 'diasSinais', label: 'Sinais de compra/venda: mostrar os ultimos N dias', type: 'int', default: 5, min: 1, max: 20 },
  ],
  outputs: [{ key: 'liq', label: 'Liquidez', kind: 'line', color: '#00000000' }],
  calc(bars, p) {
    const nB = bars.length, u = nB ? bars[nB - 1] : null;
    const chave = nB + '|' + (u ? bars[0].time + '|' + u.time + '|' + u.high + '|' + u.low + '|' + u.close : '') + '|' + JSON.stringify(p), M = globalThis.__liqMemo;
    if (M && M.chave === chave) return M.r;
    const r = calcular(bars, p); globalThis.__liqMemo = { chave, r }; return r;
  },
};

function calcular(bars, p) {
  const n = bars.length, sinais = [], niveis = [], caixas = [];
  const out = { liq: new Array(n).fill(NaN), nos: { sinais, niveis, caixas }, ops: [] };
  if (n < 30) return out;
  const tick = tickDe(bars), minPassa = p.minTicks * tick, f = (v) => fmtP(v, tick);
  const rngs = bars.slice(-500).map((b) => b.high - b.low).sort((a, b) => a - b), rMed = rngs[Math.floor(rngs.length / 2)] || tick;
  const usar = { ASIA: p.sessoes !== 'So NY', LONDRES: p.sessoes !== 'So NY', NY: p.sessoes !== 'Asia e Londres' };
  const ss = bars.map((b) => sessao(b.time)), dU = ss[n - 1].d, dMostrar = dU - p.dias + 1, vis = (i) => ss[i].d >= dMostrar, dSin = dU - (p.diasSinais || p.dias) + 1;
  const okSessao = (s) => p.janelaSinal === 'Todas' || (p.janelaSinal === 'So NY' ? s === 'NY' : s === 'LONDRES' || s === 'NY');
  // EMA 200 e media de volume
  const ema = new Array(n); { const a = 2 / 201; ema[0] = bars[0].close; for (let i = 1; i < n; i++) ema[i] = ema[i - 1] + a * (bars[i].close - ema[i - 1]); }
  const vol = (b) => b.volume || b.vol || 0, vMed = new Array(n); { let s = 0; for (let i = 0; i < n; i++) { s += vol(bars[i]); if (i >= 20) s -= vol(bars[i - 20]); vMed[i] = s / Math.min(i + 1, 20); } }

  // ---------- niveis de liquidez ----------
  const todos = [];
  const nivel = (tipo, preco, nome, grupo, i, forte = true) => { const L = { tipo, p: preco, nome, grupo, de: i, ate: null, forte }; todos.push(L); return L; };
  const sessoesFeitas = []; let atual = null, dia = null, semana = null; const diaHL = {}, semHL = {};
  const semanaDe = (d) => d - ((d + 3) % 7); // segunda-feira
  const aberturas = []; let calAnt = null, abriuNY = null;
  // ---------- topos/fundos iguais, FVG, order blocks ----------
  const k = p.piv, pivH = [], pivL = [], tolEq = rMed * p.tolEq / 100, zonas = [];
  let ultPivH = null, ultPivL = null;
  // ---------- sinais ----------
  let pend = []; const sinaisDia = {}, ops = out.ops;
  const alvoDe = (dir, preco) => { let m = null; for (const L of todos) if (L.ate == null && L.forte && (dir > 0 ? L.tipo === 'H' && L.p > preco : L.tipo === 'L' && L.p < preco) && (!m || Math.abs(L.p - preco) < Math.abs(m.p - preco))) m = L; return m; };
  const abrir = (i, dir, stop, motivo, iSweep) => {
    const d = ss[i].d; if (d < dSin || !okSessao(ss[i].s)) return;
    if (ops.length && ops[ops.length - 1].i === i) return; // dois niveis varridos na mesma vela: um sinal so
    if (p.filtroTend2 === 'EMA 200 a favor' && dir * (bars[i].close - ema[i]) < 0) return;
    if (p.filtroVol > 0 && vMed[iSweep] > 0 && vol(bars[iSweep]) < p.filtroVol * vMed[iSweep]) return;
    if ((sinaisDia[d] || 0) >= p.maxDia) return; sinaisDia[d] = (sinaisDia[d] || 0) + 1;
    const ent = bars[i].close, R = Math.abs(ent - stop); if (!(R > 0)) return;
    const L = alvoDe(dir, ent), rL = L ? Math.abs(L.p - ent) / R : 0;
    const alvo = L && rL >= 1 && rL <= p.maxR ? L.p : ent + dir * 2 * R, nomeAlvo = L && alvo === L.p ? L.nome : '2R';
    ops.push({ i, dir, ent, stop, alvo, nomeAlvo, r1: ent + dir * R, motivo, fim: null, res: null });
    sinais.push({ time: bars[i].time, p: dir > 0 ? bars[i].low : bars[i].high, acima: dir < 0, txt: `${dir > 0 ? 'COMPRA' : 'VENDE'} · sweep ${motivo}`, cor: dir > 0 ? '#00c853' : '#ff1744' });
  };

  for (let i = 0; i < n; i++) {
    const b = bars[i], S = ss[i];
    // 1) sessao / dia / semana
    if (!atual || atual.s !== S.s || atual.d !== S.d) {
      if (atual) {
        sessoesFeitas.push(atual);
        if (usar[atual.s]) { nivel('H', atual.h, NOME[atual.s] + ' max', atual.s, i); nivel('L', atual.l, NOME[atual.s] + ' min', atual.s, i); }
      }
      atual = S.s === 'POS' ? null : { s: S.s, d: S.d, h: -Infinity, l: Infinity, i0: i, i1: i };
    }
    if (dia !== S.d) {
      if (dia !== null && diaHL[dia] && p.pd === 'Sim') { nivel('H', diaHL[dia].h, 'Dia ant. max', 'PD', i); nivel('L', diaHL[dia].l, 'Dia ant. min', 'PD', i); }
      const w = semanaDe(S.d);
      if (semana !== null && w !== semana && semHL[semana] && p.pw === 'Sim') { nivel('H', semHL[semana].h, 'Semana ant. max', 'PW', i); nivel('L', semHL[semana].l, 'Semana ant. min', 'PW', i); }
      semana = w; dia = S.d;
    }
    const D = diaHL[S.d] || (diaHL[S.d] = { h: -Infinity, l: Infinity }); D.h = Math.max(D.h, b.high); D.l = Math.min(D.l, b.low);
    const W = semHL[semana] || (semHL[semana] = { h: -Infinity, l: Infinity }); W.h = Math.max(W.h, b.high); W.l = Math.min(W.l, b.low);
    if (atual) { atual.h = Math.max(atual.h, b.high); atual.l = Math.min(atual.l, b.low); atual.i1 = i; }
    // aberturas de NY (meia-noite e 9h30)
    if (calAnt !== null && S.cal !== calAnt) aberturas.push({ nome: '00h NY', p: b.open, i, d: S.d });
    if (S.s === 'NY' && abriuNY !== S.d) { abriuNY = S.d; aberturas.push({ nome: '9h30 NY', p: b.open, i, d: S.d }); }
    calAnt = S.cal;

    // 2) pivos -> topos/fundos iguais e estrutura
    if (i >= 2 * k) {
      const j = i - k, bj = bars[j]; let topo = true, fundo = true;
      for (let m = j - k; m <= j + k; m++) { if (m === j) continue; if (bars[m].high >= bj.high) topo = false; if (bars[m].low <= bj.low) fundo = false; }
      const juntar = (lista, preco, tipo) => {
        if (p.eq !== 'Sim') return;
        const g = lista.find((x) => (!x.L || x.L.ate == null) && Math.abs(x.p - preco) <= tolEq);
        if (g) {
          g.toques++; g.p = tipo === 'H' ? Math.max(g.p, preco) : Math.min(g.p, preco);
          if (!g.L) g.L = nivel(tipo, g.p, '', 'EQ', g.j);
          g.L.p = g.p; g.L.nome = (tipo === 'H' ? 'Topos iguais' : 'Fundos iguais') + ' x' + g.toques;
        } else lista.push({ p: preco, toques: 1, j, L: null });
      };
      if (topo) { juntar(pivH, bj.high, 'H'); ultPivH = bj.high; }
      if (fundo) { juntar(pivL, bj.low, 'L'); ultPivL = bj.low; }
    }
    // 3) FVG e order block (o deslocamento e a vela i-1)
    if (i >= 2) {
      const a = bars[i - 2], m = bars[i - 1];
      for (const dir of [1, -1]) {
        const gap = dir > 0 ? b.low - a.high : a.low - b.high;
        if (!(gap >= rMed * p.fvgMin / 100)) continue;
        if (p.fvg === 'Sim') { const z0 = dir > 0 ? a.high : b.high, z1 = dir > 0 ? b.low : a.low; zonas.push({ tipo: 'FVG', dir, de: i - 2, pmin: z0, pmax: z1, o0: z0, o1: z1, ate: null }); }
        // order block: deslocamento que rompeu o ultimo pivo; a ultima vela contraria antes dele
        if (p.ob === 'Sim' && (dir > 0 ? ultPivH != null && m.close > ultPivH : ultPivL != null && m.close < ultPivL)) {
          for (let q = i - 2; q >= Math.max(0, i - 8); q--) {
            const c = bars[q];
            if (dir > 0 ? c.close < c.open : c.close > c.open) { zonas.push({ tipo: 'OB', dir, de: q, pmin: c.low, pmax: c.high, ate: null }); break; }
          }
        }
      }
    }
    // FVG/IFVG: a caixa diminui conforme o preco preenche; some quando for consumida por inteiro. Vela que FECHA alem
    // do FVG o inverte: vira IFVG do outro lado (com o vazio original). OB: some quando uma vela fecha alem dele.
    for (const z of zonas) {
      if (z.ate != null || z.de >= i - 2 || z.nasceu === i) continue;
      if (z.tipo === 'OB') { if (z.dir > 0 ? b.close < z.pmin : b.close > z.pmax) z.ate = i; continue; }
      if (z.dir > 0) {
        if (b.close < z.pmin) { z.ate = i; if (z.tipo === 'FVG' && p.fvg === 'Sim') zonas.push({ tipo: 'IFVG', dir: -1, de: i, nasceu: i, pmin: z.o0, pmax: z.o1, o0: z.o0, o1: z.o1, ate: null }); }
        else if (b.low <= z.pmin) z.ate = i;
        else if (b.low < z.pmax) z.pmax = b.low;
      } else {
        if (b.close > z.pmax) { z.ate = i; if (z.tipo === 'FVG' && p.fvg === 'Sim') zonas.push({ tipo: 'IFVG', dir: 1, de: i, nasceu: i, pmin: z.o0, pmax: z.o1, o0: z.o0, o1: z.o1, ate: null }); }
        else if (b.high >= z.pmax) z.ate = i;
        else if (b.high > z.pmin) z.pmin = b.high;
      }
    }

    // 4) operacoes abertas: alvo ou stop
    for (const o of ops) {
      if (o.fim != null || i <= o.i) continue;
      const bateuStop = o.dir > 0 ? b.low <= o.stop : b.high >= o.stop, bateuAlvo = o.dir > 0 ? b.high >= o.alvo : b.low <= o.alvo;
      if (bateuStop) { o.fim = i; o.res = 'stop'; } else if (bateuAlvo) { o.fim = i; o.res = 'alvo'; }
      else if (i - o.i >= 240) { o.fim = i; o.res = 'tempo'; }
    }
    // 5) sweeps esperando o deslocamento
    if (pend.length) {
      const fica = [];
      for (const w of pend) {
        if (i - w.i > p.confirmar) continue;
        if (w.dir < 0 ? b.close < w.ref : b.close > w.ref) abrir(i, w.dir, w.stop, w.nome, w.i);
        else if (w.dir < 0 ? b.high > w.stop : b.low < w.stop) continue; // nova maxima/minima: o sweep falhou
        else fica.push(w);
      }
      pend = fica;
    }
    // 6) niveis: sweep ou rompimento nesta vela
    for (const L of todos) {
      if (L.ate != null || L.de >= i || !L.nome) continue;
      const passou = L.tipo === 'H' ? b.high >= L.p + minPassa : b.low <= L.p - minPassa;
      if (!passou) continue;
      const voltou = L.tipo === 'H' ? b.close < L.p : b.close > L.p;
      L.ate = i; L.varreu = voltou;
      if (p.modo.startsWith('Sem') || !L.forte) continue;
      const dir = L.tipo === 'H' ? -1 : 1, stop = dir < 0 ? b.high + tick : b.low - tick;
      if (voltou && p.modo.startsWith('Reversao')) pend.push({ i, dir, ref: dir < 0 ? b.low : b.high, stop, nome: L.nome });
      else if (voltou && p.modo.startsWith('Na vela')) abrir(i, dir, stop, L.nome, i);
      else if (!voltou && p.modo.startsWith('Rompimento') && i + 1 < n) {
        const nx = bars[i + 1], seg = L.tipo === 'H' ? nx.low > L.p : nx.high < L.p;
        if (seg) abrir(i + 1, -dir, L.p + dir * 2 * tick, 'rompeu ' + L.nome, i);
      }
    }
  }
  if (atual) sessoesFeitas.push(atual);

  // ---------- desenho ----------
  const T = (i) => bars[Math.min(n - 1, Math.max(0, i))].time;
  // sessoes: fundo + caixa da faixa
  let faixaMin = Infinity, faixaMax = -Infinity;
  for (const b of bars) { if (b.low < faixaMin) faixaMin = b.low; if (b.high > faixaMax) faixaMax = b.high; }
  { const r = faixaMax - faixaMin || 1; faixaMin -= 20 * r; faixaMax += 20 * r; }
  if (p.fundo !== 'Nao') for (const s of sessoesFeitas) {
    if (s.d < dMostrar) continue;
    const c = RGB[s.s], pts = s.h - s.l;
    // faixa de fundo da altura toda do grafico: deixa claro onde comeca e termina cada sessao
    if (p.fundo === 'Sim') caixas.push({ de: T(s.i0), ate: T(s.i1), pmin: faixaMin, pmax: faixaMax, cor: `rgba(${c},0.07)` });
    caixas.push({ de: T(s.i0), ate: T(s.i1), pmin: s.l, pmax: s.h, cor: p.fundo === 'Sim' ? `rgba(${c},0.10)` : null, borda: `rgba(${c},0.9)`, larg: 2, txt: `${NOME[s.s].toUpperCase()} · ${f(pts)} pts`, txtCor: `rgb(${c})` });
  }
  // FVG e order blocks ativos mais perto do preco (+ os que fecharam hoje, apagados)
  const px = bars[n - 1].close, dist = (z) => Math.min(Math.abs(z.pmin - px), Math.abs(z.pmax - px));
  // ate serem consumidas (de qualquer dia carregado); as N mais perto de cada lado
  const lado = (d) => zonas.filter((z) => z.ate == null && z.dir === d).sort((a, b) => dist(a) - dist(b)).slice(0, p.maxZonas3);
  const vivas = [...lado(1), ...lado(-1)];
  for (const z of vivas) {
    const cor = z.dir > 0 ? '0,200,83' : '255,23,68', ob = z.tipo === 'OB', inv = z.tipo === 'IFVG';
    caixas.push({ de: T(z.de), ate: T(n - 1), pmin: z.pmin, pmax: z.pmax, cor: `rgba(${cor},${ob ? 0.16 : 0.1})`, borda: `rgba(${cor},${ob ? 0.8 : 0.5})`, larg: ob ? 1.5 : 1, tracejado: inv, txt: `${ob ? 'ORDER BLOCK' : z.tipo} ${z.dir > 0 ? 'compra' : 'venda'}`, txtCor: `rgb(${cor})`, txtBaixo: z.dir > 0 });
  }
  // niveis de liquidez: so os que nasceram nos dias mostrados (a semana anterior vale a semana toda); niveis no
  // mesmo preco (ex.: maxima da Asia = maxima do dia anterior) viram uma linha so com os dois nomes
  const recente = (L) => L.grupo === 'PW' ? ss[L.de].d >= dU - 6 : ss[L.de].d >= dMostrar;
  const juntos = new Map();
  for (const L of todos) { if (!L.nome || !recente(L)) continue; const kk = L.tipo + '|' + L.p + '|' + (L.ate ?? 'v'); const g = juntos.get(kk); if (g) { if (!g.nome.includes(L.nome)) g.nome += ' / ' + L.nome; L.dup = true; } else juntos.set(kk, L); }
  const eqVivas = new Set(todos.filter((L) => L.grupo === 'EQ' && L.nome && L.ate == null).sort((a, b) => Math.abs(a.p - px) - Math.abs(b.p - px)).slice(0, p.maxEq2));
  for (const L of todos) {
    if (!L.nome || L.dup || !recente(L)) continue;
    const fim = L.ate == null ? n - 1 : L.ate; if (!vis(fim)) continue;
    if (L.grupo === 'EQ' && (L.ate != null || !eqVivas.has(L))) continue; // iguais: so os vivos mais perto (os varridos poluem)
    const c = RGB[L.grupo], vivo = L.ate == null;
    niveis.push({ de: T(L.de), ate: T(fim), p: L.p, cor: `rgba(${c},${vivo ? 0.95 : 0.35})`, larg: vivo ? (L.grupo === 'PW' || L.grupo === 'PD' ? 2 : 1.6) : 1, tracejado: L.grupo === 'EQ', txt: vivo ? `${L.nome} ${f(L.p)}` : `${L.nome} ${L.varreu ? 'varrido' : 'rompido'}` });
  }
  if (p.aberturas === 'Sim') for (let a = 0; a < aberturas.length; a++) {
    const A = aberturas[a]; if (A.d < dMostrar) continue;
    const prox = aberturas.slice(a + 1).find((x) => x.nome === A.nome), fim = prox ? prox.i - 1 : n - 1;
    niveis.push({ de: T(A.i), ate: T(fim), p: A.p, cor: A.nome.startsWith('00') ? 'rgba(144,164,174,0.8)' : 'rgba(255,202,40,0.6)', larg: 1, tracejado: true, txt: `${A.nome} ${f(A.p)}` });
  }
  // operacoes
  if (p.operacao2 === 'Sim') for (const o of ops) {
    if (ss[o.i].d < dSin) continue;
    const fim = o.fim != null ? o.fim : Math.min(n - 1, o.i + 30), up = o.dir > 0;
    caixas.push({ de: T(o.i), ate: T(fim), pmin: Math.min(o.ent, o.stop), pmax: Math.max(o.ent, o.stop), cor: 'rgba(255,23,68,0.18)', borda: 'rgba(255,23,68,0.6)', txt: `stop ${f(o.stop)}${o.res === 'stop' ? '  ✘ stopado' : ''}`, txtCor: '#ff8a80', txtBaixo: up });
    const Rr = Math.abs(o.alvo - o.ent) / Math.abs(o.ent - o.stop);
    caixas.push({ de: T(o.i), ate: T(fim), pmin: Math.min(o.ent, o.alvo), pmax: Math.max(o.ent, o.alvo), cor: 'rgba(0,200,83,0.15)', borda: 'rgba(0,200,83,0.6)', txt: `alvo ${f(o.alvo)} · ${Rr.toFixed(1).replace('.', ',')}R${o.nomeAlvo === '2R' ? '' : ' (' + o.nomeAlvo + ')'}${o.res === 'alvo' ? '  ✔ atingido' : ''}`, txtCor: '#b9f6ca', txtBaixo: !up });
    niveis.push({ de: T(o.i), ate: T(fim), p: o.r1, cor: 'rgba(255,255,255,0.45)', larg: 1, tracejado: true, txt: '1R' });
    if (o.res === 'stop') sinais.push({ time: bars[o.fim].time, p: o.stop, acima: !up, txt: 'stop', cor: '#ff8a80', pequeno: true, dist: 4 });
    if (o.res === 'alvo') sinais.push({ time: bars[o.fim].time, p: o.alvo, acima: up, txt: 'alvo', cor: '#69f0ae', pequeno: true, dist: 4 });
  }
  // painel
  if (p.painel !== 'Nao') {
    const S = ss[n - 1], hoje = todos.filter((L) => L.nome && !L.dup && L.grupo !== 'EQ' && recente(L) && (L.ate == null || ss[L.ate].d === dU)), linhas = [];
    const meia = [...aberturas].reverse().find((a) => a.nome === '00h NY');
    const cimaV = hoje.filter((L) => L.tipo === 'H' && L.ate != null && L.varreu).length, baixoV = hoje.filter((L) => L.tipo === 'L' && L.ate != null && L.varreu).length;
    let vies = 'NEUTRO', cv = '#cfd8dc';
    if (meia) { const acima = px > meia.p; if (baixoV > cimaV && acima) { vies = 'ALTA (varreu baixo e esta em premio)'; cv = '#69f0ae'; } else if (cimaV > baixoV && !acima) { vies = 'BAIXA (varreu cima e esta em desconto)'; cv = '#ff8a80'; } else { vies = acima ? 'ALTA FRACA (acima da meia-noite)' : 'BAIXA FRACA (abaixo da meia-noite)'; cv = acima ? '#a5d6a7' : '#ef9a9a'; } }
    linhas.push({ txt: `Vies: ${vies}`, cor: cv, negrito: true });
    linhas.push({ txt: `Liquidez varrida hoje: ${cimaV} acima · ${baixoV} abaixo`, cor: '#cfd8dc' });
    for (const L of hoje.sort((a, b) => b.p - a.p)) {
      const c = `rgb(${RGB[L.grupo]})`;
      if (L.ate == null) { const dd = L.p - px; linhas.push({ txt: `${L.tipo === 'H' ? '▲' : '▼'} ${L.nome} ${f(L.p)}   ${dd >= 0 ? '+' : '−'}${f(Math.abs(dd))}`, cor: c }); }
      // os ja varridos/rompidos ficam so na contagem de cima (painel mais enxuto)
    }
    const o = ops[ops.length - 1];
    if (o) linhas.push({ txt: `Ultimo sinal: ${o.dir > 0 ? 'COMPRA' : 'VENDE'} ${hBR(bars[o.i].time)} ${f(o.ent)} · ${o.res === 'alvo' ? 'bateu o alvo' : o.res === 'stop' ? 'bateu o stop' : o.res === 'tempo' ? 'encerrado' : 'em andamento'}`, cor: o.res === 'alvo' ? '#69f0ae' : o.res === 'stop' ? '#ff8a80' : '#ffffff', negrito: true });
    const fd = ops.filter((x) => x.res && ss[x.i].d >= dSin), g = fd.filter((x) => x.res === 'alvo').length;
    if (fd.length) linhas.push({ txt: `Sinais no periodo: ${g} alvo · ${fd.filter((x) => x.res === 'stop').length} stop`, cor: '#90a4ae' });
    out.nos.painel = { titulo: `LIQUIDEZ · sessao ${S.s === 'POS' ? 'fechada' : NOME[S.s] || S.s} · ${hBR(bars[n - 1].time)} (Brasilia)`, linhas, lado: p.painel === 'Direita' ? 'dir' : 'esq' };
  }
  return out;
}
