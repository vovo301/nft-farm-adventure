// Quant Terminal para Windows: o terminal numa janela própria, com o próprio navegador (Electron).
// Não precisa do Node nem do Edge: o servidor do terminal roda com o motor embutido no programa.
// Usa a pasta %USERPROFILE%\quant-terminal (a mesma da instalação manual), para não perder gráficos,
// listas e dados. Se ela não existir, copia para lá a versão que vem dentro do instalador.
const { app, BrowserWindow, Menu, dialog, shell } = require('electron');
const path = require('node:path');
const fs = require('node:fs');
const { spawn, spawnSync } = require('node:child_process');
const os = require('node:os');

const PASTA = path.join(app.getPath('home'), 'quant-terminal');
const EMBUTIDO = path.join(process.resourcesPath || __dirname, 'quant-terminal');
const ADDONS = path.join(process.resourcesPath || __dirname, 'addons');
const ICONE = path.join(process.resourcesPath || __dirname, 'icon.ico');
const argTeste = process.argv.find((a) => a.startsWith('--teste='));

let servidor = null, porta = 0, janela = null, rodando = false;

// ---------- pasta do terminal ----------
function copiarPasta(de, para, pular = () => false) {
  fs.mkdirSync(para, { recursive: true });
  for (const nome of fs.readdirSync(de)) {
    const a = path.join(de, nome), b = path.join(para, nome);
    if (pular(nome, a)) continue;
    if (fs.statSync(a).isDirectory()) copiarPasta(a, b, pular);
    else fs.copyFileSync(a, b);
  }
}
function destinoDoExtra(f) {
  return f.endsWith('.js') && !f.endsWith('.mjs') ? path.join(PASTA, 'custom', f) : path.join(PASTA, 'scripts', f);
}
function prepararPasta() {
  if (!fs.existsSync(path.join(PASTA, 'server.js'))) {
    if (!fs.existsSync(EMBUTIDO)) throw new Error('A copia do terminal que vem no programa nao foi encontrada.');
    copiarPasta(EMBUTIDO, PASTA);
  }
  // scripts extras (gex-sync, win-sync...): numa versao nova do programa, troca pelos que vem nele;
  // senao, so copia os que faltam. Dados, graficos e listas nao sao tocados.
  if (fs.existsSync(ADDONS)) {
    fs.mkdirSync(path.join(PASTA, 'scripts'), { recursive: true });
    const marca = path.join(PASTA, 'scripts', '.versao-programa');
    let versaoAntes = '';
    try { versaoAntes = fs.readFileSync(marca, 'utf8').trim(); } catch { /* primeira vez */ }
    const nova = versaoAntes !== app.getVersion();
    for (const f of fs.readdirSync(ADDONS)) {
      const destino = destinoDoExtra(f);
      if (nova || !fs.existsSync(destino)) { fs.mkdirSync(path.dirname(destino), { recursive: true }); fs.copyFileSync(path.join(ADDONS, f), destino); }
    }
    fs.writeFileSync(marca, app.getVersion());
  }
  // desenhos extras (footprint, perfil de strikes, bolhas, posição...) no terminal
  const inst = path.join(PASTA, 'scripts', 'instalar-desenhos.mjs');
  if (fs.existsSync(inst)) spawnSync(process.execPath, [inst], { cwd: PASTA, env: { ...process.env, ELECTRON_RUN_AS_NODE: '1' }, windowsHide: true, timeout: 30000 });
}

// ---------- servidor ----------
async function acharServidor() {
  for (let p = 3777; p <= 3797; p++) {
    try {
      const r = await fetch(`http://127.0.0.1:${p}/api/health`, { signal: AbortSignal.timeout(600) });
      const h = await r.json();
      if (h && h.app === 'quant-terminal') return p;
    } catch { /* nada nessa porta */ }
  }
  return 0;
}
// ---------- acesso pelo celular (mesma rede Wi-Fi) ----------
const ARQ_CELULAR = () => path.join(PASTA, 'data', 'app-celular.json');
function celularLigado() { try { return JSON.parse(fs.readFileSync(ARQ_CELULAR(), 'utf8')).ligado === true; } catch { return false; } }
function salvarCelular(ligado) { fs.mkdirSync(path.dirname(ARQ_CELULAR()), { recursive: true }); fs.writeFileSync(ARQ_CELULAR(), JSON.stringify({ ligado })); }
function enderecosRede() { // IPv4 da rede local (Wi-Fi/cabo), os de casa primeiro
  const ips = Object.values(os.networkInterfaces()).flat().filter((i) => i && i.family === 'IPv4' && !i.internal).map((i) => i.address);
  return ips.sort((a, b) => Number(!/^(192\.168|10\.)/.test(a)) - Number(!/^(192\.168|10\.)/.test(b)));
}

