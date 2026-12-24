# profit-ponte.ps1 - WIN e WDO em TEMPO REAL do Profit (RTD) para o Quant Terminal.
# Le do Excel as cotacoes RTD do Profit (WINFUT e WDOFUT) 4 vezes por segundo e grava em
# quant-terminal\data\profit\qt_WIN_AAAAMMDD.csv (e WDO) cada lote de contratos que entrou: hora;preco;quantidade;lado
# (lado 1 = agressao compradora, -1 = vendedora, 0 = sem lado), com a agressao REAL do Profit (AGRVOLC / AGRVOLV).
# O mt5-sync.mjs le esses arquivos e atualiza o grafico (velas, footprint, bolhas) a cada 2 segundos.
#
# Usa a SUA planilha (profit-rtd.xlsx, em Documentos ou subpastas): no Profit, Exportar em Tempo Real > RTD > Copiar,
# colado no Excel. Abre essa planilha no EXCEL da Microsoft (EXCEL.EXE, nao o WPS) e acha as linhas WINFUT / WDOFUT
# (ou DOLFUT) e as colunas Ultimo, Quantidade, Agr. Compra e Agr. Venda.
# EUA ao vivo (BlackArrow): no BlackArrow, Exportar em Tempo Real > RTD > Copiar com ESFUT, NQFUT, MYMZ6 (ou MYMFUT) e QQQ,
# colado em OUTRA aba da mesma planilha (celula A1). O ultimo preco vai para data\profit\cotacoes.json e o us-sync.mjs
# faz as velas de 1 min do ES, NQ, MYM e QQQ andarem em tempo real (o Yahoo, com atraso, fica so para o historico).
# Book (mapa de calor): no Profit, Livro de Ofertas do WINFUT > Exportar para o Excel (RTD), colado numa aba chamada
# "livro WIN" (e outra "livro WDO"), celula A1. A ponte acha as colunas de preco e quantidade de compra e de venda
# e grava uma foto a cada 2 s em data\profit\qt_book_WIN_AAAAMMDD.csv (tempo;preco:qtd:lado|...).
param([int]$IntervaloMs = 250, [string]$Arquivo = '', [string]$Win = 'WINFUT_F_0', [string]$Wdo = 'WDOFUT_F_0')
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

