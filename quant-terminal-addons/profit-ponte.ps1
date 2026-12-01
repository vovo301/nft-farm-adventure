# profit-ponte.ps1 - WIN e WDO em TEMPO REAL do Profit (RTD) para o Quant Terminal.
# Le do Excel as cotacoes RTD do Profit (WINFUT e WDOFUT) 4 vezes por segundo e grava em
# quant-terminal\data\profit\qt_WIN_AAAAMMDD.csv (e WDO) cada lote de contratos que entrou: hora;preco;quantidade;lado
# (lado 1 = agressao compradora, -1 = vendedora, 0 = sem lado), com a agressao REAL do Profit (AGRVOLC / AGRVOLV).
# O mt5-sync.mjs le esses arquivos e atualiza o grafico (velas, footprint, bolhas) a cada 2 segundos.
#
# Duas formas (a ponte tenta nesta ordem):
#  1) Planilha que VOCE abriu: no Profit, Exportar em Tempo Real > RTD > Copiar, e cole no Excel (celula A1).
#     A ponte acha as linhas WINFUT / WDOFUT (ou DOLFUT) e as colunas Ultimo, Quantidade, Agr. Compra e Agr. Venda.
#  2) Se nao achar, abre o Excel e cria a planilha sozinha com as formulas RTD.
param([int]$IntervaloMs = 250, [string]$Win = 'WINFUT_F_0', [string]$Wdo = 'WDOFUT_F_0')
$ErrorActionPreference = 'Stop'
$raiz = Split-Path -Parent $PSScriptRoot
$pasta = Join-Path $raiz 'data\profit'
New-Item -ItemType Directory -Force -Path $pasta | Out-Null
$inv = [Globalization.CultureInfo]::InvariantCulture

function Num($v) {
  if ($v -is [double] -or $v -is [int] -or $v -is [decimal]) { return [double]$v }
  if ($null -eq $v) { return [double]::NaN }
  $s = "$v".Trim()
  if ($s -match ',') { $s = $s.Replace('.', '').Replace(',', '.') }          # 179.465,00 / 5.588,50
  elseif ($s -match '^\d{1,3}(\.\d{3})+$') { $s = $s.Replace('.', '') }     # 179.465 (milhar)
  $d = 0.0
  if ([double]::TryParse($s, [Globalization.NumberStyles]::Float, $inv, [ref]$d)) { return $d }
  return [double]::NaN
}
function SemAcento($s) { return ("$s".Normalize([Text.NormalizationForm]::FormD) -replace '\p{Mn}', '').ToLower().Trim() }
function Tentar($bloco, [int]$vezes = 20) { # o Excel recusa chamadas enquanto esta ocupado: espera e tenta de novo
  for ($i = 1; $i -le $vezes; $i++) { try { return & $bloco } catch { if ($i -eq $vezes) { throw }; Start-Sleep -Milliseconds 500 } }
}

# ---------- 1) planilha colada do Profit num Excel ja aberto ----------
function AcharColada() {
  try { $xl = [Runtime.InteropServices.Marshal]::GetActiveObject('Excel.Application') } catch { return $null }
  foreach ($wb in $xl.Workbooks) {
    foreach ($sh in $wb.Worksheets) {
      $uso = $sh.UsedRange
      $nl = [Math]::Min($uso.Rows.Count + $uso.Row, 60); $nc = [Math]::Min($uso.Columns.Count + $uso.Column, 40)
      for ($l = 1; $l -le $nl; $l++) {
        $col = @{}
        for ($c = 1; $c -le $nc; $c++) {
          $h = SemAcento $sh.Cells.Item($l, $c).Text
          if ($h -eq 'ultimo') { $col.ult = $c } elseif ($h -eq 'quantidade') { $col.qtt = $c }
          elseif ($h -eq 'agr. compra') { $col.agc = $c } elseif ($h -eq 'agr. venda') { $col.agv = $c }
          elseif ($h -eq 'asset' -or $h -eq 'ativo') { $col.ativo = $c }
        }
        if (-not ($col.ult -and $col.qtt)) { continue }
        if (-not $col.ativo) { $col.ativo = 1 }
        $fontes = @()
        for ($k = $l + 1; $k -le $nl; $k++) {
          $nome = ("" + $sh.Cells.Item($k, $col.ativo).Text).ToUpper()
          $a = if ($nome -like 'WIN*') { 'WIN' } elseif ($nome -like 'WDO*') { 'WDO' } elseif ($nome -like 'DOL*') { 'WDO' } else { $null }
          if ($a -and -not ($fontes | Where-Object { $_.ativo -eq $a })) { $fontes += @{ ativo = $a; nome = $nome; sh = $sh; lin = $k; col = $col } }
        }
        if ($fontes.Count) { return $fontes }
      }
    }
  }
  return $null
}