function ligarServidor() {
  // com o acesso pelo celular ligado, o terminal aceita conexoes da rede local (HOST=0.0.0.0);
  // senao, so deste computador
  const env = { ...process.env, ELECTRON_RUN_AS_NODE: '1' };
  if (celularLigado()) env.HOST = '0.0.0.0'; else delete env.HOST;
  const p = spawn(process.execPath, ['server.js'], { cwd: PASTA, env, windowsHide: true, stdio: 'ignore' });
  servidor = p;
  p.on('exit', () => { if (servidor === p) servidor = null; });
}

async function mostrarEnderecoCelular() {
  const ips = enderecosRede();
  const lista = ips.length ? ips.map((ip) => `http://${ip}:${porta}`).join('\n') : '(nao achei a rede deste computador)';
  await dialog.showMessageBox(janela, {
    type: 'info', title: 'Abrir no celular',
    message: `No navegador do celular, digite:\n\n${lista}`,
    detail: 'O celular precisa estar na MESMA rede Wi-Fi deste computador, e este programa aberto.\n'
      + 'Se o Windows perguntar sobre o Firewall, clique em "Permitir acesso" (rede privada).\n'
      + 'Use so na rede de casa: qualquer aparelho nessa rede consegue abrir o terminal.',
  });
}

async function alternarCelular(ligar) {
  if (!servidor) { // o terminal foi ligado fora do programa (start.bat): nao da para mudar daqui
    await dialog.showMessageBox(janela, { type: 'warning', title: 'Abrir no celular', message: 'O terminal foi ligado fora deste programa (start.bat ou navegador). Feche-o e abra pelo programa para usar o celular.' });
    return montarMenu();
  }
  salvarCelular(ligar);
  await desligarServidor();
  await new Promise((ok) => setTimeout(ok, 2500));
  porta = 0;
  ligarServidor();
  for (let k = 0; k < 60 && !porta; k++) { await new Promise((ok) => setTimeout(ok, 500)); porta = await acharServidor(); }
  if (janela && porta) janela.loadURL(`http://localhost:${porta}`);
  montarMenu();
  if (ligar && porta) await mostrarEnderecoCelular();
}
async function desligarServidor() {
  if (!servidor || !porta) return;
  try { await fetch(`http://127.0.0.1:${porta}/api/shutdown`, { method: 'POST', headers: { 'x-qt': '1' }, signal: AbortSignal.timeout(2000) }); } catch { /* ja saiu */ }
  const s0 = servidor;
  setTimeout(() => { try { s0 && s0.kill(); } catch { /* ok */ } }, 1500);
}

// ---------- menu "Dados": roda os scripts com o motor embutido ----------
function rodarScript(titulo, script, args) {
  if (rodando || autoRodando) return dialog.showMessageBox(janela, { type: 'info', message: 'Ja tem uma atualizacao rodando. Espere alguns segundos e tente de novo.' });
  const arq = path.join(PASTA, 'scripts', script);
  if (!fs.existsSync(arq)) return dialog.showMessageBox(janela, { type: 'warning', message: `Nao achei ${script} na pasta scripts do terminal.` });
  rodando = true;
  const tituloAntes = janela ? janela.getTitle() : 'Quant Terminal';
  if (janela) janela.setTitle(`Quant Terminal - ${titulo}... (pode levar alguns minutos)`);
  let saida = '';
  const p = spawn(process.execPath, [arq, ...args], { cwd: PASTA, env: { ...process.env, ELECTRON_RUN_AS_NODE: '1' }, windowsHide: true });
  p.stdout.on('data', (d) => { saida += d; });
  p.stderr.on('data', (d) => { saida += d; });
  p.on('close', (codigo) => {
    rodando = false;
    if (janela) janela.setTitle(tituloAntes);
    const fim = saida.trim().split(/\r?\n/).slice(-8).join('\n');
    dialog.showMessageBox(janela, { type: codigo === 0 ? 'info' : 'error', title: titulo, message: codigo === 0 ? `${titulo}: pronto.` : `${titulo}: deu erro.`, detail: fim });
    if (codigo === 0 && janela) janela.webContents.reloadIgnoringCache();
  });
}

