// criar-app.mjs — transforma o Quant Terminal num "aplicativo" do Windows, sem instalar nada.
// Coloque em quant-terminal\scripts e rode uma vez:  node scripts/criar-app.mjs
// Cria na Área de Trabalho (e no Menu Iniciar):
//   "Quant Terminal"         liga o servidor escondido (sem janela preta) e abre o terminal numa janela própria,
//                            sem barra de endereço nem abas (modo aplicativo do Microsoft Edge)
//   "Fechar Quant Terminal"  desliga o servidor
import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';
import { execFileSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const RAIZ = path.resolve(path.join(path.dirname(fileURLToPath(import.meta.url)), '..'));
if (process.platform !== 'win32') { console.log('Este script e para Windows.'); process.exit(1); }
if (!fs.existsSync(path.join(RAIZ, 'server.js'))) { console.log(`Nao achei o server.js em ${RAIZ}. Coloque este arquivo em quant-terminal\\scripts.`); process.exit(1); }
const node = process.execPath; // o node.exe que esta rodando agora

// ---------- 1) os dois "programas" (VBScript roda sem janela preta) ----------
const abrir = `' Quant Terminal: liga o servidor escondido (se ainda nao estiver ligado) e abre a janela do aplicativo.
Option Explicit
Dim sh, pasta, porta, p, t
Set sh = CreateObject("WScript.Shell")
pasta = "${RAIZ}"

Function Achar()
  ' procura um Quant Terminal ja rodando (portas 3777 a 3797)
  Dim h, q
  Achar = 0
  For q = 3777 To 3797
    On Error Resume Next
    Set h = CreateObject("MSXML2.ServerXMLHTTP.6.0")
    h.setTimeouts 300, 300, 500, 500
    h.Open "GET", "http://127.0.0.1:" & q & "/api/health", False
    h.Send
    If Err.Number = 0 Then
      If h.Status = 200 And InStr(h.responseText, "quant-terminal") > 0 Then
        Achar = q
        Exit Function
      End If
    End If
    Err.Clear
    On Error GoTo 0
  Next
End Function

porta = Achar()
If porta = 0 Then
  sh.CurrentDirectory = pasta
  sh.Run """${node}"" server.js", 0, False   ' 0 = sem janela
  For t = 1 To 40
    WScript.Sleep 500
    porta = Achar()
    If porta > 0 Then Exit For
  Next
End If
If porta = 0 Then
  MsgBox "O Quant Terminal nao ligou. Abra o start.bat na pasta " & pasta & " para ver o erro.", 48, "Quant Terminal"
  WScript.Quit 1
End If
sh.Run "msedge --app=http://localhost:" & porta & " --window-size=1600,900", 1, False
`;
const fechar = `' Fecha o Quant Terminal (desliga o servidor que roda escondido).
Set sh = CreateObject("WScript.Shell")
sh.CurrentDirectory = "${RAIZ}"
sh.Run """${node}"" scripts\\stop.js", 0, True
MsgBox "Quant Terminal fechado.", 64, "Quant Terminal"
`;
fs.writeFileSync(path.join(RAIZ, 'Quant Terminal.vbs'), abrir.replace(/\n/g, '\r\n'), 'latin1');
fs.writeFileSync(path.join(RAIZ, 'Fechar Quant Terminal.vbs'), fechar.replace(/\n/g, '\r\n'), 'latin1');

// ---------- 2) icone (velas verdes e vermelhas num fundo escuro), gerado aqui mesmo ----------
function png(tam, px) {
  const crc = (b) => { let c = ~0; for (const x of b) { c ^= x; for (let k = 0; k < 8; k++) c = (c >>> 1) ^ (0xedb88320 & -(c & 1)); } return ~c >>> 0; };
  const bloco = (tipo, dados) => { const t = Buffer.from(tipo), l = Buffer.alloc(4), c = Buffer.alloc(4); l.writeUInt32BE(dados.length); c.writeUInt32BE(crc(Buffer.concat([t, dados]))); return Buffer.concat([l, t, dados, c]); };
  const cab = Buffer.alloc(13); cab.writeUInt32BE(tam, 0); cab.writeUInt32BE(tam, 4); cab[8] = 8; cab[9] = 6;
  const linhas = Buffer.alloc(tam * (tam * 4 + 1));
  for (let y = 0; y < tam; y++) { linhas[y * (tam * 4 + 1)] = 0; px.copy(linhas, y * (tam * 4 + 1) + 1, y * tam * 4, (y + 1) * tam * 4); }
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), bloco('IHDR', cab), bloco('IDAT', zlib.deflateSync(linhas)), bloco('IEND', Buffer.alloc(0))]);
}
const T = 64, px = Buffer.alloc(T * T * 4);
const pinta = (x0, y0, x1, y1, r, g, b) => { for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) { const i = (y * T + x) * 4; px[i] = r; px[i + 1] = g; px[i + 2] = b; px[i + 3] = 255; } };
for (let y = 0; y < T; y++) for (let x = 0; x < T; x++) { // fundo arredondado
  const dx = Math.max(0, Math.abs(x - 31.5) - 22), dy = Math.max(0, Math.abs(y - 31.5) - 22);
  if (dx * dx + dy * dy <= 100) pinta(x, y, x + 1, y + 1, 19, 23, 34);
}
const velas = [[12, 30, 46, 0], [23, 20, 40, 1], [34, 26, 50, 0], [45, 12, 32, 1]]; // x, topo, base, verde?
for (const [x, a, b, verde] of velas) {
  const [r, g, bl] = verde ? [38, 166, 154] : [239, 83, 80];
  pinta(x + 3, a - 5, x + 5, b + 5, r, g, bl); // pavio
  pinta(x, a, x + 8, b, r, g, bl);              // corpo
}
const img = png(T, px), ico = Buffer.alloc(22);
ico.writeUInt16LE(0, 0); ico.writeUInt16LE(1, 2); ico.writeUInt16LE(1, 4);
ico[6] = T; ico[7] = T; ico.writeUInt16LE(1, 10); ico.writeUInt16LE(32, 12); ico.writeUInt32LE(img.length, 14); ico.writeUInt32LE(22, 18);
const icone = path.join(RAIZ, 'quant-terminal.ico');
fs.writeFileSync(icone, Buffer.concat([ico, img]));

