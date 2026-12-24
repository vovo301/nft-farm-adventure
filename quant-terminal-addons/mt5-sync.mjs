// mt5-sync.mjs — WIN e WDO em TEMPO REAL no Quant Terminal, com os negócios do MetaTrader 5 da sua corretora.
// 1) No MT5, rode o robô QT_Fluxo (só lê dados; grava os negócios na pasta comum do MetaTrader).
// 2) Coloque este arquivo em quant-terminal\scripts e rode:  node scripts/mt5-sync.mjs
//    Deixe a janela aberta durante o pregão (Ctrl+C para parar).
// Ele atualiza a cada 2 segundos:
//   data/imports/WIN.csv e WDO.csv   -> as velas (dias anteriores da B3 + hoje ao vivo)
//   custom/qt-vivo.json              -> volume por preço de hoje, com o lado REAL do agressor (footprint, bolhas, CVD, perfil)
//   custom/qt-book.json              -> book (ordens paradas) por minuto, para o mapa de calor (robo QT_Fluxo 1.10 ou mais novo)
// Opções:  --pasta "C:\...\MetaQuotes\Terminal\Common\Files"   (se o MT5 guardar em outro lugar)
//          --fuso -3   (fuso do horário do servidor da corretora; B3 normalmente é o de Brasília, -3)
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const RAIZ = process.env.WIN_ROOT || path.join(path.dirname(fileURLToPath(import.meta.url)), '..');
const arg = (nome, padrao) => { const k = process.argv.indexOf(nome); return k > 0 && process.argv[k + 1] ? process.argv[k + 1] : padrao; };
const PASTA = arg('--pasta', path.join(process.env.APPDATA || '', 'MetaQuotes', 'Terminal', 'Common', 'Files'));
const FUSO_MS = -Number(arg('--fuso', '-3')) * 3600 * 1000; // soma ao horário do servidor para virar UTC
// maxLote: um lote maior que isso de uma vez e defeito de leitura (ex.: o volume do dia inteiro numa linha so)
const ATIVOS = { WIN: { tick: 5, maxLote: 30000 }, WDO: { tick: 0.5, maxLote: 10000 }, BIT: { tick: 20, maxLote: 1000 },
  // EUA pelo BlackArrow (profit-ponte -> qt_ES_<dia>.csv...): so footprint, bolhas e big trades; as velas (CSV) sao do us-sync
  // piso = menor ordem guardada para o Big Trades (custom/bigtrades-vivo.json)
  ES: { tick: 0.25, maxLote: 20000, eua: true, piso: 5 }, NQ: { tick: 0.25, maxLote: 10000, eua: true, piso: 3 }, MNQ: { tick: 0.25, maxLote: 20000, eua: true, piso: 10 },
  MYM: { tick: 1, maxLote: 20000, eua: true, piso: 5 }, QQQ: { tick: 0.01, maxLote: 5000000, eua: true, piso: 500 },
  MCL: { tick: 0.01, maxLote: 20000, eua: true, piso: 10 }, MGC: { tick: 0.1, maxLote: 20000, eua: true, piso: 5 } };