// Baixa a versao mais recente dos scripts extras (do repositorio no GitHub) e reinstala os desenhos
const EXTRAS_URL = 'https://raw.githubusercontent.com/vovo301/nft-farm-adventure/claude/confident-planck-9arqa1/quant-terminal-addons/';
const EXTRAS = ['qt-desenhos.mjs', 'gex-sync.mjs', 'win-sync.mjs', 'mt5-sync.mjs', 'profit-ponte.ps1', 'instalar-desenhos.mjs', 'criar-app.mjs', 'bubbles-volume.js', 'big-trades.js', 'big-trades-eua.js', 'liquidez-sessoes.js', 'hvn-nos.js', 'ut-bot.js', 'ut-bot-1m.js', 'perfil-diario.js', 'mapa-book.js', 'QT_Fluxo.mq5', 'us-sync.mjs'];
async function atualizarExtras(silencioso = false) {
  if (rodando) return silencioso ? null : dialog.showMessageBox(janela, { type: 'info', message: 'Ja tem uma atualizacao rodando. Espere ela terminar.' });
  rodando = true;
  const ok = [], falhou = [], mudou = [];
  try {
    for (const f of EXTRAS) {
      try {
        const r = await fetch(EXTRAS_URL + f, { signal: AbortSignal.timeout(30000) });
        if (!r.ok) throw new Error('HTTP ' + r.status);
        const txt = await r.text();
        if (txt.length < 50) throw new Error('arquivo vazio');
        const destino = destinoDoExtra(f), tmp = destino + '.novo';
        let antes = null; try { antes = fs.readFileSync(destino, 'utf8'); } catch { /* novo */ }
        if (antes !== txt) {
          fs.mkdirSync(path.dirname(destino), { recursive: true });
          fs.writeFileSync(tmp, txt); fs.renameSync(tmp, destino);
          mudou.push(f);
        }
        ok.push(f);
      } catch (e) { falhou.push(`${f} (${e.message})`); }
    }
    const inst = path.join(PASTA, 'scripts', 'instalar-desenhos.mjs');
    if (fs.existsSync(inst)) spawnSync(process.execPath, [inst], { cwd: PASTA, env: { ...process.env, ELECTRON_RUN_AS_NODE: '1' }, windowsHide: true, timeout: 30000 });
  } finally { rodando = false; }
  if (silencioso) { // ao abrir o programa: so recarrega a tela se algo do grafico mudou
    if (janela && mudou.some((f) => f === 'qt-desenhos.mjs' || f.endsWith('.js'))) janela.webContents.reloadIgnoringCache();
    return mudou;
  }
  await dialog.showMessageBox(janela, {
    type: falhou.length ? 'warning' : 'info', title: 'Atualizar extras',
    message: falhou.length ? 'Alguns extras nao foram atualizados.' : 'Extras atualizados.',
    detail: `Atualizados: ${ok.join(', ') || 'nenhum'}${falhou.length ? '\nFalharam: ' + falhou.join(', ') : ''}\n\nDepois, rode "Atualizar niveis de GEX" e "Atualizar WIN e WDO" no menu Dados.`,
  });
  if (janela) janela.webContents.reloadIgnoringCache();
}

