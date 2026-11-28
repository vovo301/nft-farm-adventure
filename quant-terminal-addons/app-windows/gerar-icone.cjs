// Gera build/icon.ico (256x256): velas verdes e vermelhas num fundo escuro arredondado.
const fs = require('node:fs'), path = require('node:path'), zlib = require('node:zlib');
function png(T, px) {
  const crc = (b) => { let c = ~0; for (const x of b) { c ^= x; for (let k = 0; k < 8; k++) c = (c >>> 1) ^ (0xedb88320 & -(c & 1)); } return ~c >>> 0; };
  const bloco = (tipo, dados) => { const t = Buffer.from(tipo), l = Buffer.alloc(4), c = Buffer.alloc(4); l.writeUInt32BE(dados.length); c.writeUInt32BE(crc(Buffer.concat([t, dados]))); return Buffer.concat([l, t, dados, c]); };
  const cab = Buffer.alloc(13); cab.writeUInt32BE(T, 0); cab.writeUInt32BE(T, 4); cab[8] = 8; cab[9] = 6;
  const lin = Buffer.alloc(T * (T * 4 + 1));
  for (let y = 0; y < T; y++) { lin[y * (T * 4 + 1)] = 0; px.copy(lin, y * (T * 4 + 1) + 1, y * T * 4, (y + 1) * T * 4); }
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), bloco('IHDR', cab), bloco('IDAT', zlib.deflateSync(lin)), bloco('IEND', Buffer.alloc(0))]);
}
const T = 256, E = T / 64, px = Buffer.alloc(T * T * 4);
const pinta = (x0, y0, x1, y1, r, g, b) => { for (let y = Math.round(y0); y < Math.round(y1); y++) for (let x = Math.round(x0); x < Math.round(x1); x++) { const i = (y * T + x) * 4; px[i] = r; px[i + 1] = g; px[i + 2] = b; px[i + 3] = 255; } };
for (let y = 0; y < T; y++) for (let x = 0; x < T; x++) {
  const dx = Math.max(0, Math.abs(x - (T - 1) / 2) - 22 * E), dy = Math.max(0, Math.abs(y - (T - 1) / 2) - 22 * E);
  if (dx * dx + dy * dy <= 100 * E * E) pinta(x, y, x + 1, y + 1, 19, 23, 34);
}
for (const [x, a, b, verde] of [[12, 30, 46, 0], [23, 20, 40, 1], [34, 26, 50, 0], [45, 12, 32, 1]]) {
  const [r, g, bl] = verde ? [38, 166, 154] : [239, 83, 80];
  pinta((x + 3) * E, (a - 5) * E, (x + 5) * E, (b + 5) * E, r, g, bl);
  pinta(x * E, a * E, (x + 8) * E, b * E, r, g, bl);
}
const img = png(T, px), ico = Buffer.alloc(22);
ico.writeUInt16LE(0, 0); ico.writeUInt16LE(1, 2); ico.writeUInt16LE(1, 4);
ico[6] = 0; ico[7] = 0; ico.writeUInt16LE(1, 10); ico.writeUInt16LE(32, 12); ico.writeUInt32LE(img.length, 14); ico.writeUInt32LE(22, 18);
fs.mkdirSync(path.join(__dirname, 'build'), { recursive: true });
fs.writeFileSync(path.join(__dirname, 'build', 'icon.ico'), Buffer.concat([ico, img]));
fs.copyFileSync(path.join(__dirname, 'LICENSE.txt'), path.join(__dirname, 'build', 'license.txt'));
console.log('build/icon.ico e build/license.txt gerados');