# ---------- a planilha profit-rtd e o Excel da Microsoft ----------
function AcharArquivo() {
  if ($Arquivo -and (Test-Path -LiteralPath $Arquivo)) { return (Resolve-Path -LiteralPath $Arquivo).Path }
  $cfg = Join-Path $raiz 'data\profit-arquivo.txt'
  if (Test-Path $cfg) { $c = (Get-Content -LiteralPath $cfg -Encoding UTF8 -TotalCount 1).Trim(); if ($c -and (Test-Path -LiteralPath $c)) { return $c } }
  foreach ($base in @([Environment]::GetFolderPath('MyDocuments'), (Join-Path $env:USERPROFILE 'Documents'), (Join-Path $env:USERPROFILE 'OneDrive'), (Join-Path $env:USERPROFILE 'Desktop'))) {
    if (-not $base -or -not (Test-Path -LiteralPath $base)) { continue }
    $f = Get-ChildItem -LiteralPath $base -Recurse -Depth 4 -File -ErrorAction SilentlyContinue |
      Where-Object { $_.Name -notlike '~$*' } | Where-Object { $_.Name -like 'profit-rtd*.xls*' -or $_.Name -like 'profit rtd*.xls*' -or $_.Name -like 'profit_rtd*.xls*' } |
      Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($f) { return $f.FullName }
  }
  return $null
}
# planilha do BlackArrow (ESFUT, NQFUT, MYMZ6, QQQ...): qualquer .xlsx com "blackarrow" no nome ou numa pasta "blackarrow"
# (ex.: Documentos\cotacoes b3\blackarrow\Pasta1.xlsx), ou o caminho escrito em data\blackarrow-arquivo.txt
function AcharBlackArrow() {
  $cfg = Join-Path $raiz 'data\blackarrow-arquivo.txt'
  if (Test-Path $cfg) { $c = (Get-Content -LiteralPath $cfg -Encoding UTF8 -TotalCount 1).Trim(); if ($c -and (Test-Path -LiteralPath $c)) { return $c } }
  foreach ($base in @([Environment]::GetFolderPath('MyDocuments'), (Join-Path $env:USERPROFILE 'Documents'), (Join-Path $env:USERPROFILE 'OneDrive'), (Join-Path $env:USERPROFILE 'Desktop'))) {
    if (-not $base -or -not (Test-Path -LiteralPath $base)) { continue }
    $f = Get-ChildItem -LiteralPath $base -Recurse -Depth 4 -File -ErrorAction SilentlyContinue |
      Where-Object { $_.Name -like '*.xls*' -and $_.Name -notlike '~$*' -and ($_.FullName -replace '[\s_-]', '') -like '*blackarrow*' } |
      Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($f) { return $f.FullName }
  }
  return $null
}
function AbrirNoExcel($excel, $arq) {
  # abre a planilha no Excel da Microsoft (se ja estiver aberta, so traz para frente)
  Start-Process -FilePath $excel -ArgumentList ('"' + $arq + '"')
  # espera a janela do EXCEL mostrar a planilha (pegar o arquivo antes disso poderia abrir no WPS)
  $nomeArq = [IO.Path]::GetFileNameWithoutExtension($arq)
  $pronto = $false
  for ($i = 0; $i -lt 90 -and -not $pronto; $i++) {
    Start-Sleep -Seconds 1
    $pronto = [bool](Get-Process -Name EXCEL -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowTitle -like "*$nomeArq*" })
    if (-not $pronto) { try { $x = [Runtime.InteropServices.Marshal]::GetActiveObject('Excel.Application'); foreach ($w in $x.Workbooks) { if ($w.FullName -eq $arq) { $pronto = $true } } } catch { } }
  }
  $wb = $null
  for ($i = 0; $i -lt 20 -and $pronto -and -not $wb; $i++) {
    try { $wb = [Runtime.InteropServices.Marshal]::BindToMoniker($arq); $null = $wb.Name } catch { $wb = $null; Start-Sleep -Seconds 1 }
  }
  return $wb
}
function AcharExcel() {
  foreach ($k in @('HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\App Paths\excel.exe', 'HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\App Paths\excel.exe')) {
    try { $v = (Get-ItemProperty -LiteralPath $k -ErrorAction Stop).'(default)'; if ($v -and (Test-Path -LiteralPath $v)) { return $v } } catch { }
  }
  foreach ($p in @("$env:ProgramFiles\Microsoft Office\root\Office16\EXCEL.EXE", "${env:ProgramFiles(x86)}\Microsoft Office\root\Office16\EXCEL.EXE",
                    "$env:ProgramFiles\Microsoft Office\Office16\EXCEL.EXE", "${env:ProgramFiles(x86)}\Microsoft Office\Office16\EXCEL.EXE",
                    "$env:ProgramFiles\Microsoft Office\root\Office15\EXCEL.EXE")) { if ($p -and (Test-Path -LiteralPath $p)) { return $p } }
  return $null
}
function FontesDaPasta($wb) {
  $todas = @() # todas as abas: Profit (WIN, WDO...) e BlackArrow (ESFUT, NQFUT, MYMZ6, QQQ...) podem estar em abas diferentes
  foreach ($sh in $wb.Worksheets) {
    $uso = $sh.UsedRange
    $nl = [Math]::Min($uso.Rows.Count + $uso.Row, 400); $nc = [Math]::Min($uso.Columns.Count + $uso.Column, 40) # ate 400 linhas (antes 60: ativo no fim da planilha ficava de fora)
    for ($l = 1; $l -le $nl; $l++) {
      $col = @{}
      for ($c = 1; $c -le $nc; $c++) {
        $h = SemAcento $sh.Cells.Item($l, $c).Text
        if ($h -eq 'ultimo') { $col.ult = $c } elseif ($h -eq 'quantidade') { $col.qtt = $c }
        elseif ($h -eq 'agr. compra') { $col.agc = $c } elseif ($h -eq 'agr. venda') { $col.agv = $c }
        elseif ($h -eq 'asset' -or $h -eq 'ativo') { $col.ativo = $c }
        elseif ($h -eq 'negocios') { $col.neg = $c }
        elseif ($h -eq 'variacao') { $col.var = $c }
      }
      if (-not $col.ult) { continue }
      $soPreco = -not $col.qtt # sem a coluna Quantidade: so o ultimo preco de cada linha
      if (-not $col.ativo) { $col.ativo = 1 }
      $fontes = @(); $temWdo = $false
      for ($k = $l + 1; $k -le $nl; $k++) { if (("" + $sh.Cells.Item($k, $col.ativo).Text).ToUpper().Trim() -like 'WDO*') { $temWdo = $true } }
      for ($k = $l + 1; $k -le $nl; $k++) {
        $nome = ("" + $sh.Cells.Item($k, $col.ativo).Text).ToUpper().Trim() -replace '\s+', '' # 'MGC 7' -> 'MGC7'
        if (-not $nome) { continue }
        $extra = $false
        $a = if ($nome -like 'WIN*') { 'WIN' } elseif ($nome -like 'WDO*') { 'WDO' } elseif ($nome -like 'DOL*' -and -not $temWdo) { 'WDO' } elseif ($nome -like 'BIT*') { 'BIT' }
          # EUA (BlackArrow): negocios com agressao -> footprint e big trades do CSV:ES, NQ, MYM e QQQ (o micro MES/MNQ fica so no preco)
          elseif ($nome -match '^ES(FUT|[FGHJKMNQUVXZ]\d{1,2})$') { 'ES' } elseif ($nome -match '^NQ(FUT|[FGHJKMNQUVXZ]\d{1,2})$') { 'NQ' } elseif ($nome -match '^MNQ(FUT|[FGHJKMNQUVXZ]\d{1,2})$') { 'MNQ' }
          elseif ($nome -match '^MYM(FUT|[FGHJKMNQUVXZ]\d{1,2})$') { 'MYM' } elseif ($nome -eq 'QQQ') { 'QQQ' }
          elseif ($nome -match '^MCL(FUT|[FGHJKMNQUVXZ]?\d{1,4})$') { 'MCL' } elseif ($nome -match '^MGC(FUT|[FGHJKMNQUVXZ]?\d{1,4})$') { 'MGC' } else { $null }
        # as outras linhas (DI1F29, INDZ26, DOLF27, VALE3...): so o ultimo preco, para o termometro do Radar
        if ($a -and $soPreco) { $a = $null }
        # as linhas dos EUA do BlackArrow (ESFUT, NQFUT, MYMZ6, QQQ...) tambem: o us-sync le o preco e o grafico anda ao vivo
        if (-not $a) { if ($nome -match '^[A-Z0-9_@:.!$-]{2,24}$') { $a = 'X:' + $nome; $extra = $true } else { continue } }
        if (-not (($todas + $fontes) | Where-Object { $_.ativo -eq $a })) { $fontes += @{ ativo = $a; nome = $nome; sh = $sh; lin = $k; col = $col; extra = $extra } }
      }
      $todas += $fontes
      break # cabecalho achado nesta aba: as linhas de baixo ja foram lidas
    }
  }
  if ($todas.Count) { return $todas }
  return $null
}