function montarMenu() {
  const modelo = [
    { label: 'Arquivo', submenu: [
      { label: 'Abrir a pasta do terminal', click: () => shell.openPath(PASTA) },
      { type: 'separator' },
      { role: 'reload', label: 'Recarregar' },
      { role: 'togglefullscreen', label: 'Tela cheia' },
      { type: 'separator' },
      { role: 'quit', label: 'Sair' },
    ] },
    { label: 'Dados', submenu: [
      { label: 'Atualizar WIN e WDO (B3, ultimos 5 pregoes)', click: () => rodarScript('Atualizando WIN e WDO', 'win-sync.mjs', ['5']) },
      { label: 'Atualizar sozinho durante o pregao (a cada 3 min)', type: 'checkbox', checked: autoLigado(), click: (item) => { salvarAuto(item.checked); if (item.checked) autoTick(); } },
      { label: 'Atualizar so o dia de hoje agora (rapido)', click: () => autoTick(true) },
      { type: 'separator' },
      { label: 'Tempo real pelo Profit (RTD, precisa do Excel)', type: 'checkbox', checked: profitLigado(), click: (item) => {
        salvarProfit(item.checked);
        if (item.checked) { if (!ligarProfit()) { item.checked = false; salvarProfit(false); } } else pararProfit();
      } },
      { label: 'Atualizar niveis de GEX do dia', click: () => rodarScript('Atualizando o GEX', 'gex-sync.mjs', []) },
      { label: 'Atualizar ES, NQ, MYM e QQQ e o GEX deles', click: () => rodarScript('Atualizando ES, NQ, MYM e QQQ', 'us-sync.mjs', ['--gex']) },
      { label: 'Atualizar GEX com o historico dos ultimos 5 dias', click: () => rodarScript('Atualizando o GEX e o historico', 'gex-sync.mjs', ['--historico', '5']) },
      { type: 'separator' },
      { label: 'Atualizar extras pela internet (scripts e desenhos)', click: () => atualizarExtras() },
    ] },
    { label: 'Celular', submenu: [
      { label: 'Permitir abrir no celular (mesma rede Wi-Fi)', type: 'checkbox', checked: celularLigado(), click: (item) => alternarCelular(item.checked) },
      { label: 'Mostrar o endereco para o celular', enabled: celularLigado(), click: () => mostrarEnderecoCelular() },
    ] },
    { label: 'Exibir', submenu: [
      { role: 'zoomIn', label: 'Aumentar' }, { role: 'zoomOut', label: 'Diminuir' }, { role: 'resetZoom', label: 'Tamanho normal' },
      { type: 'separator' }, { role: 'toggleDevTools', label: 'Ferramentas do desenvolvedor' },
    ] },
    { label: 'Ajuda', submenu: [
      { label: 'Sobre o Quant Terminal', click: () => dialog.showMessageBox(janela, {
        type: 'info', title: 'Quant Terminal',
        message: `Quant Terminal ${app.getVersion()}`,
        detail: 'Quant Terminal (c) 2026 Lewis Jackson, licenca MIT.\nGraficos: TradingView Lightweight Charts (c) TradingView, Inc., licenca Apache 2.0.\n'
          + 'Este programa empacota o terminal para Windows, com extras de GEX, fluxo e footprint para WIN e WDO.\n'
          + `Pasta: ${PASTA}\n\nFerramenta de estudo. Nada aqui e recomendacao de investimento.`,
      }) },
    ] },
  ];
  Menu.setApplicationMenu(Menu.buildFromTemplate(modelo));
}

// ---------- atualizacao automatica durante o pregao ----------
// A cada 3 min (dias uteis, 09:03 as 18:45 de Brasilia) roda o win-sync em modo rapido: so o dia de hoje.
// O terminal pega as velas novas sozinho (a cada 10 s) e redesenha footprint e bolhas, sem recarregar a tela.
const ARQ_AUTO = () => path.join(PASTA, 'data', 'app-auto.json');
function autoLigado() { try { return JSON.parse(fs.readFileSync(ARQ_AUTO(), 'utf8')).ligado !== false; } catch { return true; } }
function salvarAuto(ligado) { fs.mkdirSync(path.dirname(ARQ_AUTO()), { recursive: true }); fs.writeFileSync(ARQ_AUTO(), JSON.stringify({ ligado })); }
let autoRodando = false;
function autoTick(forcar = false) {
  if (!janela || rodando || autoRodando || (!forcar && !autoLigado())) return;
  // com o tempo real do Profit ligado, a B3 continua vindo so para o fluxo de estrangeiros/bancos e o historico
  const b = new Date(Date.now() - 3 * 3600e3), dow = b.getUTCDay(), min = b.getUTCHours() * 60 + b.getUTCMinutes();
  if (!forcar && (dow === 0 || dow === 6 || min < 9 * 60 + 3 || min > 18 * 60 + 45)) return;
  const arq = path.join(PASTA, 'scripts', 'win-sync.mjs'); if (!fs.existsSync(arq)) return;
  autoRodando = true; let saida = '';
  const p = spawn(process.execPath, [arq, '5', 'WIN,WDO,BIT', '--rapido'], { cwd: PASTA, env: { ...process.env, ELECTRON_RUN_AS_NODE: '1' }, windowsHide: true });
  p.stdout.on('data', (d) => { saida += d; });
  p.stderr.on('data', (d) => { saida += d; });
  p.on('close', (codigo) => {
    autoRodando = false;
    const m = /Pronto WIN: .*?(\d\d:\d\d) de Brasilia/.exec(saida);
    if (janela) janela.setTitle(codigo === 0 && m ? `Quant Terminal - WIN e WDO ate ${m[1]} (B3, atraso de ~15 min; atualiza sozinho a cada 3 min)` : 'Quant Terminal - a atualizacao automatica falhou; tento de novo em 3 min');
  });
}

