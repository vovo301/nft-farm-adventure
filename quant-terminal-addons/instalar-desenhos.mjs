// instalar-desenhos.mjs — instala (ou atualiza) no terminal os desenhos extras: perfil de strikes, etiquetas de GEX,
// perfil de volume, footprint (também como tipo de gráfico), bolhas, posição long/short e botão da legenda.
// O programa do Windows roda isto ao abrir. Manual: node scripts/instalar-desenhos.mjs
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { instalarDesenhos } from './qt-desenhos.mjs';
const r = instalarDesenhos(path.join(path.dirname(fileURLToPath(import.meta.url)), '..'));
console.log(r === 'instalado' ? 'Desenhos extras instalados.' : r === 'ok' ? 'Desenhos extras ja estavam instalados.' : 'Aviso: ' + r);