$arq = AcharArquivo
$arqBA = AcharBlackArrow
if ($arqBA -and $arq -and ([IO.Path]::GetFullPath($arqBA) -eq [IO.Path]::GetFullPath($arq))) { $arqBA = $null }
if (-not $arq -and $arqBA) { $arq = $arqBA; $arqBA = $null } # so a planilha do BlackArrow: ela e a principal
if (-not $arq) {
  Write-Host 'Nao achei a planilha profit-rtd.xlsx em Documentos. Salve a planilha do Profit (RTD > Copiar > colar no Excel, celula A1)'
  Write-Host 'com o nome profit-rtd.xlsx em Documentos (pode ser numa subpasta) e ligue de novo.'
  exit 1
}
Write-Host "Planilha: $arq"
$excel = AcharExcel
if (-not $excel) { Write-Host 'Nao achei o Excel da Microsoft (EXCEL.EXE) neste computador. O RTD do Profit precisa do Excel.'; exit 1 }
Write-Host "Excel: $excel"
$wb = AbrirNoExcel $excel $arq
if (-not $wb) { Write-Host 'O Excel nao abriu a planilha a tempo. Abra o profit-rtd.xlsx no Excel e ligue de novo.'; exit 1 }
try { $wb.Application.RTD.ThrottleInterval = 0 } catch { }
$fontes = $null
for ($i = 0; $i -lt 30 -and -not $fontes; $i++) { try { $fontes = FontesDaPasta $wb } catch { }; if (-not $fontes) { Start-Sleep -Seconds 1 } }
if (-not $fontes) { Write-Host 'Na planilha nao achei a coluna Ultimo com as linhas dos ativos (cole o RTD do Profit ou do BlackArrow na celula A1 de uma aba).'; exit 1 }
# segunda planilha (BlackArrow), se for outro arquivo: as linhas dela entram so com o ultimo preco
if ($arqBA) {
  Write-Host "Planilha do BlackArrow: $arqBA"
  $wbBA = AbrirNoExcel $excel $arqBA
  $fBA = $null
  for ($i = 0; $i -lt 30 -and $wbBA -and -not $fBA; $i++) { try { $fBA = FontesDaPasta $wbBA } catch { }; if (-not $fBA) { Start-Sleep -Seconds 1 } }
  if ($fBA) {
    $fontes = @($fontes)
    foreach ($x in $fBA) {
      # o mesmo ativo nas duas planilhas: a 1a grava os negocios, a 2a fica so no preco
      if (-not $x.extra -and ($fontes | Where-Object { $_.ativo -eq $x.ativo })) { $x.ativo = 'X:' + $x.nome; $x.extra = $true }
      if (-not ($fontes | Where-Object { $_.ativo -eq $x.ativo })) { $fontes += $x }
    }
  } else { Write-Host 'Aviso: na planilha do BlackArrow nao achei a coluna Ultimo com as linhas dos ativos.' }
}
Write-Host ("Lendo: " + (($fontes | ForEach-Object { $_.nome }) -join ', '))
if ($fontes | Where-Object { $_.nome -like 'DOL*' -and -not $_.extra }) { Write-Host 'Aviso: DOLFUT e o dolar cheio (contratos 5x maiores que o WDO). Para o mini dolar use WDOFUT no Profit.' }
if ($fontes | Where-Object { -not $_.extra -and -not $_.col.agc }) { Write-Host 'Aviso: sem as colunas Agr. Compra / Agr. Venda o lado do agressor sera estimado pelo preco.' }