# ---------- 2) cria a planilha sozinha ----------
function CriarPlanilha() {
  $xl = New-Object -ComObject Excel.Application
  $xl.Visible = $true
  $xl.DisplayAlerts = $false
  Start-Sleep -Seconds 2
  $wb = Tentar { $xl.Workbooks.Add() }
  $sh = Tentar { $wb.Worksheets.Item(1) }
  $cab = @('Asset', 'Ultimo', 'Quantidade', 'Agr. Compra', 'Agr. Venda', 'Negocios', 'Hora')
  $cod = @('', 'ULT', 'QTT', 'AGRVOLC', 'AGRVOLV', 'NEG', 'HOR')
  for ($c = 0; $c -lt $cab.Count; $c++) { $cc = $c + 1; Tentar { $sh.Cells.Item(1, $cc).Value2 = $cab[$c] } | Out-Null }
  $lin = 1; $fontes = @()
  foreach ($par in @(@('WIN', $Win), @('WDO', $Wdo))) {
    $lin++; $l = $lin
    Tentar { $sh.Cells.Item($l, 1).Value2 = $par[1] } | Out-Null
    for ($c = 1; $c -lt $cab.Count; $c++) {
      $cc = $c + 1
      $en = '=RTD("RTDTrading.RTDServer",,"' + $par[1] + '","' + $cod[$c] + '")'
      $pt = '=RTD("RTDTrading.RTDServer";;"' + $par[1] + '";"' + $cod[$c] + '")'
      try { Tentar { $sh.Cells.Item($l, $cc).Formula = $en } 6 | Out-Null }
      catch { Tentar { $sh.Cells.Item($l, $cc).FormulaLocal = $pt } 6 | Out-Null }
    }
    $fontes += @{ ativo = $par[0]; nome = $par[1]; sh = $sh; lin = $l; col = @{ ult = 2; qtt = 3; agc = 4; agv = 5; ativo = 1 } }
  }
  try { $xl.RTD.ThrottleInterval = 0 } catch { }
  Tentar { $sh.Cells.Item(5, 1).Value2 = 'Deixe esta planilha aberta (pode minimizar). Fechar o Excel desliga o tempo real.' } | Out-Null
  return $fontes
}

$fontes = AcharColada
if ($fontes) { Write-Host ("Usando a planilha do Profit que ja esta aberta no Excel: " + (($fontes | ForEach-Object { $_.nome }) -join ', ')) }
else {
  try { $fontes = CriarPlanilha; Write-Host 'Criei a planilha RTD no Excel.' }
  catch {
    Write-Host ('Nao consegui criar a planilha no Excel (' + $_.Exception.Message + ').')
    Write-Host 'Faca assim: no Profit, Exportar em Tempo Real > marque RTD > Copiar; abra o Excel e cole na celula A1.'
    Write-Host 'A ponte fica esperando essa planilha...'
    while (-not $fontes) { Start-Sleep -Seconds 5; $fontes = AcharColada }
    Write-Host ("Achei a planilha: " + (($fontes | ForEach-Object { $_.nome }) -join ', '))
  }
}
if ($fontes | Where-Object { $_.nome -like 'DOL*' }) { Write-Host 'Aviso: DOLFUT e o dolar cheio (contratos 5x maiores que o WDO). Para o mini dolar use WDOFUT no Profit.' }
if ($fontes | Where-Object { -not $_.col.agc }) { Write-Host 'Aviso: sem as colunas Agr. Compra / Agr. Venda o lado do agressor sera estimado pelo preco.' }

Write-Host 'Ponte Profit -> Quant Terminal ligada. Deixe o Profit e o Excel abertos durante o pregao.'
$est = @{}
$ultimoAviso = [DateTime]::MinValue
$falhas = 0
while ($true) {
  $dia = [DateTime]::UtcNow.AddHours(-3).ToString('yyyyMMdd')
  foreach ($f in $fontes) {
    $a = $f.ativo
    try {
      $sh = $f.sh; $l = $f.lin; $col = $f.col
      $ult = Num $sh.Cells.Item($l, $col.ult).Value2
      $qtt = Num $sh.Cells.Item($l, $col.qtt).Value2
      $agc = if ($col.agc) { Num $sh.Cells.Item($l, $col.agc).Value2 } else { [double]::NaN }
      $agv = if ($col.agv) { Num $sh.Cells.Item($l, $col.agv).Value2 } else { [double]::NaN }
      $falhas = 0
    } catch {
      $falhas++
      if ($falhas -gt 40) { Write-Host 'O Excel foi fechado ou parou de responder: tempo real desligado.'; exit 0 }
      continue
    }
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
    $txt = ($fontes | ForEach-Object { $x = $est[$_.ativo]; if ($x) { "$($_.ativo) $($x.ult) (qtd $($x.qtt), agr $($x.agc)/$($x.agv))" } else { "$($_.ativo) sem dados do Profit ainda" } }) -join ' | '
    Write-Host "$([DateTime]::UtcNow.AddHours(-3).ToString('HH:mm:ss')) $txt"
  }
  Start-Sleep -Milliseconds $IntervaloMs
}