const BT_VIVO = path.join(RAIZ, 'custom', 'bigtrades-vivo.json');
const IMPORTS = path.join(RAIZ, 'data', 'imports');
const VIVO = path.join(RAIZ, 'custom', 'qt-vivo.json');
const BOOK = path.join(RAIZ, 'custom', 'qt-book.json');
// book: media das fotos de cada minuto, por preco (+ compra parada, - venda parada)
const book = {};
function zerarBook() { for (const a of Object.keys(ATIVOS)) book[a] = { pos: 0, resto: '', min: new Map(), agora: null, mudou: false }; }
zerarBook();
function lerBook(a) {
  const arq = path.join(PASTA, `qt_book_${a}_${dia}.csv`), E = book[a];
  let st; try { st = fs.statSync(arq); } catch { return; }
  if (st.size < E.pos) { E.pos = 0; E.resto = ''; E.min.clear(); }
  if (st.size === E.pos) return;
  const fd = fs.openSync(arq, 'r'), buf = Buffer.alloc(Math.min(st.size - E.pos, 64 * 1024 * 1024));
  fs.readSync(fd, buf, 0, buf.length, E.pos); fs.closeSync(fd); E.pos += buf.length;
  const linhas = (E.resto + buf.toString('latin1')).split(/\r?\n/); E.resto = linhas.pop();
  for (const l of linhas) {
    const k = l.indexOf(';'); if (k < 0) continue;
    const ms = Number(l.slice(0, k)) + FUSO_MS, t = Math.floor(ms / 60000) * 60, niveis = [];
    for (const x of l.slice(k + 1).split('|')) { const [pr, q, ld] = x.split(':').map(Number); if (pr > 0 && q > 0) niveis.push([pr, ld > 0 ? q : -q]); }
    if (!niveis.length) continue;
    let m = E.min.get(t); if (!m) E.min.set(t, (m = { n: 0, soma: new Map() }));
    m.n++; for (const [pr, q] of niveis) m.soma.set(pr, (m.soma.get(pr) || 0) + q);
    E.agora = { t: Math.floor(ms / 1000), niveis }; E.mudou = true;
  }
}
function gravarBook() {
  if (!Object.values(book).some((E) => E.mudou) || Date.now() - (gravarBook.em || 0) < 3000) return;
  gravarBook.em = Date.now();
  const out = { versao: Date.now(), ativos: {} };
  for (const a of Object.keys(ATIVOS)) {
    const E = book[a]; if (!E.min.size) continue;
    const t = [], m = [], tick = ATIVOS[a].tick;
    for (const [tt, x] of [...E.min].sort((p, q) => p[0] - q[0]).slice(-600)) {
      const ps = [...x.soma.keys()], lo = Math.min(...ps), hi = Math.max(...ps), linha = [lo];
      for (let k = 0; k <= Math.round((hi - lo) / tick); k++) linha.push(Math.round((x.soma.get(Math.round((lo + k * tick) * 100) / 100) || 0) / x.n));
      t.push(tt); m.push(linha);
    }
    out.ativos[a] = { tick, t, m, agora: E.agora };
    E.mudou = false;
  }
  gravarSeguro(BOOK, JSON.stringify(out));
}

if (!fs.existsSync(PASTA)) {
  console.log(`Nao achei a pasta do MetaTrader: ${PASTA}`);
  console.log('Abra o MT5, rode o robo QT_Fluxo e confira em Arquivo > Abrir pasta de dados > (volte uma pasta) > Common > Files.');
  console.log('Se for outro lugar, rode: node scripts/mt5-sync.mjs --pasta "C:\\caminho\\Common\\Files"');
  process.exit(1);
}

// estado de hoje por ativo
const estado = {};
const brt = () => new Date(Date.now() - 3 * 3600 * 1000);
const hojeStr = () => brt().toISOString().slice(0, 10).replace(/-/g, '');
let dia = hojeStr();
function zerar() { for (const a of Object.keys(ATIVOS)) estado[a] = { pos: 0, resto: '', min: new Map(), v30: new Map(), mudou: true, ordens: [], total: 0 }; }
zerar();