// ---------- tempo real pelo Profit (RTD) ----------
// Liga o profit-ponte.ps1 (Excel + formulas RTD do Profit -> data\profit) e o mt5-sync (data\profit -> grafico).
const ARQ_PROFIT = () => path.join(PASTA, 'data', 'app-profit.json');
function profitLigado() { try { return JSON.parse(fs.readFileSync(ARQ_PROFIT(), 'utf8')).ligado === true; } catch { return false; } }
function salvarProfit(ligado) { fs.mkdirSync(path.dirname(ARQ_PROFIT()), { recursive: true }); fs.writeFileSync(ARQ_PROFIT(), JSON.stringify({ ligado })); }
let procPonte = null, procVivo = null, logPonte = '', timerStatus = null;
// titulo da janela: o que a ponte esta lendo do Excel (data\profit\status.txt, gravado a cada 2 s)
function mostrarStatusProfit() {
  if (!janela || !procPonte) return;
  const arq = path.join(PASTA, 'data', 'profit', 'status.txt');
  let txt = '';
  try { const st = fs.statSync(arq); if (Date.now() - st.mtimeMs < 15000) txt = fs.readFileSync(arq, 'utf8'); } catch { /* ainda nao */ }
  if (!txt) {
    const ult = logPonte.trim().split(/\r?\n/).pop() || 'abrindo o Excel...';
    return janela.setTitle('Quant Terminal - Profit: ' + ult.slice(0, 160));
  }
  const linhas = txt.trim().split(/\r?\n/).slice(1).map((l) => l.replace(/ lido do Excel: /, ': ').replace(/\(([A-Z0-9_]+)\)/, ''));
  janela.setTitle('Quant Terminal - TEMPO REAL Profit | ' + linhas.join(' || ').slice(0, 300));
}
function pararProfit() {
  clearInterval(timerStatus); timerStatus = null;
  for (const p of [procPonte, procVivo]) { try { p && p.kill(); } catch { /* ja saiu */ } }
  procPonte = null; procVivo = null;
  try { fs.unlinkSync(path.join(PASTA, 'data', 'vivo-ativo.json')); } catch { /* ok */ }
}
function ligarProfit(avisar = true) {
  pararProfit();
  const ps1 = path.join(PASTA, 'scripts', 'profit-ponte.ps1'), sync = path.join(PASTA, 'scripts', 'mt5-sync.mjs');
  if (!fs.existsSync(ps1) || !fs.existsSync(sync)) {
    if (avisar) dialog.showMessageBox(janela, { type: 'warning', message: 'Faltam os scripts da ponte. Use antes: Dados > Atualizar extras pela internet.' });
    return false;
  }
  logPonte = '';
  procPonte = spawn('powershell.exe', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', ps1], { cwd: PASTA, windowsHide: true });
  procPonte.stdout.on('data', (d) => { logPonte = (logPonte + d).slice(-4000); });
  procPonte.stderr.on('data', (d) => { logPonte = (logPonte + d).slice(-4000); });
  procPonte.on('close', (c) => {
    procPonte = null;
    if (procVivo) { try { procVivo.kill(); } catch { /* ok */ } procVivo = null; }
    try { fs.unlinkSync(path.join(PASTA, 'data', 'vivo-ativo.json')); } catch { /* ok */ }
    if (janela) janela.setTitle('Quant Terminal - tempo real do Profit desligado');
    if (c && janela) dialog.showMessageBox(janela, { type: 'warning', title: 'Tempo real (Profit)', message: 'A ponte com o Profit parou.', detail: logPonte.trim().split(/\r?\n/).slice(-6).join('\n') });
  });
  // leitor ao vivo (data\profit -> grafico); se cair, volta sozinho enquanto a ponte estiver ligada
  const ligarVivo = () => {
    procVivo = spawn(process.execPath, [sync, '--pasta', path.join(PASTA, 'data', 'profit'), '--fuso', '0'], { cwd: PASTA, env: { ...process.env, ELECTRON_RUN_AS_NODE: '1' }, windowsHide: true });
    procVivo.stdout.on('data', () => { /* consome a saida */ });
    procVivo.stderr.on('data', () => { /* consome a saida */ });
    const este = procVivo;
    procVivo.on('close', () => { if (procVivo === este) { procVivo = null; if (procPonte) setTimeout(() => { if (procPonte && !procVivo) ligarVivo(); }, 1500); } });
  };
  ligarVivo();
  if (janela) janela.setTitle('Quant Terminal - TEMPO REAL pelo Profit (RTD): abrindo o Excel...');
  clearInterval(timerStatus); timerStatus = setInterval(mostrarStatusProfit, 3000);
  return true;
}

// ---------- inicio ----------
async function iniciar() {
  try { prepararPasta(); } catch (e) { dialog.showErrorBox('Quant Terminal', `Nao consegui preparar a pasta ${PASTA}:\n${e.message}`); return app.exit(1); }
  porta = await acharServidor();
  if (!porta) {
    ligarServidor();
    for (let k = 0; k < 60 && !porta; k++) { await new Promise((ok) => setTimeout(ok, 500)); porta = await acharServidor(); }
  }
  if (argTeste) { // teste automatico do instalador: liga, confere e sai
    fs.writeFileSync(argTeste.slice(8), porta ? `OK ${porta}` : 'FALHOU');
    await desligarServidor();
    return setTimeout(() => app.exit(porta ? 0 : 1), 2500);
  }
  if (!porta) { dialog.showErrorBox('Quant Terminal', 'O servidor do terminal nao ligou. Tente de novo; se continuar, abra o start.bat na pasta do terminal para ver o erro.'); return app.exit(1); }
  montarMenu();
  janela = new BrowserWindow({
    width: 1600, height: 900, minWidth: 900, minHeight: 600, title: 'Quant Terminal', backgroundColor: '#131722',
    icon: fs.existsSync(ICONE) ? ICONE : undefined, show: false,
    webPreferences: { contextIsolation: true, sandbox: true },
  });
  janela.once('ready-to-show', () => { janela.maximize(); janela.show(); });
  // links para fora (sites, noticias) abrem no navegador normal
  janela.webContents.setWindowOpenHandler(({ url }) => {
    if (/^https?:\/\/(localhost|127\.0\.0\.1)/.test(url)) return { action: 'allow' };
    shell.openExternal(url); return { action: 'deny' };
  });
  janela.loadURL(`http://localhost:${porta}`);
  janela.on('closed', () => { janela = null; });
  janela.on('page-title-updated', (e) => e.preventDefault()); // o titulo mostra ate que horas os dados chegaram
  setTimeout(() => autoTick(), 8000);
  setTimeout(() => atualizarExtras(true).catch(() => { /* sem internet */ }), 4000); // correcoes novas chegam sozinhas
  if (profitLigado()) setTimeout(() => ligarProfit(false), 3000);
  setInterval(() => autoTick(), 3 * 60 * 1000);
}

if (!app.requestSingleInstanceLock()) app.quit();
else {
  app.on('second-instance', () => { if (janela) { if (janela.isMinimized()) janela.restore(); janela.focus(); } });
  app.whenReady().then(iniciar);
  app.on('window-all-closed', async () => { pararProfit(); await desligarServidor(); app.quit(); });
}
