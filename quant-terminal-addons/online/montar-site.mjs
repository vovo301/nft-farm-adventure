// montar-site.mjs — monta a VERSÃO ONLINE do Quant Terminal (só gráfico e leitura) como site estático.
// Uso:  node montar-site.mjs <pasta do quant-terminal com os dados> <pasta de saída>
// O site não tem servidor: um substituto no navegador (online.js) responde às perguntas que a tela faz ao servidor,
// lendo os arquivos publicados (dados/WIN.csv, dados/WDO.csv, custom/*.js). Desenhos e listas ficam no aparelho.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const [, , origem, saida] = process.argv;
if (!origem || !saida) { console.log('Uso: node montar-site.mjs <quant-terminal> <saida>'); process.exit(1); }
const AQUI = path.dirname(fileURLToPath(import.meta.url));

function copiar(de, para) {
  fs.mkdirSync(para, { recursive: true });
  for (const n of fs.readdirSync(de)) {
    const a = path.join(de, n), b = path.join(para, n);
    if (fs.statSync(a).isDirectory()) copiar(a, b); else fs.copyFileSync(a, b);
  }
}
fs.rmSync(saida, { recursive: true, force: true });
copiar(path.join(origem, 'public'), saida);

// indicadores (com os dados embutidos: footprint, bolhas, perfil, CVD, GEX...)
const custom = path.join(saida, 'custom');
fs.mkdirSync(custom, { recursive: true });
const agora = Date.now();
const lista = [];
for (const f of fs.readdirSync(path.join(origem, 'custom'))) {
  if (f.endsWith('.json') && f !== 'index.json') { fs.copyFileSync(path.join(origem, 'custom', f), path.join(custom, f)); continue; } // dados (bigtrades.json)
  if (!f.endsWith('.js')) continue;
  fs.copyFileSync(path.join(origem, 'custom', f), path.join(custom, f));
  lista.push({ file: f, id: `custom:${f.replace(/\.js$/, '')}`, mtime: agora, error: null });
}
fs.writeFileSync(path.join(custom, 'index.json'), JSON.stringify(lista));
// footprint dos dias antigos (carregados no replay)
if (fs.existsSync(path.join(origem, 'custom', 'fp'))) copiar(path.join(origem, 'custom', 'fp'), path.join(custom, 'fp'));

// dados das velas
const dados = path.join(saida, 'dados');
fs.mkdirSync(dados, { recursive: true });
const atualizado = {};
for (const a of ['WIN', 'WDO', 'BIT']) {
  const arq = path.join(origem, 'data', 'imports', `${a}.csv`);
  if (fs.existsSync(arq)) { fs.copyFileSync(arq, path.join(dados, `${a}.csv`)); atualizado[a] = fs.readFileSync(arq, 'utf8').trim().split('\n').at(-1).slice(0, 20); }
}
fs.writeFileSync(path.join(dados, 'atualizado.json'), JSON.stringify({ em: new Date().toISOString(), ultimaVela: atualizado }));

// troca caminhos absolutos ("/js/...") por relativos, porque o site fica numa subpasta (github.io/<repositorio>/)
const trocar = (arq, pares) => {
  let t = fs.readFileSync(arq, 'utf8');
  for (const [a, b] of pares) { if (!t.includes(a)) console.log(`aviso: nao achei "${a}" em ${path.basename(arq)}`); t = t.split(a).join(b); }
  fs.writeFileSync(arq, t);
};
trocar(path.join(saida, 'index.html'), [
  ['href="/css/app.css"', 'href="css/app.css"'],
  ['src="/vendor/', 'src="vendor/'],
  ['<script type="module" src="/js/app.js"></script>', '<script src="online.js"></script>\n    <script type="module" src="js/app.js"></script>'],
  ['<title>', '<meta name="apple-mobile-web-app-capable" content="yes" />\n    <title>'],
]);
trocar(path.join(saida, 'js', 'app.js'), [
  ['import(`/custom/', 'import(`../custom/'],
  ['new EventSource("/api/events")', '({ addEventListener() {} }) /* sem alertas na versao online */'],
]);
const app = fs.readFileSync(path.join(saida, 'js', 'app.js'), 'utf8');
if (app.includes('fetch("/custom/qt-vivo.json')) trocar(path.join(saida, 'js', 'app.js'), [['fetch("/custom/qt-vivo.json', 'fetch("custom/qt-vivo.json']]);
trocar(path.join(saida, 'js', 'panels.js'), [['fetch(`/custom/', 'fetch(`custom/']]);
{ const t = fs.readFileSync(path.join(saida, 'js', 'app.js'), 'utf8').split('fetch("/custom/').join('fetch("custom/'); fs.writeFileSync(path.join(saida, 'js', 'app.js'), t); }
fs.copyFileSync(path.join(AQUI, 'online.js'), path.join(saida, 'online.js'));
// sem os dados ao vivo do MT5 na versao online: arquivo vazio para a tela nao ficar procurando
fs.writeFileSync(path.join(custom, 'qt-vivo.json'), JSON.stringify({ versao: 0, ativos: {} }));
// tela pequena: esconde a faixa de propaganda do topo
fs.appendFileSync(path.join(saida, 'css', 'app.css'), '\n/* versao online */\n#ribbon { display: none !important; }\n');
fs.writeFileSync(path.join(saida, '.nojekyll'), '');
// diretório: /inicio/ com os atalhos e /radar/ que abre sempre a versão mais nova do Radar GEX
for (const [arq, pasta] of [['inicio.html', 'inicio'], ['radar.html', 'radar']]) {
  fs.mkdirSync(path.join(saida, pasta), { recursive: true });
  fs.copyFileSync(path.join(AQUI, arq), path.join(saida, pasta, 'index.html'));
}
console.log(`Site montado em ${saida}: ${lista.length} indicadores, velas ${JSON.stringify(atualizado)}`);