// lê só o que foi acrescentado ao arquivo desde a última vez
function ler(a) {
  const arq = path.join(PASTA, `qt_${a}_${dia}.csv`), E = estado[a];
  let st; try { st = fs.statSync(arq); } catch { return 0; }
  if (st.size < E.pos) { E.pos = 0; E.resto = ''; E.min.clear(); E.v30.clear(); E.ordens = []; E.total = 0; } // arquivo recriado
  if (st.size === E.pos) return 0;
  const fd = fs.openSync(arq, 'r');
  const buf = Buffer.alloc(Math.min(st.size - E.pos, 32 * 1024 * 1024)); // no maximo 32 MB por vez (arquivo grande no 1o ciclo)
  fs.readSync(fd, buf, 0, buf.length, E.pos); fs.closeSync(fd);
  E.pos += buf.length;
  const linhas = (E.resto + buf.toString('latin1')).split(/\r?\n/);
  E.resto = linhas.pop();
  let n = 0;
  for (const l of linhas) {
    const c = l.split(';'); if (c.length < 4) continue;
    const ms = Number(c[0]) + FUSO_MS, preco = Number(c[1]), qtd = Number(c[2]), lado = Number(c[3]);
    if (!(preco > 0) || !(qtd > 0)) continue;
    // filtro de defeitos: lote absurdo, ou salto de preco impossivel
    if (qtd > ATIVOS[a].maxLote) continue;
    // filtro de saltos: mais de 5% nunca (e a linha de outro ativo); de 0,6% a 5% so se durar mais de 2 segundos
    if (E.ultPreco) {
      const salto = Math.abs(preco / E.ultPreco - 1);
      if (salto > 0.05) continue;
      if (salto > 0.006) { if (!E.saltoDesde) E.saltoDesde = ms; if (ms - E.saltoDesde < 2000) continue; }
    }
    E.saltoDesde = 0; E.ultPreco = preco;
    const t = Math.floor(ms / 60000) * 60, t30 = Math.floor(ms / 30000) * 30;
    { let x = E.v30.get(t30); if (!x) E.v30.set(t30, (x = [t30, preco, preco, preco, preco, 0])); if (preco > x[2]) x[2] = preco; if (preco < x[3]) x[3] = preco; x[4] = preco; x[5] += qtd; }
    let m = E.min.get(t);
    if (!m) E.min.set(t, (m = { t, o: preco, h: preco, l: preco, c: preco, v: 0, pv: new Map() }));
    if (preco > m.h) m.h = preco; if (preco < m.l) m.l = preco;
    m.c = preco; m.v += qtd;
    let x = m.pv.get(preco); if (!x) m.pv.set(preco, (x = [0, 0, 0]));
    if (lado > 0) x[0] += qtd; else if (lado < 0) x[1] += qtd; x[2]++;
    // ordem a mercado (cada leitura da ponte, por lado) para o Big Trades dos EUA
    if (ATIVOS[a].eua && lado) { E.total++; if (qtd >= ATIVOS[a].piso) E.ordens.push([Math.round(ms) / 1000, preco, qtd, lado]); E.btMudou = true; }
    n++;
  }
  if (n) E.mudou = true;
  return n;
}

// minutos de hoje no mesmo formato do win-sync: [preço mínimo, compra, venda, negócios, ...] de tick em tick
function velas30De(a) { // 30 s, com o leilao de fechamento na ultima vela
  const v = [...estado[a].v30.values()].sort((x, y) => x[0] - y[0]).map((x) => x.slice());
  const L = v[v.length - 1], A = v[v.length - 2];
  if (!ATIVOS[a].eua && L && A && ((L[0] - 3 * 3600) % 86400) / 60 >= 18 * 60 + 25 && L[0] - A[0] >= 120) { A[2] = Math.max(A[2], L[2]); A[3] = Math.min(A[3], L[3]); A[4] = L[4]; A[5] += L[5]; v.pop(); }
  return v;
}
function compacto(a) {
  const tick = ATIVOS[a].tick, mins = [...estado[a].min.values()].sort((x, y) => x.t - y.t);
  // leilao de fechamento (18:25 em diante, minutos depois do ultimo negocio normal) entra na ultima vela, como no Profit
  {
    const L = mins[mins.length - 1], A = mins[mins.length - 2], hora = L ? ((L.t - 3 * 3600) % 86400) / 60 : 0;
    if (!ATIVOS[a].eua && L && A && hora >= 18 * 60 + 25 && L.t - A.t >= 120) { // leilao so na B3
      const B = { ...A, h: Math.max(A.h, L.h), l: Math.min(A.l, L.l), c: L.c, v: A.v + L.v, pv: new Map([...A.pv].map(([k, x]) => [k, x.slice()])) };
      for (const [pr, x] of L.pv) { let y = B.pv.get(pr); if (!y) B.pv.set(pr, (y = [0, 0, 0])); y[0] += x[0]; y[1] += x[1]; y[2] += x[2]; }
      mins.splice(mins.length - 2, 2, B);
    }
  }
  return mins.map((m) => {
    const ps = [...m.pv.keys()], lo = Math.min(...ps), hi = Math.max(...ps), hp = [lo];
    const np = Math.round((hi - lo) / tick);
    for (let k = 0; k <= np; k++) { const x = m.pv.get(Math.round((lo + k * tick) * 100) / 100) || [0, 0, 0]; hp.push(x[0], x[1], x[2]); }
    return { m, hp };
  });
}