// ---------- 3) atalhos na Área de Trabalho e no Menu Iniciar ----------
const ps = `
$sh = New-Object -ComObject WScript.Shell
$lugares = @([Environment]::GetFolderPath('Desktop'), [Environment]::GetFolderPath('Programs'))
foreach ($l in $lugares) {
  foreach ($a in @(@('Quant Terminal', 'Quant Terminal.vbs'), @('Fechar Quant Terminal', 'Fechar Quant Terminal.vbs'))) {
    $lnk = $sh.CreateShortcut((Join-Path $l ($a[0] + '.lnk')))
    $lnk.TargetPath = Join-Path $env:WINDIR 'System32\\wscript.exe'
    $lnk.Arguments = '"' + (Join-Path '${RAIZ}' $a[1]) + '"'
    $lnk.WorkingDirectory = '${RAIZ}'
    $lnk.IconLocation = '${icone}'
    $lnk.Description = $a[0]
    $lnk.Save()
  }
}
Write-Output ([Environment]::GetFolderPath('Desktop'))
`;
const desk = execFileSync('powershell.exe', ['-NoProfile', '-NonInteractive', '-Command', ps], { encoding: 'utf8' }).trim();
console.log('Pronto! Criei os atalhos "Quant Terminal" e "Fechar Quant Terminal":');
console.log(`  na Area de Trabalho (${desk}) e no Menu Iniciar.`);
console.log('Clique duas vezes em "Quant Terminal" para abrir. Ele abre numa janela propria, sem o navegador.');
