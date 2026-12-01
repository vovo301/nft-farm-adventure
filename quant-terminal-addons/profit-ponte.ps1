# profit-ponte.ps1 - WIN e WDO em TEMPO REAL do Profit (RTD) para o Quant Terminal.
# Abre o Excel com as formulas RTD do Profit (WINFUT e WDOFUT), le os valores 4 vezes por segundo e grava em
# quant-terminal\data\profit\qt_WIN_AAAAMMDD.csv (e WDO) cada lote de contratos que entrou: hora;preco;quantidade;lado
# (lado 1 = agressao compradora, -1 = vendedora, 0 = sem lado), com a agressao REAL do Profit (AGRVOLC / AGRVOLV).
# O mt5-sync.mjs le esses arquivos e atualiza o grafico (velas, footprint, bolhas) a cada 2 segundos.
# Precisa: Profit aberto e logado, com "Exportar em Tempo Real (RTD/DDE)" disponivel, e o Excel instalado.
# Uso (o programa do Windows faz isso pelo menu Dados):  powershell -ExecutionPolicy Bypass -File profit-ponte.ps1
param([int]$IntervaloMs = 250, [string]$Win = 'WINFUT_F_0', [string]$Wdo = 'WDOFUT_F_0')
$ErrorActionPreference = 'Stop'
$raiz = Split-Path -Parent $PSScriptRoot
$pasta = Join-Path $raiz 'data\profit'
New-Item -ItemType Directory -Force -Path $pasta | Out-Null
$inv = [Globalization.CultureInfo]::InvariantCulture
$ativos = [ordered]@{ WIN = $Win; WDO = $Wdo }
$campos = @('ULT', 'QTT', 'AGRVOLC', 'AGRVOLV', 'NEG', 'HOR')

try { $xl = New-Object -ComObject Excel.Application }
catch { Write-Host 'Nao achei o Excel neste computador. A ponte com o Profit (RTD) precisa do Excel instalado.'; exit 1 }
$xl.Visible = $true
$xl.DisplayAlerts = $false
$wb = $xl.Workbooks.Add()
$sh = $wb.Worksheets.Item(1)
$sh.Name = 'Profit RTD'
$sh.Cells.Item(1, 1).Value2 = 'Ativo'
for ($c = 0; $c -lt $campos.Count; $c++) { $sh.Cells.Item(1, $c + 2).Value2 = $campos[$c] }
$r = 1
foreach ($a in $ativos.Keys) {
  $r++
  $sh.Cells.Item($r, 1).Value2 = $a
  for ($c = 0; $c -lt $campos.Count; $c++) {
    $sh.Cells.Item($r, $c + 2).Formula = '=RTD("RTDTrading.RTDServer",,"' + $ativos[$a] + '","' + $campos[$c] + '")'
  }
}
$sh.Cells.Item(5, 1).Value2 = 'Deixe esta planilha aberta: o Quant Terminal le daqui. Pode minimizar o Excel. Fechar = desligar o tempo real.'
try { $xl.RTD.ThrottleInterval = 0 } catch { }

function Num($v) {
  if ($v -is [double] -or $v -is [int]) { return [double]$v }
  if ($null -eq $v) { return [double]::NaN }
  $s = "$v".Trim()
  if ($s -match ',') { $s = $s.Replace('.', '').Replace(',', '.') }          # 179.465,00 / 5.588,50
  elseif ($s -match '^\d{1,3}(\.\d{3})+$') { $s = $s.Replace('.', '') }     # 179.465 (milhar)
  $d = 0.0
  if ([double]::TryParse($s, [Globalization.NumberStyles]::Float, $inv, [ref]$d)) { return $d }
  return [double]::NaN
}

Write-Host 'Ponte Profit -> Quant Terminal ligada. Deixe o Profit e o Excel abertos durante o pregao.'
$est = @{}
$ultimoAviso = [DateTime]::MinValue
while ($true) {
  try { $null = $wb.Name } catch { Write-Host 'O Excel foi fechado: tempo real desligado.'; exit 0 }
  $dia = [DateTime]::UtcNow.AddHours(-3).ToString('yyyyMMdd')
  $r = 1
  foreach ($a in $ativos.Keys) {
    $r++
    try { $vals = $sh.Range($sh.Cells.Item($r, 2), $sh.Cells.Item($r, 1 + $campos.Count)).Value2 } catch { continue }
    $ult = Num $vals[1, 1]; $qtt = Num $vals[1, 2]; $agc = Num $vals[1, 3]; $agv = Num $vals[1, 4]
    if (-not ($ult -gt 0) -or -not ($qtt -ge 0)) { continue }
    if ([double]::IsNaN($agc)) { $agc = 0 }; if ([double]::IsNaN($agv)) { $agv = 0 }
    $e = $est[$a]
    if ($null -eq $e -or $e.dia -ne $dia -or $qtt -lt $e.qtt) {
      $est[$a] = @{ qtt = $qtt; agc = $agc; agv = $agv; ult = $ult; dia = $dia }
      continue
    }
    $dq = [Math]::Round($qtt - $e.qtt)
    if ($dq -gt 0) {
      $dc = [Math]::Max(0, $agc - $e.agc); $dv = [Math]::Max(0, $agv - $e.agv)
      if (($dc + $dv) -gt 0) { $qc = [Math]::Round($dq * $dc / ($dc + $dv)); $qv = $dq - $qc }
      elseif ($ult -gt $e.ult) { $qc = $dq; $qv = 0 }
      elseif ($ult -lt $e.ult) { $qc = 0; $qv = $dq }
      else { $qc = 0; $qv = 0 }
      $q0 = $dq - $qc - $qv
      $ms = [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()
      $p = $ult.ToString($inv)
      $txt = ''
      if ($qc -gt 0) { $txt += "$ms;$p;$qc;1`n" }
      if ($qv -gt 0) { $txt += "$ms;$p;$qv;-1`n" }
      if ($q0 -gt 0) { $txt += "$ms;$p;$q0;0`n" }
      if ($txt) { [IO.File]::AppendAllText((Join-Path $pasta "qt_${a}_$dia.csv"), $txt) }
    }
    $est[$a] = @{ qtt = $qtt; agc = $agc; agv = $agv; ult = $ult; dia = $dia }
  }
  if (([DateTime]::UtcNow - $ultimoAviso).TotalSeconds -ge 60) {
    $ultimoAviso = [DateTime]::UtcNow
    $txt = ($ativos.Keys | ForEach-Object { if ($est[$_]) { "$_ $($est[$_].ult) (qtd $($est[$_].qtt))" } else { "$_ sem dados do Profit ainda" } }) -join ' | '
    Write-Host "$([DateTime]::UtcNow.AddHours(-3).ToString('HH:mm:ss')) $txt"
  }
  Start-Sleep -Milliseconds $IntervaloMs
}