// No Windows, trocar um arquivo que o terminal esta lendo naquele instante da erro (EPERM/EBUSY): tenta de novo
// algumas vezes e, se nao der, pula esta vez (nunca derruba o programa)
const espera = (ms) => Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, ms);
function gravarSeguro(arq, conteudo) {
  const tmp = arq + '.tmp';
  for (let k = 0; k < 5; k++) {
    try { fs.writeFileSync(tmp, conteudo); fs.renameSync(tmp, arq); return true; }
    catch (e) { espera(40 + 40 * k); }
  }
  try { fs.writeFileSync(arq, conteudo); return true; } catch { return false; }
}
// velas: dias anteriores (do CSV que o win-sync gravou) + hoje ao vivo
// (o win-sync grava o historico da B3 tambem em <ATIVO>.b3.csv; quando ele muda, recarrega)
const historico = {}, histMtime = {};
function carregarHistorico(a) {
  if (ATIVOS[a].eua) { historico[a] = []; return; } // EUA: as velas sao do us-sync
  const b3 = path.join(IMPORTS, `${a}.b3.csv`), arq = fs.existsSync(b3) ? b3 : path.join(IMPORTS, `${a}.csv`);
  let linhas = [];
  try { linhas = fs.readFileSync(arq, 'utf8').trim().split('\n').slice(1); histMtime[a] = fs.statSync(arq).mtimeMs; } catch { /* sem historico */ }
  historico[a] = linhas;
}
function historicoMudou(a) { if (ATIVOS[a].eua) return false; try { return fs.statSync(path.join(IMPORTS, `${a}.b3.csv`)).mtimeMs !== histMtime[a]; } catch { return false; } }
// footprint de hoje da B3 (o win-sync grava custom/fp/<ATIVO>-<dia>.json): cobre os minutos antes da ponte ligar
const fpMtime = {}, fpHoje = {};
function lerFpHoje(a) {
  const d = hojeStr(), arq = path.join(RAIZ, 'custom', 'fp', `${a}-${d.slice(0, 4)}-${d.slice(4, 6)}-${d.slice(6)}.json`);
  let mt = null; try { mt = fs.statSync(arq).mtimeMs; } catch { fpHoje[a] = null; return false; }
  if (mt === fpMtime[a]) return false;
  fpMtime[a] = mt;
  try { const j = JSON.parse(fs.readFileSync(arq, 'utf8')); fpHoje[a] = { t: j.t || [], hp: j.hp || [] }; } catch { fpHoje[a] = null; }
  return true;
}
// aviso para o win-sync: ha dados ao vivo, nao sobrescrever o grafico de hoje
const BATIMENTO = path.join(RAIZ, 'data', 'vivo-ativo.json');
function gravarVelas(a, lista) {
  if (!lista.length || ATIVOS[a].eua) return; // EUA: o CSV e do us-sync (Yahoo + tempo real); aqui so footprint e big trades
  const ini = lista[0].m.t, fim = lista[lista.length - 1].m.t, vivos = new Set(lista.map((x) => x.m.t));
  // B3: tudo antes da ponte ligar e os minutos em que ela ficou desligada (buracos), quando a B3 ja tiver
  const linhas = [];
  for (const l of historico[a]) { const t = Date.parse(l.slice(0, 20)) / 1000; if (t < ini || (t < fim + 60 && !vivos.has(Math.floor(t / 60) * 60))) linhas.push([t, l]); }
  // tempo real em velas de 30 s (o grafico monta 1 min, 5 min... a partir delas)
  for (const x of velas30De(a)) linhas.push([x[0], `${new Date(x[0] * 1000).toISOString().replace('.000Z', 'Z')},${x[1]},${x[2]},${x[3]},${x[4]},${x[5]}`]);
  linhas.sort((x, y) => x[0] - y[0]);
  const antes = [], hoje = linhas.map((x) => x[1]);
  fs.mkdirSync(IMPORTS, { recursive: true });
  return gravarSeguro(path.join(IMPORTS, `${a}.csv`), ['time,open,high,low,close,volume', ...antes, ...hoje].join('\n') + '\n');
}

