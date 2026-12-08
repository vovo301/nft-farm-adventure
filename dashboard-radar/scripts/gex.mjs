// Gera gex.json com os níveis GEX calculados a partir dos arquivos públicos da B3.
// Uso: node scripts/gex.mjs [AAAA-MM-DD]
// Se a B3 vier incompleta num dia (ex.: sem preços das opções de IBOV), o ativo que sumiu fica com os
// níveis do gex.json anterior (marcado com "herdadoDe"), em vez de desaparecer do Radar.
import { calcularGex } from '../api/_gex.js';
import fs from 'node:fs';
const arq = new URL('../gex.json', import.meta.url);
let ant = null; try { ant = JSON.parse(fs.readFileSync(arq, 'utf8')); } catch { /* primeiro */ }
const out = await calcularGex({ data: process.argv[2], log: (m) => console.error(m) });
if (ant && ant.ativos) for (const [tk, a] of Object.entries(ant.ativos)) {
  if (out.ativos[tk]) continue;
  const de = a.herdadoDe || ant.dataArquivos;
  const dias = (Date.parse(out.dataArquivos) - Date.parse(de)) / 864e5; if (!(dias <= 7)) continue; // no maximo 1 semana
  out.ativos[tk] = { ...a, herdadoDe: de };
  out.avisos.push(`${tk === 'WIN' ? 'IBOV/WIN' : tk}: a B3 veio incompleta em ${out.dataArquivos}; mantidos os níveis de ${de}`);
}
fs.writeFileSync(arq, JSON.stringify(out));
for (const [tk, a] of Object.entries(out.ativos)) console.log(tk, a.regime, 'spot', a.spotRef.toFixed(2), 'flip', a.flip && a.flip.toFixed(2), 'PW', a.pw1, 'CW', a.cw1, 'bloco', a.block, 'EM', a.emMin.toFixed(2), '-', a.emMax.toFixed(2), 'IV', (a.ivAtm * 100).toFixed(1) + '%', 'net', (a.netGex / 1e6).toFixed(1) + 'M', 'n', a.nOpcoes, a.herdadoDe ? '(herdado de ' + a.herdadoDe + ')' : '');
console.log('avisos', out.avisos, 'data', out.dataArquivos, 'DI', out.taxaDi);