# ---------- livro de ofertas (book) ----------
function LivrosDaPasta($wb) {
  $res = @()
  foreach ($sh in @($wb.Worksheets)) {
    $nm = SemAcento $sh.Name
    if ($nm -notmatch 'livro|book|ofertas') { continue }
    $ativo = if ($nm -match 'win|ind') { 'WIN' } elseif ($nm -match 'wdo|dol') { 'WDO' } else { $null }
    if (-not $ativo) { continue }
    for ($l = 1; $l -le 6; $l++) {
      $h = @{}
      for ($c = 1; $c -le 24; $c++) { $h[$c] = SemAcento ($sh.Cells.Item($l, $c).Text) }
      $pc = $null; $pv = $null; $qtds = @(); $qc = $null; $qv = $null
      foreach ($c in 1..24) {
        $t = $h[$c]; if (-not $t) { continue }
        $ehQtd = $t -match '^(qtd|qtde|quant|quantidade)'
        if ($t -match 'compra' -and $t -match 'pre') { $pc = $c } elseif ($t -match 'venda' -and $t -match 'pre') { $pv = $c }
        elseif ($t -match 'compra' -and $ehQtd) { $qc = $c } elseif ($t -match 'venda' -and $ehQtd) { $qv = $c }
        elseif ($t -eq 'compra' -or $t -eq 'oferta compra') { $pc = $c } elseif ($t -eq 'venda' -or $t -eq 'oferta venda') { $pv = $c }
        elseif ($ehQtd) { $qtds += $c }
      }
      if ($pc -and $pv) {
        if (-not $qc) { $qc = ($qtds | Where-Object { [Math]::Abs($_ - $pc) -lt [Math]::Abs($_ - $pv) } | Sort-Object { [Math]::Abs($_ - $pc) } | Select-Object -First 1) }
        if (-not $qv) { $qv = ($qtds | Where-Object { [Math]::Abs($_ - $pv) -lt [Math]::Abs($_ - $pc) } | Sort-Object { [Math]::Abs($_ - $pv) } | Select-Object -First 1) }
        if ($qc -and $qv) { $res += @{ ativo = $ativo; sh = $sh; lin = $l + 1; pc = $pc; qc = $qc; pv = $pv; qv = $qv }; break }
      }
    }
  }
  return $res
}
$livros = @(); try { $livros = @(LivrosDaPasta $wb) } catch { }
if ($livros.Count) { Write-Host ("Book (livro de ofertas): " + (($livros | ForEach-Object { $_.ativo + ' na aba ' + $_.sh.Name }) -join ', ')) }
else { Write-Host 'Sem aba de livro de ofertas (para o mapa de calor do book, exporte o Livro de Ofertas do Profit numa aba "livro WIN").' }
$ultimoBook = [DateTime]::MinValue
function GravarBook($dia) {
  foreach ($lv in $livros) {
    try {
      $n = 60; $mc = [Math]::Max([Math]::Max($lv.pc, $lv.qc), [Math]::Max($lv.pv, $lv.qv))
      $v = $lv.sh.Range($lv.sh.Cells.Item($lv.lin, 1), $lv.sh.Cells.Item($lv.lin + $n - 1, $mc)).Value2
      $soma = @{}
      for ($i = 1; $i -le $n; $i++) {
        foreach ($par in @(@($lv.pc, $lv.qc, 1), @($lv.pv, $lv.qv, -1))) {
          $pr = Num $v[$i, $par[0]]; $q = Num $v[$i, $par[1]]
          if ($pr -gt 0 -and $q -gt 0) { $k = $pr.ToString($inv) + ':' + $par[2]; if ($soma.ContainsKey($k)) { $soma[$k] += $q } else { $soma[$k] = $q } }
        }
      }
      if (-not $soma.Count) { continue }
      $itens = $soma.GetEnumerator() | ForEach-Object { $pp = $_.Key -split ':'; $pp[0] + ':' + [Math]::Round($_.Value) + ':' + $pp[1] }
      $ms = [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()
      [IO.File]::AppendAllText((Join-Path $pasta ("qt_book_" + $lv.ativo + "_$dia.csv")), "$ms;" + ($itens -join '|') + "`n")
    } catch { }
  }
}

Write-Host 'Ponte Profit -> Quant Terminal ligada. Deixe o Profit e o Excel abertos durante o pregao.'
$est = @{}
$ultimoAviso = [DateTime]::MinValue
$falhas = 0
# status para conferir (o programa mostra no titulo; tambem em data\profit\status.txt)
$arqStatus = Join-Path $pasta 'status.txt'
$gravados = @{ WIN = 0; WDO = 0; BIT = 0 }; $leitura = @{}; $ultimoStatus = [DateTime]::MinValue
$quedas = @{ WIN = 0; WDO = 0; BIT = 0 }
$ultimaCot = [DateTime]::MinValue; $ultimoRefazer = [DateTime]::MinValue; $arqCot = Join-Path $pasta 'cotacoes.json'; $tmpCot = Join-Path $pasta 'cotacoes.tmp'
$principais = @($fontes | Where-Object { -not $_.extra })
$saltos = @{ WIN = 0; WDO = 0; BIT = 0 } # saltos de preco suspeitos seguidos # "Quantidade" que cai = e a do ultimo negocio, nao o total do dia
$ultimaBusca = [DateTime]::UtcNow
while ($true) {
  $dia = [DateTime]::UtcNow.AddHours(-3).ToString('yyyyMMdd')
  # linha nova na planilha (ex.: MGC/MCL acrescentados com a ponte ligada): procura a cada 30 s, sem precisar religar
  if (([DateTime]::UtcNow - $ultimaBusca).TotalSeconds -ge 30) {
    $ultimaBusca = [DateTime]::UtcNow
    $livrosNovos = @()
    foreach ($w in @($wb, $(if ($arqBA) { $wbBA } else { $null }))) {
      if (-not $w) { continue }
      $novas = $null; try { $novas = FontesDaPasta $w } catch { }
      foreach ($x in @($novas)) {
        if (-not $x) { continue }
        if ($fontes | Where-Object { $_.nome -eq $x.nome }) { continue }
        if (-not $x.extra -and ($fontes | Where-Object { $_.ativo -eq $x.ativo })) { $x.ativo = 'X:' + $x.nome; $x.extra = $true }
        if ($fontes | Where-Object { $_.ativo -eq $x.ativo }) { continue }
        $fontes = @($fontes) + $x
        Write-Host ("Linha nova na planilha: " + $x.nome + $(if ($x.extra) { ' (so o preco)' } else { ' (negocios: footprint e big trades)' }))
      }
    }
  }
  foreach ($f in $fontes) {
    if ($f.extra) { continue }
    $a = $f.ativo
    try {
      $sh = $f.sh; $l = $f.lin; $col = $f.col
      $ult = Num $sh.Cells.Item($l, $col.ult).Value2
      $qtt = Num $sh.Cells.Item($l, $col.qtt).Value2
      $agc = if ($col.agc) { Num $sh.Cells.Item($l, $col.agc).Value2 } else { [double]::NaN }
      $agv = if ($col.agv) { Num $sh.Cells.Item($l, $col.agv).Value2 } else { [double]::NaN }
      $neg = if ($col.neg) { Num $sh.Cells.Item($l, $col.neg).Value2 } else { [double]::NaN }
      $leitura[$a] = 'ult=' + $sh.Cells.Item($l, $col.ult).Text + ' qtd=' + $sh.Cells.Item($l, $col.qtt).Text +
        $(if ($col.agc) { ' agrC=' + $sh.Cells.Item($l, $col.agc).Text + ' agrV=' + $sh.Cells.Item($l, $col.agv).Text } else { '' })
      $falhas = 0
    } catch {
      $falhas++
      if ($falhas -gt 40) { Write-Host 'O Excel foi fechado ou parou de responder: tempo real desligado.'; exit 0 }
      continue
    }
    if (-not ($ult -gt 0) -or -not ($qtt -ge 0)) { continue }
    if ([double]::IsNaN($agc)) { $agc = 0 }; if ([double]::IsNaN($agv)) { $agv = 0 }; if ([double]::IsNaN($neg)) { $neg = 0 }
    $e = $est[$a]
    if ($null -eq $e -or $e.dia -ne $dia) {
      $est[$a] = @{ qtt = $qtt; agc = $agc; agv = $agv; neg = $neg; ult = $ult; dia = $dia }
      continue
    }
    # leitura com defeito (o Excel recalculando, celula vazia por um instante): descarta sem mexer no estado
    if ($quedas[$a] -lt 3 -and $qtt -lt $e.qtt) { $quedas[$a]++; continue }   # total do dia nao diminui
    $salto = [Math]::Abs($ult / $e.ult - 1)
    if ($salto -gt 0.05) { continue }                                         # mais de 5%: e a linha de outro ativo, nunca
    if ($salto -gt 0.006) {                                                   # 0,6% a 5%: so se durar mais de 2 segundos
      $saltos[$a]++
      if ($saltos[$a] -lt 9) { continue }
    }
    $saltos[$a] = 0
    $dc = [Math]::Max(0, $agc - $e.agc); $dv = [Math]::Max(0, $agv - $e.agv); $dn = [Math]::Max(0, $neg - $e.neg)
    if ($quedas[$a] -lt 3) { $dq = [Math]::Max(0, [Math]::Round($qtt - $e.qtt)) }          # Quantidade = total do dia
    elseif (($dc + $dv) -gt 0) { $dq = [Math]::Round($dc + $dv) }                          # agressao acumulada
    elseif ($dn -gt 0) { $dq = [Math]::Round($dn * [Math]::Max(1, $qtt)) }                  # negocios x quantidade do ultimo
    else { $dq = 0 }
    if ($quedas[$a] -lt 3 -and $qtt -gt 20000 -and $dq -gt 0.05 * $qtt) {      # 5% do volume do dia em 1/4 de segundo: defeito
      $est[$a] = @{ qtt = $qtt; agc = $agc; agv = $agv; neg = $neg; ult = $ult; dia = $dia }
      continue
    }
    if ($dq -gt 0) {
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
      if ($txt) { [IO.File]::AppendAllText((Join-Path $pasta "qt_${a}_$dia.csv"), $txt); $gravados[$a] += $dq }
    }
    $est[$a] = @{ qtt = $qtt; agc = $agc; agv = $agv; neg = $neg; ult = $ult; dia = $dia }
  }
  if ($livros.Count -and ([DateTime]::UtcNow - $ultimoBook).TotalMilliseconds -ge 2000) { $ultimoBook = [DateTime]::UtcNow; GravarBook $dia }
  # ultimo preco de todas as linhas (WIN, WDO, DI1F29, ESFUT, NQFUT, QQQ...) a cada 0,5 s: o Radar, o semaforo e os graficos dos EUA leem
  if (([DateTime]::UtcNow - $ultimaCot).TotalMilliseconds -ge 500) {
    $ultimaCot = [DateTime]::UtcNow
    $partes = @(); $naNomes = @(); $naFormula = ''
    foreach ($f in $fontes) {
      $v = [double]::NaN
      # celula com #N/A: o RTD do Excel nao recebe nada da plataforma (anota o nome e a formula para o aviso no grafico)
      try { $cel = $f.sh.Cells.Item($f.lin, $f.col.ult); if (("" + $cel.Text) -like '#N/A*' -or ("" + $cel.Text) -eq 'N/A') { $naNomes += (($f.nome -split '_')[0]); if (-not $naFormula) { $naFormula = "" + $cel.Formula } } } catch { }
      try { $v = Num $f.sh.Cells.Item($f.lin, $f.col.ult).Value2 } catch { }
      $vr = [double]::NaN
      if ($f.col.var) { try { $vr = Num $f.sh.Cells.Item($f.lin, $f.col.var).Value2 } catch { } }
      $vrTxt = if ([double]::IsNaN($vr)) { 'null' } else { $vr.ToString($inv) }
      if ($v -gt 0) { $partes += ('"' + (($f.nome -split '_')[0]) + '":[' + $v.ToString($inv) + ',' + $vrTxt + ']') }
    }
    # tudo #N/A: pede ao Excel para refazer a conexao RTD (no maximo a cada 60 s)
    if ($naNomes.Count -and ([DateTime]::UtcNow - $ultimoRefazer).TotalSeconds -ge 60) {
      $ultimoRefazer = [DateTime]::UtcNow
      try { $wb.Application.RTD.RefreshData() } catch { }
      try { $wb.Application.CalculateFull() } catch { }
      Write-Host ("Aviso: o Excel mostra #N/A em " + ($naNomes -join ', ') + " (formula: " + $naFormula + "). Pedi para o Excel reconectar.")
    }
    $naJs = ($naNomes | ForEach-Object { '"' + ($_ -replace '[\\"]', '') + '"' }) -join ','
    $fJs = ($naFormula -replace '\\', '\\' -replace '"', '\"')
    $js = '{"em":' + [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds() + ',"ativos":{' + ($partes -join ',') + '},"na":[' + $naJs + '],"formula":"' + $fJs + '"}'
    try { [IO.File]::WriteAllText($tmpCot, $js); Move-Item -LiteralPath $tmpCot -Destination $arqCot -Force } catch { try { [IO.File]::WriteAllText($arqCot, $js) } catch { } }
  }
  if (([DateTime]::UtcNow - $ultimoStatus).TotalSeconds -ge 2) {
    $ultimoStatus = [DateTime]::UtcNow
    $st = [DateTime]::UtcNow.AddHours(-3).ToString('HH:mm:ss') + "`n" + (($principais | ForEach-Object {
      $x = $est[$_.ativo]
      "$($_.ativo) ($($_.nome)) lido do Excel: $($leitura[$_.ativo]) | contratos gravados: $($gravados[$_.ativo])" + $(if ($quedas[$_.ativo] -ge 3) { ' | modo agressao' } else { '' }) + $(if (-not $x) { ' | AINDA SEM NUMERO VALIDO' } else { '' })
    }) -join "`n")
    $ext = @($fontes | Where-Object { $_.extra } | ForEach-Object { ($_.nome -split '_')[0] })
    if ($ext.Count) { $st += "`nOutras linhas (so o preco, para o Radar): " + ($ext -join ', ') }
    try { [IO.File]::WriteAllText($arqStatus, $st) } catch { }
  }
  if (([DateTime]::UtcNow - $ultimoAviso).TotalSeconds -ge 60) {
    $ultimoAviso = [DateTime]::UtcNow
    $txt = ($principais | ForEach-Object { $x = $est[$_.ativo]; if ($x) { "$($_.ativo) $($x.ult) (qtd $($x.qtt), agr $($x.agc)/$($x.agv))" } else { "$($_.ativo) sem dados do Profit ainda" } }) -join ' | '
    Write-Host "$([DateTime]::UtcNow.AddHours(-3).ToString('HH:mm:ss')) $txt"
  }
  Start-Sleep -Milliseconds $IntervaloMs
}