// Big Trades dos EUA: custom/bigtrades-vivo.json no formato do bigtrades.json do win-sync (o indicador junta os dois)
// dias: { 'AAAA-MM-DD': { total, lista: [[t, preco, qtd, lado]], delta: [[t, compra - venda]], pavios: [...] } }, ultimos 6 dias
let btDias = {};
try { const j = JSON.parse(fs.readFileSync(BT_VIVO, 'utf8')); for (const [a, x] of Object.entries(j.ativos || {})) btDias[a] = x.dias || {}; } catch { /* primeiro uso */ }
function gravarBigTrades() {
  const eua = Object.keys(ATIVOS).filter((a) => ATIVOS[a].eua && estado[a].btMudou);
  if (!eua.length || Date.now() - (gravarBigTrades.em || 0) < 3000) return;
  gravarBigTrades.em = Date.now();
  const d = `${dia.slice(0, 4)}-${dia.slice(4, 6)}-${dia.slice(6)}`;
  for (const a of eua) {
    const E = estado[a], tk = ATIVOS[a].tick, delta = [], pavios = [];
    for (const m of [...E.min.values()].sort((x, y) => x.t - y.t)) {
      let c = 0, v = 0, uB = 0, uS = 0, uP = 0, uM = -1, dS = 0, dB = 0, dP = 0, dM = -1;
      const topo = Math.max(m.o, m.c), fundo = Math.min(m.o, m.c);
      for (const [q, x] of m.pv) {
        c += x[0]; v += x[1];
        if (q > topo) { uB += x[0]; uS += x[1]; if (x[0] > uM) { uM = x[0]; uP = q; } }
        if (q < fundo) { dS += x[1]; dB += x[0]; if (x[1] > dM) { dM = x[1]; dP = q; } }
      }
      delta.push([m.t, c - v]);
      if (uB || dS) pavios.push([m.t, uB, uS, Math.round(uP / tk) * tk, dS, dB, Math.round(dP / tk) * tk]);
    }
    (btDias[a] ||= {})[d] = { total: E.total, lista: E.ordens, delta, pavios };
    for (const k of Object.keys(btDias[a]).sort().slice(0, -6)) delete btDias[a][k];
    E.btMudou = false;
  }
  const out = { gerado: new Date().toISOString(), agregacaoMs: 250, ativos: {} };
  for (const [a, dias] of Object.entries(btDias)) if (ATIVOS[a]) out.ativos[a] = { tick: ATIVOS[a].tick, piso: ATIVOS[a].piso, gexHist: {}, dias };
  gravarSeguro(BT_VIVO, JSON.stringify(out));
}
for (const a of Object.keys(ATIVOS)) carregarHistorico(a);
console.log(`Lendo os negocios do MT5 em ${PASTA}`);
console.log('Deixe esta janela aberta durante o pregao. No terminal: abra CSV:WIN ou CSV:WDO (o grafico atualiza sozinho).');

let ultimoAviso = 0;
async function cicloCorpo() {
  if (hojeStr() !== dia) { dia = hojeStr(); zerar(); zerarBook(); for (const a of Object.keys(ATIVOS)) carregarHistorico(a); }
  let novos = 0;
  for (const a of Object.keys(ATIVOS)) {
    novos += ler(a);
    if (historicoMudou(a)) { carregarHistorico(a); estado[a].mudou = true; }
    if (lerFpHoje(a)) estado[a].mudou = true;
  }
  for (const a of Object.keys(ATIVOS)) { try { lerBook(a); } catch { /* sem book */ } }
  gravarBook();
  try { gravarBigTrades(); } catch { /* proxima vez */ }
  try { fs.writeFileSync(BATIMENTO, JSON.stringify({ em: Date.now(), pasta: PASTA })); } catch { /* ok */ }
  if (Object.values(estado).some((E) => E.mudou)) {
    const vivo = { versao: Date.now(), fonte: 'ao-vivo', ativos: {}, velas: {}, velas30: {} };
    const gravarCsv = Date.now() - (ciclo.csvEm || 0) > 3000; // o arquivo de velas a cada 3 s; o candle atual vai no qt-vivo
    if (gravarCsv) ciclo.csvEm = Date.now();
    for (const a of Object.keys(ATIVOS)) {
      const lista = compacto(a);
      // minutos de hoje antes da ponte: footprint da B3; dali em diante: a ponte
      const ini = lista.length ? lista[0].m.t : Infinity, B = fpHoje[a] || { t: [], hp: [] };
      const t = [], hp = [];
      const fim = lista.length ? lista[lista.length - 1].m.t : -Infinity, vivos = new Set(lista.map((x) => x.m.t)), pares = [];
      for (let i = 0; i < B.t.length; i++) if (B.t[i] < ini || (B.t[i] < fim && !vivos.has(B.t[i]))) pares.push([B.t[i], B.hp[i]]);
      for (const x of lista) pares.push([x.m.t, x.hp]);
      pares.sort((x, y) => x[0] - y[0]);
      for (const [tt, h] of pares) { t.push(tt); hp.push(h); }
      vivo.ativos[a] = { tick: ATIVOS[a].tick, t, hp };
      // ultimos candles (o terminal atualiza o candle atual direto daqui, a cada meio segundo)
      vivo.velas[a] = lista.slice(-3).map(({ m }) => ({ time: m.t, open: m.o, high: m.h, low: m.l, close: m.c, volume: m.v }));
      vivo.velas30[a] = velas30De(a).slice(-4).map((x) => ({ time: x[0], open: x[1], high: x[2], low: x[3], close: x[4], volume: x[5] }));
      if (estado[a].mudou && gravarCsv && gravarVelas(a, lista) !== false) estado[a].mudou = false;
    }
    gravarSeguro(VIVO, JSON.stringify(vivo));
  }
  if (Date.now() - ultimoAviso > 60000) {
    ultimoAviso = Date.now();
    const r = Object.keys(ATIVOS).map((a) => { const ms = [...estado[a].min.values()]; const u = ms.at(-1); return u ? `${a} ${u.c} (${ms.length} min)` : `${a} sem negocios ainda`; });
    console.log(`${new Date(Date.now() - 3 * 3600 * 1000).toISOString().slice(11, 19)} ${r.join(' | ')}`);
  }
}
// o ciclo nunca para: qualquer erro e anotado e o proximo ciclo roda normalmente
async function ciclo() {
  try { await cicloCorpo(); } catch (e) { console.log('aviso: ' + (e && e.message)); }
  setTimeout(ciclo, 500);
}
// ES, NQ, MYM e QQQ: o us-sync --vivo monta as velas de 1 min com o ultimo preco do BlackArrow (data/profit/cotacoes.json).
// Enquanto o tempo real estiver ligado, ele fica sempre rodando (o win-sync so o liga das 09:03 as 18:45; os EUA vao alem).
function manterUsVivo() {
  try {
    const arq = path.join(RAIZ, 'scripts', 'us-sync.mjs'); if (!fs.existsSync(arq)) return;
    let vivo = false, tr = null; try { tr = JSON.parse(fs.readFileSync(path.join(RAIZ, 'data', 'us-sync-vivo.json'), 'utf8')); vivo = Date.now() - tr.em < 20000; } catch { /* nao esta rodando */ }
    // um us-sync antigo (de antes do Atualizar extras) continua rodando escondido: fecha ele para ligar o novo
    if (vivo && tr && tr.pid) {
      const ver = (/versao: *([0-9]+)/.exec(fs.readFileSync(arq, 'utf8').slice(0, 200)) || [])[1] || '';
      if (ver && String(tr.versao || '') !== ver) { try { process.kill(tr.pid); console.log('us-sync antigo fechado (versao ' + (tr.versao || '?') + ' -> ' + ver + ')'); } catch { /* ja saiu */ } try { fs.unlinkSync(path.join(RAIZ, 'data', 'us-sync-vivo.json')); } catch { /* ok */ } vivo = false; manterUsVivo.em = 0; }
    }
    if (vivo || Date.now() - (manterUsVivo.em || 0) < 60000) return;
    manterUsVivo.em = Date.now();
    import('node:child_process').then(({ spawn }) => {
      const p = spawn(process.execPath, [arq, '--vivo', '3600'], { cwd: RAIZ, env: { ...process.env, QT_ROOT: RAIZ, ELECTRON_RUN_AS_NODE: '1' }, windowsHide: true, detached: true, stdio: 'ignore' });
      p.unref(); console.log('ES, NQ, MYM e QQQ ao vivo: us-sync ligado');
    }).catch(() => {});
  } catch { /* tenta de novo */ }
}
setInterval(manterUsVivo, 15000); setTimeout(manterUsVivo, 3000);
process.on('uncaughtException', (e) => console.log('aviso: ' + (e && e.message)));
process.on('unhandledRejection', (e) => console.log('aviso: ' + (e && e.message)));
ciclo();
