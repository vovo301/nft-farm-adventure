// qt-desenhos.mjs — desenhos extras para o Quant Terminal, usados pelo gex-sync e pelo win-sync.
// Instala (ou atualiza, depois de uma atualização do terminal) em public/js/volume-profile.js e public/js/chart.js:
//   LevelProfile  -> perfil de GEX por strike preso na escala de preço e etiquetas dos níveis (CALL WALL...)
//   PerfilVolume  -> perfil de volume por período com POC, VAH e VAL
//   Footprint     -> venda x compra, delta, volume ou negócios em cada preço de cada vela,
//                    também como tipo de gráfico (menu Candles / Heikin Ashi / Footprint)
//   Bolhas        -> bolhas no preço exato onde entrou volume grande (Big Bubbles)
//   Posição       -> ferramenta long/short com entrada, stop e alvo ajustáveis e R:R livre (padrão 3:1)
import fs from 'node:fs';
import path from 'node:path';

const BLOCO = "\n// >>> level-profile (gex-sync) >>>\n// Perfil por nível de preço vindo de um indicador (ex.: GEX por strike). O indicador devolve\n// levelProfile: { rows: [{ price, value, value2?, color?, color2?, label? }], width, labels }.\n// Cada linha vira uma barra presa na lateral direita, crescendo para a esquerda conforme o valor.\n// width limita o perfil a uma fatia do gráfico (em %), para não cobrir os candles.\n// levelLines: [{ price, color, label }] escreve o nome de cada nível numa etiqueta colorida acima da linha.\nexport class LevelProfile {\n  constructor(pane, params = {}, lines = []) {\n    this.pane = pane;\n    this.p = { rows: [], width: 25, labels: true, thickness: 0.35, ...params };\n    this.lines = lines;\n    this._top = {\n      zOrder: () => \"top\",\n      renderer: () => ({\n        draw: (target) =>\n          target.useMediaCoordinateSpace(({ context, mediaSize }) => this.drawLabels(context, mediaSize)),\n      }),\n    };\n    this._view = {\n      zOrder: () => \"bottom\",\n      renderer: () => ({\n        draw: (target) =>\n          target.useMediaCoordinateSpace(({ context, mediaSize }) => this.draw(context, mediaSize)),\n      }),\n    };\n  }\n  attached({ series, requestUpdate }) { this.series = series; this.requestUpdate = requestUpdate; }\n  detached() { this.series = null; }\n  updateAllViews() {}\n  paneViews() { return [this._view, this._top]; }\n\n  // histograma com o zero no meio (negativo para a esquerda, positivo para a direita), numa coluna na lateral direita\n  drawCentro(ctx, size, rows) {\n    const max = Math.max(...rows.map((r) => Math.abs(r.value || 0))); if (!(max > 0)) return;\n    const W = (size.width * Math.max(5, Math.min(40, this.p.width))) / 100, x0 = size.width - W, xc = x0 + W / 2;\n    try { // abre espaco a direita para as velas nao ficarem embaixo do histograma\n      const ts = this.pane.chart.timeScale(), sp = ts.options().barSpacing || 6, need = Math.ceil(W / sp) + 3;\n      if ((ts.options().rightOffset || 0) < need && this.pane._histOff !== need) { this.pane._histOff = need; setTimeout(() => { try { ts.applyOptions({ rightOffset: need }); } catch { /* ok */ } }, 0); }\n    } catch { /* ok */ }\n    ctx.fillStyle = this.p.fundo || \"rgba(8,10,14,0.88)\"; ctx.fillRect(x0, 0, W, size.height);\n    ctx.strokeStyle = \"rgba(255,255,255,0.25)\"; ctx.lineWidth = 1; ctx.beginPath(); ctx.moveTo(Math.round(xc) + 0.5, 0); ctx.lineTo(Math.round(xc) + 0.5, size.height); ctx.stroke();\n    const prices = [...new Set(rows.map((r) => r.price))].sort((a, b) => a - b);\n    let gap = Infinity; for (let k = 1; k < prices.length; k++) gap = Math.min(gap, prices[k] - prices[k - 1]);\n    if (!Number.isFinite(gap)) gap = prices[0] * 0.005;\n    const ya = this.series.priceToCoordinate(prices[0]), yb = this.series.priceToCoordinate(prices[0] + gap);\n    const h = ya != null && yb != null ? Math.max(3, Math.min(28, Math.abs(ya - yb) * Math.max(0.1, Math.min(1, this.p.thickness)))) : 8;\n    ctx.font = \"bold 10px -apple-system, Segoe UI, Roboto, sans-serif\"; ctx.textBaseline = \"middle\";\n    for (const r of rows) {\n      const y = this.series.priceToCoordinate(r.price); if (y == null || y < -h || y > size.height + h) continue;\n      const v = r.value || 0, w = (Math.abs(v) / max) * (W / 2 - 4);\n      ctx.fillStyle = r.color || (v >= 0 ? \"rgba(64,224,208,0.85)\" : \"rgba(214,20,90,0.85)\");\n      ctx.fillRect(v >= 0 ? xc : xc - w, y - h / 2, Math.max(1, w), h);\n      if (this.p.labels && r.label) {\n        ctx.fillStyle = \"rgba(235,240,248,0.95)\";\n        const dentro = w > ctx.measureText(r.label).width + 6;\n        ctx.textAlign = v >= 0 ? (dentro ? \"right\" : \"left\") : (dentro ? \"left\" : \"right\");\n        const xt = v >= 0 ? (dentro ? xc + w - 3 : xc + w + 3) : (dentro ? xc - w + 3 : xc - w - 3);\n        ctx.fillText(r.label, xt, y + 0.5);\n      }\n    }\n  }\n  drawLabels(ctx, size) {\n    if (!this.series || !this.lines.length) return;\n    ctx.font = \"bold 11px -apple-system, Segoe UI, Roboto, sans-serif\";\n    ctx.textBaseline = \"middle\";\n    ctx.textAlign = \"left\";\n    const usados = [], h = 16;\n    for (const l of [...this.lines].sort((a, b) => b.price - a.price)) {\n      const y = this.series.priceToCoordinate(l.price);\n      if (y == null || y < h || y > size.height) continue;\n      const w = ctx.measureText(l.label).width + 12;\n      let x = 8; // níveis no mesmo preço ficam lado a lado\n      for (const u of usados) if (Math.abs(u.y - y) < h && x < u.x + u.w + 4) x = u.x + u.w + 4;\n      usados.push({ x, y, w });\n      const top = y - h - 1;\n      ctx.globalAlpha = 0.92;\n      ctx.fillStyle = l.color;\n      if (ctx.roundRect) { ctx.beginPath(); ctx.roundRect(x, top, w, h, 3); ctx.fill(); } else ctx.fillRect(x, top, w, h);\n      ctx.globalAlpha = 1;\n      ctx.fillStyle = l.text || \"#0b0e14\";\n      ctx.fillText(l.label, x + 6, top + h / 2 + 0.5);\n    }\n  }\n\n  draw(ctx, size) {\n    const rows = (this.p.rows || []).filter((r) => Number.isFinite(r.price));\n    if (!rows.length || !this.series) return;\n    if (this.p.estilo === \"centro\") return this.drawCentro(ctx, size, rows);\n    const mag = (r) => Math.abs(r.value || 0) + Math.abs(r.value2 || 0);\n    const max = Math.max(...rows.map(mag));\n    if (!(max > 0)) return;\n    const W = (size.width * Math.max(5, Math.min(60, this.p.width))) / 100;\n    const xR = size.width;\n    // espessura: uma fração (thickness) da distância entre strikes vizinhos, em pixels\n    const prices = [...new Set(rows.map((r) => r.price))].sort((a, b) => a - b);\n    let gap = Infinity;\n    for (let i = 1; i < prices.length; i++) gap = Math.min(gap, prices[i] - prices[i - 1]);\n    if (!Number.isFinite(gap)) gap = prices[0] * 0.005;\n    const y0 = this.series.priceToCoordinate(prices[0]);\n    const y1 = this.series.priceToCoordinate(prices[0] + gap);\n    const h = y0 != null && y1 != null ? Math.max(1, Math.min(14, Math.abs(y0 - y1) * Math.max(0.05, Math.min(1, this.p.thickness)))) : 4;\n    ctx.font = \"10px -apple-system, Segoe UI, Roboto, sans-serif\";\n    ctx.textBaseline = \"middle\";\n    for (const r of rows) {\n      const y = this.series.priceToCoordinate(r.price);\n      if (y == null || y < -h || y > size.height + h) continue;\n      const w1 = (Math.abs(r.value || 0) / max) * W, w2 = (Math.abs(r.value2 || 0) / max) * W;\n      ctx.fillStyle = r.color || (r.value >= 0 ? \"rgba(38,166,154,0.6)\" : \"rgba(239,83,80,0.6)\");\n      ctx.fillRect(xR - w1, y - h / 2, w1, h);\n      if (w2) {\n        ctx.fillStyle = r.color2 || \"rgba(239,83,80,0.6)\";\n        ctx.fillRect(xR - w1 - w2, y - h / 2, w2, h);\n      }\n      if (this.p.labels && r.label) {\n        ctx.fillStyle = \"rgba(210,215,225,0.9)\";\n        ctx.textAlign = \"right\";\n        ctx.fillText(r.label, xR - w1 - w2 - 4, y);\n      }\n    }\n  }\n}\n// Perfil de volume por período (estilo FRVP do TradingView) com POC, VAH e VAL escritos.\n// O indicador devolve perfisVolume: [{ de, ate, passo, linhas: [{ p, c, v }], poc, vah, val, largura, estender, rotulos }]\n//   de/ate: tempos (segundos) da primeira e da última vela; linhas: preço da base da linha, volume comprador e vendedor.\nexport class PerfilVolume {\n  constructor(pane, perfis = []) {\n    this.pane = pane;\n    this.perfis = perfis;\n    const vista = (z, fn) => ({\n      zOrder: () => z,\n      renderer: () => ({ draw: (t) => t.useMediaCoordinateSpace(({ context, mediaSize }) => fn(context, mediaSize)) }),\n    });\n    this._views = [vista(\"bottom\", (c, s) => this.desenhar(c, s, false)), vista(\"top\", (c, s) => this.desenhar(c, s, true))];\n  }\n  attached({ series, requestUpdate }) { this.series = series; this.requestUpdate = requestUpdate; }\n  detached() { this.series = null; }\n  updateAllViews() {}\n  paneViews() { return this._views; }\n\n  indice(bars, t, depois) { // primeira vela com time >= t (depois) ou última com time <= t\n    let lo = 0, hi = bars.length - 1, r = -1;\n    while (lo <= hi) {\n      const m = (lo + hi) >> 1;\n      if (depois ? bars[m].time >= t : bars[m].time <= t) { r = m; if (depois) hi = m - 1; else lo = m + 1; }\n      else if (depois) lo = m + 1; else hi = m - 1;\n    }\n    return r;\n  }\n\n  desenhar(ctx, size, topo) {\n    const bars = this.pane.shown, ts = this.pane.chart.timeScale();\n    if (!bars?.length || !this.series) return;\n    const sp = ts.options().barSpacing || 6;\n    for (const pf of this.perfis) {\n      const a = this.indice(bars, pf.de, true), z = this.indice(bars, pf.ate, false);\n      if (a < 0 || z < a) continue;\n      const xa = ts.logicalToCoordinate(a), xz = ts.logicalToCoordinate(z);\n      if (xa == null || xz == null || xz < -50 || xa > size.width + 50) continue;\n      const x0 = xa - sp / 2, span = Math.max(sp, xz - xa + sp);\n      const W = (span * Math.max(5, Math.min(100, pf.largura || 70))) / 100;\n      const y = (p) => this.series.priceToCoordinate(p);\n      if (!topo) {\n        if (pf.estilo !== \"area\") { ctx.fillStyle = \"rgba(41,98,255,0.05)\"; ctx.fillRect(x0, 0, span, size.height); }\n        const max = Math.max(1, ...pf.linhas.map((l) => l.c + l.v));\n        if (pf.estilo === \"area\" && pf.forma === \"montanha\") { // perfil em montanha: area de valor azul claro, fora branco\n          const op = pf.opacidade ?? 0.3, ls = [...pf.linhas].sort((p1, p2) => p1.p - p2.p), pts = [];\n          for (const l of ls) { const yy = y(l.p + pf.passo / 2); if (yy != null) pts.push([x0 + ((l.c + l.v) / max) * W, yy]); }\n          if (pts.length < 2) continue;\n          const caminho = () => { ctx.beginPath(); ctx.moveTo(x0, pts[0][1]); for (const [px, py] of pts) ctx.lineTo(px, py); ctx.lineTo(x0, pts[pts.length - 1][1]); ctx.closePath(); };\n          const yV = y(pf.vah + pf.passo), yL = y(pf.val);\n          const pinta = (cor, ya, yb) => { ctx.save(); ctx.beginPath(); ctx.rect(x0 - 1, ya, W + 2, yb - ya); ctx.clip(); caminho(); ctx.fillStyle = cor; ctx.fill(); ctx.restore(); };\n          if (yV != null && yL != null) {\n            pinta(`rgba(255,255,255,${op * 0.7})`, -1e4, yV); pinta(`rgba(255,255,255,${op * 0.7})`, yL, 1e4);\n            pinta(`rgba(129,212,250,${op})`, yV, yL);\n          }\n          caminho(); ctx.strokeStyle = `rgba(129,212,250,${Math.min(1, op * 2)})`; ctx.lineWidth = 1; ctx.stroke();\n          continue;\n        }\n        for (const l of pf.linhas) {\n          const yT = y(l.p + pf.passo), yB = y(l.p);\n          if (yT == null || yB == null) continue;\n          const h = Math.max(1, yB - yT - 1);\n          const dentro = l.p >= pf.val && l.p <= pf.vah;\n          const cw = (l.c / max) * W, vw = (l.v / max) * W;\n          if (pf.estilo === \"area\") { // area de valor (VAL..VAH) azul claro, fora dela branco\n            const op = pf.opacidade ?? 0.55; ctx.fillStyle = dentro ? `rgba(129,212,250,${op})` : `rgba(255,255,255,${op * 0.6})`;\n            ctx.fillRect(x0, yT, cw + vw, h);\n            continue;\n          }\n          ctx.fillStyle = dentro ? \"rgba(38,166,154,0.55)\" : \"rgba(38,166,154,0.22)\";\n          ctx.fillRect(x0, yT, cw, h);\n          ctx.fillStyle = dentro ? \"rgba(239,83,80,0.55)\" : \"rgba(239,83,80,0.22)\";\n          ctx.fillRect(x0 + cw, yT, vw, h);\n        }\n        continue;\n      }\n      // linhas POC / VAH / VAL com nome e preço\n      const xFim = pf.estender ? size.width : x0 + span;\n      const marcas = [\n        { nome: \"VAH\", p: pf.vah + pf.passo / 2, cor: pf.estilo === \"area\" ? \"#81d4fa\" : \"#42a5f5\" },\n        { nome: \"POC\", p: pf.poc + pf.passo / 2, cor: pf.estilo === \"area\" ? \"#81d4fa\" : \"#ff9800\" },\n        { nome: \"VAL\", p: pf.val + pf.passo / 2, cor: pf.estilo === \"area\" ? \"#81d4fa\" : \"#42a5f5\" },\n      ];\n      ctx.font = \"bold 10px -apple-system, Segoe UI, Roboto, sans-serif\";\n      ctx.textBaseline = \"middle\";\n      for (const m of marcas) {\n        const yy = y(m.p);\n        if (yy == null) continue;\n        ctx.strokeStyle = m.cor;\n        ctx.lineWidth = m.nome === \"POC\" ? 2 : 1;\n        ctx.setLineDash(m.nome === \"POC\" ? [] : [5, 3]);\n        ctx.beginPath(); ctx.moveTo(x0, yy); ctx.lineTo(xFim, yy); ctx.stroke();\n        ctx.setLineDash([]);\n        if (pf.rotulos === false) continue;\n        const txt = `${m.nome} ${(Math.round(m.p * 10) / 10).toLocaleString(\"pt-BR\", { maximumFractionDigits: 1 })}`;\n        const w = ctx.measureText(txt).width + 8, xr = Math.min(xFim, size.width) - w - 2;\n        ctx.globalAlpha = 0.9;\n        ctx.fillStyle = m.cor;\n        ctx.fillRect(xr, yy - 14, w, 13);\n        ctx.globalAlpha = 1;\n        ctx.fillStyle = \"#0b0e14\";\n        ctx.textAlign = \"left\";\n        ctx.fillText(txt, xr + 4, yy - 7);\n      }\n    }\n  }\n}\n// Footprint: em cada vela, uma linha por preço com uma barra do tamanho do volume negociado ali e o volume\n// vendido x comprado (ou delta, volume, negócios). O indicador devolve footprint: { barras: [{ time, rows:\n// [[preço, compra, venda, negócios]], poc }], passo, modo, deseq, tipo, aviso }.\n// tipo = true quando é o tipo de gráfico \"Footprint\": de longe desenha candles, de perto o interior da vela.\n// Embaixo do gráfico, uma faixa com o delta de cada vela fica sempre visível.\nexport class Footprint {\n  constructor(pane, fp = {}) {\n    this.pane = pane;\n    this.fp = fp;\n    this.delta = new Map((fp.barras || []).map((b) => [b.time, b.rows.reduce((s, r) => s + r[1] - r[2], 0)]));\n    this.porTempo = new Map((fp.barras || []).map((b) => [b.time, b]));\n    // total negociado na vela por agressao: compra + venda (ex.: compra 20k + venda 30k = 50k; delta -10k)\n    this.total = new Map((fp.barras || []).map((b) => [b.time, b.rows.reduce((s, r) => s + r[1] + r[2], 0)]));\n    // somatorio: delta acumulado vela a vela desde a abertura do pregao (zera a cada dia)\n    this.acum = new Map();\n    { let soma = 0, dia = null;\n      for (const t of [...this.delta.keys()].sort((x, y) => x - y)) {\n        const d = Math.floor((t - 3 * 3600) / 86400);\n        if (d !== dia) { dia = d; soma = 0; }\n        soma += this.delta.get(t); this.acum.set(t, soma);\n      } }\n    this._view = {\n      zOrder: () => \"normal\", // as bolhas (top) ficam por cima\n      renderer: () => ({ draw: (t) => t.useMediaCoordinateSpace(({ context, mediaSize }) => this.desenhar(context, mediaSize, false)) }),\n    };\n    this._faixa = { // as faixas de delta / total / somatorio ficam por cima de tudo (inclusive do volume)\n      zOrder: () => \"top\",\n      renderer: () => ({ draw: (t) => t.useMediaCoordinateSpace(({ context, mediaSize }) => this.desenhar(context, mediaSize, true)) }),\n    };\n  }\n  attached({ series, requestUpdate }) { this.series = series; this.requestUpdate = requestUpdate; this.pane._fpAtual = this; }\n  detached() {\n    this.series = null;\n    // o footprint e recriado a cada atualizacao: so volta as margens normais se nenhum outro entrou no lugar\n    setTimeout(() => {\n      if (this.pane._fpAtual !== this) return;\n      this.pane._fpAtual = null; this.pane._fpFr = null;\n      try { this.pane.chart.priceScale(\"vol\").applyOptions({ scaleMargins: { top: 0.82, bottom: 0 } }); } catch { /* ok */ }\n      try { this.pane.main && this.pane.main.priceScale().applyOptions({ scaleMargins: { top: 0.05, bottom: 0.1 } }); } catch { /* ok */ }\n    }, 400);\n  }\n  updateAllViews() {}\n  paneViews() { return [this._view, this._faixa]; }\n\n  desenhar(ctx, size, soFaixa) {\n    const bars = this.pane.shown, ts = this.pane.chart.timeScale(), fp = this.fp;\n    if (!bars?.length || !this.series) return;\n    const vis = ts.getVisibleLogicalRange();\n    if (!vis) return;\n    const sp = ts.options().barSpacing || 6;\n    const zoom = sp >= (fp.limiar || 34);\n    const a = Math.max(0, Math.floor(vis.from) - 1), z = Math.min(bars.length - 1, Math.ceil(vis.to) + 1);\n    const y = (p) => this.series.priceToCoordinate(p);\n    const fmt = (x) => (Math.abs(x) >= 10000 ? (x / 1000).toFixed(0) + \"k\" : Math.abs(x) >= 1000 ? (x / 1000).toFixed(1).replace(\".\", \",\") + \"k\" : String(Math.round(x)));\n    const fonte = (px, b) => `${b ? \"bold \" : \"\"}${px}px -apple-system, Segoe UI, Roboto, sans-serif`;\n    const temDados = this.porTempo.size > 0;\n    if (soFaixa) {\n      if (!temDados) return;\n    // 3) faixas sempre visíveis, junto do volume: DELTA da vela (compra - venda) e, embaixo, o TOTAL da vela (compra + venda)\n    //    número deitado nas velas largas, em pé nas estreitas\n    const deitado = sp >= 26, empe = !deitado && sp >= 7;\n    const hF = deitado ? 15 : empe ? 32 : 10;\n    const faixa = (mapa, yF, rotulo, pos, neg, semSinal) => {\n      let maxD = 1;\n      for (let i = a; i <= z; i++) maxD = Math.max(maxD, Math.abs(mapa.get(bars[i].time) || 0));\n      ctx.fillStyle = \"rgba(14,17,24,0.97)\";\n      ctx.fillRect(0, yF, size.width, hF);\n      ctx.textBaseline = \"middle\";\n      for (let i = a; i <= z; i++) {\n        const dt = mapa.get(bars[i].time);\n        if (dt === undefined) continue;\n        const x = ts.logicalToCoordinate(i);\n        if (x == null) continue;\n        const w = Math.max(1, sp - 0.5), f = Math.abs(dt) / maxD;\n        ctx.fillStyle = `rgba(${dt >= 0 ? pos : neg},${(0.25 + 0.7 * f).toFixed(2)})`;\n        ctx.fillRect(x - w / 2, yF, w, hF);\n        const txt = (dt > 0 && !semSinal ? \"+\" : \"\") + fmt(dt);\n        ctx.fillStyle = \"#ffffff\";\n        if (deitado) { ctx.font = fonte(sp >= 46 ? 11 : 10, true); ctx.textAlign = \"center\"; ctx.fillText(txt, x, yF + hF / 2 + 0.5); }\n        else if (empe) {\n          ctx.save(); ctx.translate(x, yF + hF / 2); ctx.rotate(-Math.PI / 2);\n          ctx.font = fonte(Math.max(8, Math.min(11, sp - 1)), true); ctx.textAlign = \"center\"; ctx.fillText(txt, 0, 0.5);\n          ctx.restore();\n        }\n      }\n    };\n    const yS = size.height - hF, yT = yS - hF - 1, yF = yT - hF - 1; // os tres blocos colados\n      { // volume encostado em cima das faixas (a altura das faixas muda com o zoom)\n        const fr = Math.round(((size.height - yF + 2) / size.height) * 100) / 100;\n        if (fr !== this.pane._fpFr && fr > 0 && fr < 0.5) {\n          this.pane._fpFr = fr; // guardado no painel: nao reaplica a cada redesenho\n          setTimeout(() => {\n            try { this.pane.chart.priceScale(\"vol\").applyOptions({ scaleMargins: { top: Math.max(0.3, 1 - fr - 0.14), bottom: fr } }); } catch { /* ok */ }\n            try { this.series && this.series.priceScale().applyOptions({ scaleMargins: { top: 0.05, bottom: Math.min(0.6, fr + 0.17) } }); } catch { /* ok */ }\n          }, 0);\n        }\n      }\n    faixa(this.delta, yF, \"DELTA (compra - venda)\", \"38,166,154\", \"239,83,80\");\n    faixa(this.total, yT, \"TOTAL (compra + venda)\", \"100,116,139\", \"100,116,139\", true);\n    faixa(this.acum, yS, \"SOMATÓRIO DO DELTA (dia)\", \"41,121,255\", \"41,121,255\");\n      return;\n    }\n\n    // 1) tipo de gráfico Footprint: candles desenhados aqui (a série fica transparente)\n    if (fp.tipo) {\n      const corpo = Math.max(1, Math.min(zoom ? 4 : sp * 0.7, 40));\n      for (let i = a; i <= z; i++) {\n        const b = bars[i];\n        if (zoom && this.porTempo.has(b.time)) continue; // de perto: o interior da vela no lugar do candle\n        const x = ts.logicalToCoordinate(i), yo = y(b.open), yc = y(b.close), yh = y(b.high), yl = y(b.low);\n        if (x == null || yo == null || yc == null || yh == null || yl == null) continue;\n        const cor = b.close >= b.open ? \"#26a69a\" : \"#ef5350\";\n        ctx.strokeStyle = cor; ctx.fillStyle = cor; ctx.lineWidth = 1;\n        ctx.beginPath(); ctx.moveTo(Math.round(x) + 0.5, yh); ctx.lineTo(Math.round(x) + 0.5, yl); ctx.stroke();\n        ctx.fillRect(x - corpo / 2, Math.min(yo, yc), corpo, Math.max(1, Math.abs(yc - yo)));\n      }\n    }\n    if (!temDados) {\n      if (fp.aviso) {\n        ctx.font = fonte(12); ctx.fillStyle = \"rgba(207,214,228,0.75)\"; ctx.textAlign = \"center\";\n        ctx.fillText(fp.aviso, size.width / 2, size.height - 30);\n      }\n      return;\n    }\n\n    // 2) interior das velas\n    if (zoom || !fp.tipo) {\n      const passo = fp.passo, deseq = fp.deseq || 3, modo = fp.modo;\n      const meia = Math.max(1, sp / 2 - 1);\n      const p0 = fp.barras[0].rows[0]?.[0] || 0, y0 = y(p0), y1 = y(p0 + passo);\n      const h = y0 != null && y1 != null ? Math.abs(y0 - y1) : 0;\n      const texto = sp >= 46 && h >= 7.5;\n      const px = h >= 13 ? 11 : h >= 9 ? 9 : 8;\n      ctx.textBaseline = \"middle\";\n      for (let i = a; i <= z; i++) {\n        const b = this.porTempo.get(bars[i].time);\n        if (!b) continue;\n        const x = ts.logicalToCoordinate(i);\n        if (x == null) continue;\n        const porP = new Map(b.rows.map((r) => [r[0], r]));\n        const maxV = Math.max(1, ...b.rows.map((r) => r[1] + r[2]));\n        const xe = x - meia + (fp.tipo ? 5 : 0), larg = meia * 2 - (fp.tipo ? 5 : 0);\n        let yMax = -Infinity;\n        for (const r of b.rows) {\n          const [p, c, v, n] = r;\n          const yT = y(p + passo / 2), yB = y(p - passo / 2);\n          if (yT == null || yB == null) continue;\n          yMax = Math.max(yMax, yB);\n          const hh = Math.max(1, yB - yT - (h >= 4 ? 1 : 0));\n          const d = c - v;\n          // fundo e barra do tamanho do volume naquele preço\n          ctx.fillStyle = \"rgba(20,24,33,0.92)\";\n          ctx.fillRect(xe, yT, larg, hh);\n          const forca = (c + v) / maxV, cor = d >= 0 ? \"38,166,154\" : \"239,83,80\";\n          ctx.fillStyle = `rgba(${cor},${(0.3 + 0.45 * Math.abs(d) / Math.max(1, c + v)).toFixed(2)})`;\n          ctx.fillRect(xe, yT, Math.max(1, larg * forca), hh);\n          if (!texto) continue;\n          const vAbaixo = porP.get(p - passo)?.[2] || 0, cAcima = porP.get(p + passo)?.[1] || 0;\n          const desC = c > 0 && c >= deseq * Math.max(1, vAbaixo), desV = v > 0 && v >= deseq * Math.max(1, cAcima);\n          const ym = yT + hh / 2, xm = xe + larg / 2;\n          if (modo === \"Venda x Compra\" || !modo) {\n            ctx.font = fonte(px, desV); ctx.fillStyle = desV ? \"#ff6b6b\" : \"#dfe5f0\"; ctx.textAlign = \"right\"; ctx.fillText(fmt(v), xm - 4, ym);\n            ctx.font = fonte(px); ctx.fillStyle = \"#6b7385\"; ctx.textAlign = \"center\"; ctx.fillText(\"x\", xm, ym);\n            ctx.font = fonte(px, desC); ctx.fillStyle = desC ? \"#3ddc97\" : \"#dfe5f0\"; ctx.textAlign = \"left\"; ctx.fillText(fmt(c), xm + 4, ym);\n          } else {\n            const val = modo === \"Delta\" ? d : modo === \"Negocios\" ? n : c + v;\n            ctx.font = fonte(px); ctx.textAlign = \"center\";\n            ctx.fillStyle = modo === \"Delta\" ? (d >= 0 ? \"#3ddc97\" : \"#ff6b6b\") : \"#dfe5f0\";\n            ctx.fillText((modo === \"Delta\" && d > 0 ? \"+\" : \"\") + fmt(val), xm, ym);\n          }\n        }\n        // candle fininho à esquerda, para não perder a abertura e o fechamento\n        if (fp.tipo) {\n          const k = bars[i], yo = y(k.open), yc = y(k.close), yh = y(k.high), yl = y(k.low);\n          if (yo != null && yc != null && yh != null && yl != null) {\n            const cor = k.close >= k.open ? \"#26a69a\" : \"#ef5350\";\n            ctx.fillStyle = cor; ctx.fillRect(x - meia, yh, 1, Math.max(1, yl - yh));\n            ctx.fillRect(x - meia, Math.min(yo, yc), 3, Math.max(1, Math.abs(yc - yo)));\n          }\n        }\n        // POC da vela\n        const pc = [y(b.poc + passo / 2), y(b.poc - passo / 2)];\n        if (pc[0] != null && pc[1] != null) {\n          ctx.strokeStyle = \"#ffca28\"; ctx.lineWidth = 1.5;\n          ctx.strokeRect(xe + 0.5, pc[0] + 0.5, larg - 1, Math.max(1, pc[1] - pc[0] - 1));\n        }\n      }\n    }\n\n  }\n}\n// Bolhas no preço exato (big trades / volume clusters). O indicador devolve\n// bolhas: { itens: [{ time, p, r, lado, txt, sub }], opacidade }: r de 0 a 1 (tamanho), lado +1 compradores /\n// -1 vendedores / 0 disputa; sub = segunda linha (ex.: \"V 68%\").\nexport class Bolhas {\n  constructor(pane, b = {}) {\n    this.pane = pane;\n    this.b = b;\n    this._view = {\n      zOrder: () => \"top\",\n      renderer: () => ({ draw: (t) => t.useMediaCoordinateSpace(({ context, mediaSize }) => this.desenhar(context, mediaSize)) }),\n    };\n  }\n  attached({ series, requestUpdate }) { this.series = series; this.requestUpdate = requestUpdate; }\n  detached() { this.series = null; }\n  updateAllViews() {}\n  paneViews() { return [this._view]; }\n\n  desenhar(ctx, size) {\n    const bars = this.pane.shown, ts = this.pane.chart.timeScale(), itens = this.b.itens || [], zonas = this.b.zonas || [];\n    if (!bars?.length || !this.series || (!itens.length && !zonas.length)) return;\n    const vis = ts.getVisibleLogicalRange();\n    if (!vis) return;\n    const sp = ts.options().barSpacing || 6;\n    const rMax = Math.max(12, Math.min(40, sp * 2.6)) * (this.b.escala || 1);\n    const idx = new Map();\n    const a = Math.max(0, Math.floor(vis.from) - 3), z = Math.min(bars.length - 1, Math.ceil(vis.to) + 3);\n    for (let i = a; i <= z; i++) idx.set(bars[i].time, i);\n    // caixas de ABSORÇÃO (laranja) e EXAUSTÃO (roxo), por baixo das bolhas\n    const xDe = (t) => { let lo = 0, hi = bars.length - 1; while (lo < hi) { const m = (lo + hi) >> 1; if (bars[m].time < t) lo = m + 1; else hi = m; } return ts.logicalToCoordinate(lo); };\n    for (const zn of zonas) {\n      const xa = xDe(zn.de), xb = xDe(zn.ate), ya = this.series.priceToCoordinate(zn.pmax), yb = this.series.priceToCoordinate(zn.pmin);\n      if (xa == null || xb == null || ya == null || yb == null) continue;\n      const x0 = xa - sp / 2, w = Math.max(sp, xb - xa + sp), y0 = Math.min(ya, yb) - 3, h = Math.abs(yb - ya) + 6;\n      const cor = zn.tipo === \"abs\" ? \"255,152,0\" : \"179,136,255\";\n      if (this.b.discreto) { // so a caixa: laranja = absorcao, roxa = exaustao, sem texto\n        ctx.fillStyle = `rgba(${cor},0.07)`; ctx.fillRect(x0, y0, w, h);\n        ctx.strokeStyle = `rgba(${cor},0.85)`; ctx.lineWidth = 1.2; ctx.strokeRect(x0, y0, w, h);\n        continue;\n      }\n      ctx.fillStyle = `rgba(${cor},0.10)`; ctx.fillRect(x0, y0, w, h);\n      ctx.strokeStyle = `rgba(${cor},0.95)`; ctx.lineWidth = 1.5; ctx.strokeRect(x0, y0, w, h);\n      ctx.font = \"bold 10px -apple-system, Segoe UI, Roboto, sans-serif\";\n      const tw = ctx.measureText(zn.rotulo).width + 10, ly = zn.lado < 0 ? y0 + h + 3 : y0 - 17;\n      ctx.fillStyle = `rgba(${cor},0.95)`; ctx.fillRect(x0, ly, tw, 14);\n      ctx.fillStyle = \"#111\"; ctx.textAlign = \"left\"; ctx.textBaseline = \"middle\"; ctx.fillText(zn.rotulo, x0 + 5, ly + 7.5);\n    }\n    const cores = this.b.paleta === \"bookmap\" ? { 1: \"30,136,229\", \"-1\": \"225,228,235\", 0: \"255,193,7\" } : this.b.paleta === \"ciano\" ? { 1: \"0,229,255\", \"-1\": \"255,64,255\", 0: \"255,193,7\" } : { 1: \"0,230,140\", \"-1\": \"190,70,255\", 0: \"255,193,7\" }; // ciano/magenta (Big Trades) ou verde/roxo\n    const op = Math.max(0.1, Math.min(1, this.b.opacidade ?? 0.6));\n    ctx.textAlign = \"center\";\n    ctx.textBaseline = \"middle\";\n    for (const it of [...itens].sort((x, y) => x.r - y.r)) {\n      const i = idx.get(it.time);\n      if (i === undefined) continue;\n      const x = ts.logicalToCoordinate(i), y = this.series.priceToCoordinate(it.p);\n      if (x == null || y == null) continue;\n      const r = 5 + it.r * rMax, cor = cores[it.lado] ?? cores[0];\n      const g = ctx.createRadialGradient(x - r * 0.3, y - r * 0.3, r * 0.1, x, y, r);\n      g.addColorStop(0, `rgba(${cor},${op.toFixed(2)})`);\n      g.addColorStop(1, `rgba(${cor},${(op * 0.55).toFixed(2)})`);\n      ctx.shadowColor = `rgba(${cor},${(op * 0.9).toFixed(2)})`; ctx.shadowBlur = 8;\n      ctx.fillStyle = g;\n      ctx.beginPath(); ctx.arc(x, y, r, 0, Math.PI * 2); ctx.fill();\n      ctx.shadowBlur = 0;\n      if (it.preso) { ctx.strokeStyle = \"rgba(255,214,0,0.95)\"; ctx.lineWidth = 2.5; } else { ctx.strokeStyle = `rgba(255,255,255,${Math.min(0.9, op + 0.2).toFixed(2)})`; ctx.lineWidth = 1.5; } ctx.stroke();\n      if (it.txt && r >= 10) {\n        ctx.font = `bold ${r >= 18 ? 11 : 9}px -apple-system, Segoe UI, Roboto, sans-serif`;\n        ctx.fillStyle = it.lado === 0 ? \"#1b1b1b\" : \"#ffffff\";\n        const duas = it.sub && r >= 15;\n        ctx.fillText(it.txt, x, duas ? y - 5 : y);\n        if (duas) { ctx.font = `bold 9px -apple-system, Segoe UI, Roboto, sans-serif`; ctx.fillText(it.sub, x, y + 7); }\n      }\n    }\n  }\n}\n\n// Grade de niveis redondos (WIN de 100 em 100, WDO de 5 em 5, BIT de 1.000 em 1.000)\nexport class GradeNiveis {\n  constructor(pane) {\n    this.pane = pane;\n    this._view = { zOrder: () => \"bottom\", renderer: () => ({ draw: (t) => t.useMediaCoordinateSpace(({ context, mediaSize }) => this.desenhar(context, mediaSize)) }) };\n  }\n  attached({ series }) { this.series = series; }\n  detached() { this.series = null; }\n  updateAllViews() {}\n  paneViews() { return [this._view]; }\n  passo() {\n    const sym = (this.pane.cfg && this.pane.cfg.symbol) || \"\";\n    if (/^CSV:WIN/.test(sym)) return [100, 500, 0];\n    if (/^CSV:WDO/.test(sym)) return [5, 25, 1];\n    if (/^CSV:BIT/.test(sym)) return [1000, 5000, 0];\n    return null;\n  }\n  desenhar(ctx, size) {\n    const P = this.passo(); if (!P || !this.series) return;\n    const [passo, forte, dec] = P;\n    const a = this.series.coordinateToPrice(0), b = this.series.coordinateToPrice(size.height);\n    if (a == null || b == null) return;\n    const hi = Math.max(a, b), lo = Math.min(a, b);\n    if ((hi - lo) / passo > 80) return; // muito afastado: nao enche de linhas\n    ctx.save();\n    ctx.font = \"bold 11px -apple-system, Segoe UI, Roboto, sans-serif\"; ctx.textAlign = \"right\"; ctx.textBaseline = \"bottom\";\n    for (let v = Math.ceil(lo / passo) * passo; v <= hi; v += passo) {\n      const y = Math.round(this.series.priceToCoordinate(v)) + 0.5; if (!isFinite(y)) continue;\n      const f = Math.abs(v / forte - Math.round(v / forte)) < 1e-9;\n      ctx.strokeStyle = f ? \"rgba(226,232,240,0.30)\" : \"rgba(203,213,225,0.13)\"; ctx.lineWidth = 1; ctx.setLineDash(f ? [] : [4, 4]);\n      ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(size.width, y); ctx.stroke();\n      // sem numeros: o preco ja esta no eixo (e nao cobre o perfil de strikes)\n    }\n    ctx.restore();\n  }\n}\n// Mapa de calor do gamma (GEX por strike ao longo do tempo). O indicador devolve\n// mapaCalor: { colunas: [{ de, ate, cel: [[preco, gex], ...] }], max, gap, opacidade, espessura }\n// ciano = gamma positivo (dealer freia o preco), magenta = gamma negativo (dealer acelera). Mais forte = mais claro.\nexport class MapaCalor {\n  constructor(pane, m = {}) {\n    this.pane = pane;\n    this.m = m;\n    this._view = { zOrder: () => \"bottom\", renderer: () => ({ draw: (t) => t.useMediaCoordinateSpace(({ context, mediaSize }) => this.desenhar(context, mediaSize)) }) };\n  }\n  attached({ series, requestUpdate }) { this.series = series; this.requestUpdate = requestUpdate; }\n  detached() { this.series = null; }\n  updateAllViews() {}\n  paneViews() { return [this._view]; }\n  indice(bars, t) { let lo = 0, hi = bars.length - 1; while (lo < hi) { const k = (lo + hi) >> 1; if (bars[k].time < t) lo = k + 1; else hi = k; } return lo; }\n  desenhar(ctx, size) {\n    const bars = this.pane.shown, ts = this.pane.chart.timeScale(), M = this.m;\n    if (!bars?.length || !this.series || !M.colunas?.length || !(M.max > 0)) return;\n    const vis = ts.getVisibleLogicalRange(); if (!vis) return;\n    const tA = bars[Math.max(0, Math.floor(vis.from) - 2)].time, tZ = bars[Math.min(bars.length - 1, Math.ceil(vis.to) + 2)].time;\n    const sp = ts.options().barSpacing || 6, op = Math.max(0.1, Math.min(1, M.opacidade ?? 0.85));\n    const yA = this.series.priceToCoordinate(1000), yB = this.series.priceToCoordinate(1000 + (M.gap || 1));\n    const hBase = yA != null && yB != null ? Math.abs(yA - yB) : 6;\n    const h = Math.max(3, Math.min(60, hBase * Math.max(0.1, Math.min(1, M.espessura ?? 0.7))));\n    const pos = M.corPos || \"64,224,208\", neg = M.corNeg || \"255,20,147\";\n    for (const c of M.colunas) {\n      if (c.ate < tA || c.de > tZ) continue;\n      const xa = ts.logicalToCoordinate(this.indice(bars, c.de)), xb = ts.logicalToCoordinate(this.indice(bars, c.ate));\n      if (xa == null || xb == null) continue;\n      const x0 = xa - sp / 2, w = Math.max(1, xb - xa + sp);\n      for (const [p, g, fator] of c.cel) {\n        const y = this.series.priceToCoordinate(p); if (y == null || y < -h || y > size.height + h) continue;\n        const rel = Math.abs(g) / M.max; if (rel < (M.minimo ?? 0.04)) continue;\n        const f = Math.min(1, Math.pow(rel, M.gama || 0.6)) * (fator ?? 1);\n        const cor = g >= 0 ? pos : neg;\n        if (M.forma === \"elipse\") { // bolha deitada: brilho no centro que some nas bordas\n          const rx = Math.max(2, w * 0.85), ry = Math.max(2, h * 0.5), a = op * (0.35 + 0.65 * f);\n          ctx.save(); ctx.translate(x0 + w / 2, y); ctx.scale(rx / ry, 1);\n          const gr = ctx.createRadialGradient(0, 0, 0, 0, 0, ry);\n          gr.addColorStop(0, `rgba(${cor},${a.toFixed(3)})`); gr.addColorStop(0.45, `rgba(${cor},${(a * 0.6).toFixed(3)})`); gr.addColorStop(1, `rgba(${cor},0)`);\n          ctx.fillStyle = gr; ctx.beginPath(); ctx.arc(0, 0, ry, 0, Math.PI * 2); ctx.fill(); ctx.restore();\n          continue;\n        }\n        const xx = M.forma === \"bloco\" ? x0 + 0.5 : x0, ww = M.forma === \"bloco\" ? Math.max(1, w - 1) : w; // blocos: 1 px entre um e outro\n        ctx.fillStyle = `rgba(${cor},${(op * f * 0.22).toFixed(3)})`; ctx.fillRect(xx, y - h / 2, ww, h);           // brilho em volta\n        ctx.fillStyle = `rgba(${cor},${(op * f * 0.5).toFixed(3)})`; ctx.fillRect(xx, y - h * 0.32, ww, h * 0.64);  // faixa\n        ctx.fillStyle = `rgba(${cor},${(op * f * 0.85).toFixed(3)})`; ctx.fillRect(xx, y - h * 0.14, ww, h * 0.28); // centro\n      }\n    }\n    // niveis sendo adicionados hoje (opcoes negociadas): anel branco no strike, no bloco em que entraram\n    if (M.novos && M.novos.length) {\n      ctx.font = \"bold 9px -apple-system, Segoe UI, Roboto, sans-serif\"; ctx.textAlign = \"left\"; ctx.textBaseline = \"middle\";\n      const gmax = Math.max(1, ...M.novos.map((x) => Math.abs(x.g)));\n      for (const nv of M.novos) {\n        if (nv.ate < tA || nv.t > tZ) continue;\n        const xa = ts.logicalToCoordinate(this.indice(bars, nv.t)), xb = ts.logicalToCoordinate(this.indice(bars, nv.ate)), y = this.series.priceToCoordinate(nv.p);\n        if (xa == null || xb == null || y == null) continue;\n        const xc = (xa + xb) / 2, rx = Math.max(4, (xb - xa + sp) / 2), ry = Math.max(3, Math.min(h * 0.6, 4 + 6 * Math.sqrt(Math.abs(nv.g) / gmax)));\n        ctx.strokeStyle = nv.g >= 0 ? `rgba(${pos},1)` : `rgba(${neg},1)`; ctx.lineWidth = 2;\n        ctx.shadowColor = \"rgba(255,255,255,0.8)\"; ctx.shadowBlur = 6;\n        ctx.beginPath(); ctx.ellipse(xc, y, rx, ry, 0, 0, Math.PI * 2); ctx.stroke(); ctx.shadowBlur = 0;\n        ctx.fillStyle = \"rgba(240,244,250,0.95)\"; ctx.fillText(\"+\" + nv.q, xc + rx + 3, y - ry - 2);\n      }\n    }\n  }\n}\n// Nos de volume (HVN): linhas que seguem ate o preco consumir o no, cor do amarelo (fraco) ao vermelho (forte),\n// e caixas de VENDEDORES/COMPRADORES PRESOS. O indicador devolve nos: { linhas: [{ de, ate, p, f, abs }], zonas: [...] }\nexport class Nos {\n  constructor(pane, d = {}) {\n    this.pane = pane; this.d = d;\n    this._view = { zOrder: () => \"normal\", renderer: () => ({ draw: (t) => t.useMediaCoordinateSpace(({ context, mediaSize }) => this.desenhar(context, mediaSize)) }) };\n  }\n  attached({ series }) { this.series = series; }\n  detached() { this.series = null; }\n  updateAllViews() {}\n  paneViews() { return [this._view]; }\n  x(bars, ts, t, fim) {\n    if (t == null) return fim;\n    let lo = 0, hi = bars.length - 1; while (lo < hi) { const k = (lo + hi) >> 1; if (bars[k].time < t) lo = k + 1; else hi = k; }\n    return ts.logicalToCoordinate(lo);\n  }\n  desenhar(ctx, size) {\n    const bars = this.pane.shown, ts = this.pane.chart.timeScale(); if (!bars?.length || !this.series) return;\n    const FONTE = \"-apple-system, Segoe UI, Roboto, sans-serif\";\n    // legendas legiveis: cor sem transparencia, fundo escuro e sem uma em cima da outra\n    const solida = (c) => { const m = /rgba?\\(([^)]+)\\)/.exec(c || \"\"); if (!m) return c || \"#cfd8dc\"; const v = m[1].split(\",\").map((x) => x.trim()); return \"rgb(\" + v.slice(0, 3).join(\",\") + \")\"; };\n    const ocupados = [];\n    const etiqueta = (txt, x, y, cor, alinh, apagado) => { // x = ponta (esquerda ou direita), y = base do texto\n      ctx.font = (apagado ? \"\" : \"bold \") + \"14px \" + FONTE; const w = ctx.measureText(txt).width + 12, h = 21;\n      let x0 = Math.max(2, Math.min(alinh === \"right\" ? x - w : x, size.width - 62 - w)), y0 = y - h; // nao corta na borda\n      for (let t = 0; t < 12; t++) { const bate = ocupados.find((o) => x0 < o.x + o.w && x0 + w > o.x && y0 < o.y + o.h && y0 + h > o.y); if (!bate) break; y0 = bate.y + bate.h + 1; }\n      ocupados.push({ x: x0, y: y0, w, h });\n      ctx.globalAlpha = apagado ? 0.75 : 1;\n      ctx.fillStyle = \"rgba(10,13,20,0.82)\"; ctx.fillRect(x0, y0, w, h);\n      ctx.fillStyle = solida(cor); ctx.fillRect(x0, y0, 3, h);\n      ctx.fillStyle = apagado ? \"#90a4ae\" : solida(cor); ctx.textAlign = \"left\"; ctx.textBaseline = \"middle\"; ctx.fillText(txt, x0 + 7, y0 + h / 2 + 0.5);\n      ctx.globalAlpha = 1;\n    };\n    const textos = [];\n    // sessoes (Asia, Londres, NY): fundo leve na altura toda + linha no inicio + faixa colorida com o nome no topo\n    for (const s of this.d.sessoes || []) {\n      let xa = this.x(bars, ts, s.de, size.width), xb = this.x(bars, ts, s.ate, size.width);\n      if (xa == null || xb == null || xb < 0 || xa > size.width) continue;\n      const ini = xa; xa = Math.max(0, xa); xb = Math.min(size.width, xb); const w = Math.max(1, xb - xa);\n      const op = (s.opac ?? 0.07) * (s.cor.startsWith(\"41,\") ? 1.35 : 1); ctx.fillStyle = \"rgba(\" + s.cor + \",\" + Math.min(0.8, op) + \")\"; ctx.fillRect(xa, 0, w, size.height);\n      if (ini >= 0) { ctx.strokeStyle = \"rgba(\" + s.cor + \",1)\"; ctx.lineWidth = 2; ctx.setLineDash([]); ctx.beginPath(); ctx.moveTo(Math.round(ini) + 0.5, 0); ctx.lineTo(Math.round(ini) + 0.5, size.height); ctx.stroke(); }\n      ctx.fillStyle = \"rgba(\" + s.cor + \",0.85)\"; ctx.fillRect(xa, 0, w, 22);\n      ctx.font = \"bold 14px \" + FONTE; const tw = ctx.measureText(s.txt).width;\n      if (w > tw + 10) { ctx.fillStyle = \"#0b0f15\"; ctx.textAlign = \"left\"; ctx.textBaseline = \"middle\"; ctx.fillText(s.txt, Math.min(xa + 6, xb - tw - 6), 11.5); }\n      else if (w > 24) { const ab = s.txt.slice(0, 2); ctx.fillStyle = \"#0b0f15\"; ctx.textAlign = \"left\"; ctx.textBaseline = \"middle\"; ctx.fillText(ab, xa + 4, 11.5); }\n    }\n    // caixas coloridas atras de tudo (sessoes, FVG, order blocks, alvo/stop): { de, ate, pmin, pmax, cor, borda, larg, tracejado, txt, txtCor, txtBaixo }\n    for (const c of this.d.caixas || []) {\n      const xa = this.x(bars, ts, c.de, size.width), xb = this.x(bars, ts, c.ate, size.width), ya = this.series.priceToCoordinate(c.pmax), yb = this.series.priceToCoordinate(c.pmin);\n      if (xa == null || xb == null || ya == null || yb == null || xb < 0 || xa > size.width) continue;\n      const y0 = Math.min(ya, yb), h = Math.max(1, Math.abs(yb - ya)), w = Math.max(2, xb - xa);\n      if (c.cor) { ctx.fillStyle = c.cor; ctx.fillRect(xa, y0, w, h); }\n      if (c.borda) { ctx.strokeStyle = c.borda; ctx.lineWidth = c.larg || 1; ctx.setLineDash(c.tracejado ? [5, 4] : []); ctx.strokeRect(xa + 0.5, y0 + 0.5, w - 1, h - 1); ctx.setLineDash([]); }\n      if (c.txt && w > 30) textos.push(() => etiqueta(c.txt, Math.max(2, xa), c.txtBaixo ? y0 + h + 22 : y0 - 1, c.txtCor || c.borda, \"left\", false));\n    }\n    // niveis com nome: { de, ate, p, cor, larg, tracejado, txt } (o nome fica na ponta direita, em cima da linha)\n    for (const l of this.d.niveis || []) {\n      const xa = this.x(bars, ts, l.de, size.width), xb = this.x(bars, ts, l.ate, size.width), y = this.series.priceToCoordinate(l.p);\n      if (xa == null || xb == null || y == null || xb < 0 || xa > size.width) continue;\n      ctx.strokeStyle = l.cor; ctx.lineWidth = l.larg || 1.5; ctx.setLineDash(l.tracejado ? [6, 4] : []);\n      ctx.beginPath(); ctx.moveTo(xa, Math.round(y) + 0.5); ctx.lineTo(xb, Math.round(y) + 0.5); ctx.stroke(); ctx.setLineDash([]);\n      if (l.txt) { const ap = /varrido|rompido/.test(l.txt), xu = ts.logicalToCoordinate(bars.length - 1); // vivo: legenda no espaco vazio depois do ultimo candle\n        if (xu != null && xb >= xu - 1) textos.push(() => etiqueta(l.txt, xu + 10, y + 10, l.cor, \"left\", ap)); else textos.push(() => etiqueta(l.txt, Math.min(xb, size.width - 60) - 2, y + 10, l.cor, \"right\", ap)); }\n    }\n    // as legendas por cima das caixas e linhas: primeiro as dos niveis vivos, depois as apagadas\n    for (const f of textos) f();\n    // painel de status no canto de cima: { titulo, linhas: [{ txt, cor }], lado: 'esq'|'dir' }\n    if (this.d.painel && this.d.painel.linhas?.length) {\n      const P = this.d.painel, FS = 14, lh = 22;\n      const clara = (c) => { const m = /rgba?\\(([^)]+)\\)/.exec(c || \"\") || null; let v; if (m) v = m[1].split(\",\").slice(0, 3).map(Number); else if (/^#[0-9a-f]{6}$/i.test(c || \"\")) v = [1, 3, 5].map((q) => parseInt(c.slice(q, q + 2), 16)); else return \"#e6e9ee\"; return \"rgb(\" + v.map((x) => Math.round(x + (255 - x) * 0.35)).join(\",\") + \")\"; }; // cor mais clara: le no fundo preto\n      ctx.font = \"bold \" + FS + \"px \" + FONTE;\n      const lw = Math.max(ctx.measureText(P.titulo || \"\").width, ...P.linhas.map((x) => { ctx.font = \"bold \" + FS + \"px \" + FONTE; return ctx.measureText(x.txt).width; })) + 26, ph = (P.titulo ? 28 : 8) + P.linhas.length * lh + 8;\n      const x0 = P.lado === \"dir\" ? size.width - lw - 70 : 8, y0 = 50; // abaixo da faixa das sessoes e do nome do ativo\n      ctx.fillStyle = \"rgba(6,8,12,0.97)\"; ctx.fillRect(x0, y0, lw, ph); ctx.strokeStyle = \"rgba(255,255,255,0.35)\"; ctx.lineWidth = 1; ctx.strokeRect(x0 + 0.5, y0 + 0.5, lw - 1, ph - 1);\n      let y = y0 + 8; ctx.textAlign = \"left\"; ctx.textBaseline = \"top\";\n      if (P.titulo) { ctx.font = \"bold \" + (FS + 1) + \"px \" + FONTE; ctx.fillStyle = \"#ffffff\"; ctx.fillText(P.titulo, x0 + 12, y); y += 24; ctx.fillStyle = \"rgba(255,255,255,0.2)\"; ctx.fillRect(x0 + 8, y - 4, lw - 16, 1); y += 4; }\n      for (const x of P.linhas) { ctx.font = \"bold \" + FS + \"px \" + FONTE; ctx.fillStyle = clara(x.cor); ctx.fillText(x.txt, x0 + 12, y); y += lh; }\n    }\n    // sinais grandes (UT Bot etc.): seta + etiqueta com texto, afastados da vela. { time, p, acima, txt, cor }\n    for (const s of this.d.sinais || []) {\n      const x = this.x(bars, ts, s.time, null), y = this.series.priceToCoordinate(s.p);\n      if (x == null || y == null || x < -60 || x > size.width + 60) continue;\n      if (s.pequeno) { // marca discreta: ponto + texto curto\n        const yp = y + (s.acima ? -1 : 1) * (s.dist || 6);\n        ctx.fillStyle = s.cor; ctx.beginPath(); ctx.arc(x, yp, 3.5, 0, 7); ctx.fill();\n        if (s.txt && ts.options().barSpacing >= 4) { ctx.font = \"bold 12px -apple-system, Segoe UI, Roboto, sans-serif\"; ctx.textAlign = \"center\"; ctx.textBaseline = s.acima ? \"bottom\" : \"top\"; ctx.fillText(s.txt, x, yp + (s.acima ? -5 : 5)); }\n        continue;\n      }\n      const dir = s.acima ? -1 : 1, d0 = s.dist || 14, ya = y + dir * d0, a = 9;\n      ctx.fillStyle = s.cor; ctx.beginPath();\n      ctx.moveTo(x, ya); ctx.lineTo(x - a, ya + dir * a * 1.3); ctx.lineTo(x + a, ya + dir * a * 1.3); ctx.closePath(); ctx.fill();\n      if (!s.txt) continue;\n      ctx.font = \"bold 13px -apple-system, Segoe UI, Roboto, sans-serif\"; ctx.textAlign = \"center\"; ctx.textBaseline = \"middle\";\n      const tw = ctx.measureText(s.txt).width + 14, th = 20, yb = ya + dir * (a * 1.3 + 3) + (s.acima ? -th : 0);\n      ctx.fillStyle = s.cor; ctx.beginPath(); (ctx.roundRect ? ctx.roundRect(x - tw / 2, yb, tw, th, 4) : ctx.rect(x - tw / 2, yb, tw, th)); ctx.fill();\n      ctx.fillStyle = s.texto || \"#ffffff\"; ctx.fillText(s.txt, x, yb + th / 2 + 0.5);\n    }\n    for (const z of this.d.zonas || []) {\n      const xa = this.x(bars, ts, z.de, size.width), xb = this.x(bars, ts, z.ate, size.width), ya = this.series.priceToCoordinate(z.pmax), yb = this.series.priceToCoordinate(z.pmin);\n      if (xa == null || xb == null || ya == null || yb == null || xb < 0) continue;\n      const y0 = Math.min(ya, yb) - 6, h = Math.abs(yb - ya) + 12;\n      ctx.fillStyle = \"rgba(120,30,40,0.28)\"; ctx.fillRect(xa, y0, Math.max(4, xb - xa), h);\n      ctx.font = \"bold 12px -apple-system, Segoe UI, Roboto, sans-serif\"; const tw = ctx.measureText(z.rotulo).width + 16;\n      const xt = Math.max(xa + 4, Math.min(xb - tw - 4, (xa + xb) / 2 - tw / 2)), yt = y0 + h + 4;\n      ctx.fillStyle = \"rgba(20,22,28,0.9)\"; ctx.fillRect(xt, yt, tw, 18);\n      ctx.fillStyle = z.lado > 0 ? \"#ff6b6b\" : \"#4dd0e1\"; ctx.textAlign = \"left\"; ctx.textBaseline = \"middle\"; ctx.fillText(z.rotulo, xt + 8, yt + 9.5);\n    }\n    const cor = (f) => f > 0.66 ? \"255,72,20\" : f > 0.33 ? \"255,152,0\" : \"255,226,120\";\n    this._rot = [];\n    for (const l of this.d.linhas || []) {\n      const xa = this.x(bars, ts, l.de, size.width), xb = this.x(bars, ts, l.ate, size.width), y = this.series.priceToCoordinate(l.p);\n      if (xa == null || xb == null || y == null || xb < 0 || xa > size.width) continue;\n      const g = ctx.createLinearGradient(xa, 0, Math.max(xa + 1, xb), 0);\n      g.addColorStop(0, `rgba(${cor(l.f)},0.95)`); g.addColorStop(1, `rgba(${cor(l.f * 0.6)},0.75)`);\n      ctx.fillStyle = g; const th = (l.abs ? 3 : 1.5) + 3 * l.f;\n      if (l.meia) { // no como faixa (area do no) com 30% de opacidade e os numeros dentro\n        const yT = this.series.priceToCoordinate(l.p + l.meia), yB = this.series.priceToCoordinate(l.p - l.meia);\n        if (yT == null || yB == null) continue;\n        const hh = Math.max(12, yB - yT), y0 = (yT + yB) / 2 - hh / 2;\n        ctx.fillStyle = `rgba(${cor(l.f)},${l.opac || 0.3})`; ctx.fillRect(xa, y0, Math.max(2, xb - xa), hh);\n        ctx.fillStyle = `rgba(${cor(l.f)},0.9)`; ctx.fillRect(xa, y0, 2, hh);\n        ctx.font = \"bold 11px -apple-system, Segoe UI, Roboto, sans-serif\";\n        const wt = (l.txt ? ctx.measureText(l.txt).width + 8 : 0) + (l.cons ? ctx.measureText(l.cons).width : 0) + 8;\n        const xt = Math.max(xa + 6, Math.min(xb, size.width) - wt - 2); // na ponta da faixa, onde ela termina\n        const yc = y0 + hh / 2, perto = (this._rot || []).some((q) => Math.abs(q.y - yc) < 13 && Math.abs(q.x - xt) < 160);\n        if (xb - xa > 50 && !perto && (l.txt || l.cons)) {\n          (this._rot ||= []).push({ x: xt, y: yc });\n          ctx.font = \"bold 11px -apple-system, Segoe UI, Roboto, sans-serif\"; ctx.textAlign = \"left\"; ctx.textBaseline = \"middle\";\n          let x = xt;\n          ctx.fillStyle = \"rgba(14,17,23,0.85)\"; ctx.fillRect(xt - 4, y0 + hh / 2 - 8, wt, 16); // fundo: le por cima das bolhas\n          if (l.txt) { ctx.fillStyle = \"#4fc3f7\"; ctx.fillText(l.txt, x, y0 + hh / 2); x += ctx.measureText(l.txt).width + 8; }\n          if (l.cons) { ctx.fillStyle = \"#ffffff\"; ctx.fillText(l.cons, x, y0 + hh / 2); }\n        }\n        continue;\n      }\n      ctx.fillRect(xa, y - th / 2, Math.max(2, xb - xa), th);\n      if (l.txt) { // quantidade de contratos no no\n        ctx.font = \"bold 11px -apple-system, Segoe UI, Roboto, sans-serif\"; ctx.textAlign = \"right\"; ctx.textBaseline = \"bottom\";\n        const xt = Math.min(size.width - 70, Math.max(xa + 40, xb - 4)), tw = ctx.measureText(l.txt).width + 8;\n        ctx.fillStyle = \"rgba(20,22,28,0.85)\"; ctx.fillRect(xt - tw, y - th / 2 - 16, tw, 14);\n        ctx.fillStyle = `rgb(${cor(l.f)})`; ctx.fillText(l.txt, xt - 4, y - th / 2 - 3);\n      }\n    }\n  }\n}\n// <<< level-profile (gex-sync) <<<\n";
const INICIO = '\n// >>> level-profile (gex-sync) >>>', FIM = '// <<< level-profile (gex-sync) <<<';
const GANCHO = `      // >>> gex-sync
      if (globalThis.QT_FUNDO_PRETO !== false && this.chart) { // fundo do grafico preto puro (sem o azulado do tema)
        const lo = this.chart.options().layout || {};
        if (!lo.background || lo.background.color !== "#000000")
          this.chart.applyOptions({ layout: { background: { type: "solid", color: "#000000" } }, grid: { vertLines: { color: "rgba(255,255,255,0.05)" }, horzLines: { color: "rgba(255,255,255,0.05)" } } });
      }
      if (res.levelProfile || res.levelLines) {
        const lp = new LevelProfile(this, res.levelProfile || {}, res.levelLines || []);
        this.main.attachPrimitive(lp);
        this.vpPrims.push(lp);
      }
      if (res.mapaCalor) {
        const mc = new MapaCalor(this, res.mapaCalor);
        this.main.attachPrimitive(mc);
        this.vpPrims.push(mc);
      }
      if (res.nos) {
        const ns = new Nos(this, res.nos);
        this.main.attachPrimitive(ns);
        this.vpPrims.push(ns);
      }
      if (res.perfisVolume) {
        const pv = new PerfilVolume(this, res.perfisVolume);
        this.main.attachPrimitive(pv);
        this.vpPrims.push(pv);
      }
      if (res.footprint) {
        const fp = new Footprint(this, res.footprint);
        this.main.attachPrimitive(fp);
        this.vpPrims.push(fp);
      }
      if (res.bolhas) {
        const bo = new Bolhas(this, res.bolhas);
        this.main.attachPrimitive(bo);
        this.vpPrims.push(bo);
      }
      // <<< gex-sync
`;
const GANCHOS_ANTIGOS = [
  `      if (res.levelProfile) { // gex-sync
        const lp = new LevelProfile(this, res.levelProfile);
        this.main.attachPrimitive(lp);
        this.vpPrims.push(lp);
      }
`,
  `      if (res.levelProfile || res.levelLines) { // gex-sync
        const lp = new LevelProfile(this, res.levelProfile || {}, res.levelLines || []);
        this.main.attachPrimitive(lp);
        this.vpPrims.push(lp);
      }
`,
];
const PONTO = '      const outs = def.outputs.filter((o) => Array.isArray(res[o.key]));';
const IMPORT_RE = /import \{ VolumeProfile, SessionVolumeProfile, RangeVolumeProfile[^}]*\} from "\.\/volume-profile\.js";/;
const IMPORT = 'import { VolumeProfile, SessionVolumeProfile, RangeVolumeProfile, LevelProfile, PerfilVolume, Footprint, Bolhas, GradeNiveis, MapaCalor, Nos } from "./volume-profile.js";';

// Footprint como tipo de gráfico (menu Candles / Heikin Ashi / ...). Cada item: [âncora, texto novo, antes?]
const TIPO = [
  ['  ["heikin", "Heikin Ashi"],\n', '  ["footprint", "Footprint"], // gex-sync\n', false],
  ['    else\n      this.main = this.chart.addSeries(LW.CandlestickSeries, {\n        ...common,\n        upColor: up,', `    else if (t === "footprint") // gex-sync
      this.main = this.chart.addSeries(LW.CandlestickSeries, {
        ...common,
        upColor: "rgba(0,0,0,0)",
        downColor: "rgba(0,0,0,0)",
        borderVisible: false,
        wickVisible: false,
        priceLineColor: "#9aa4b2",
      });
`, true],
  ['    const simple = [\n      "candles",', '    const simple = [\n      "footprint", // gex-sync\n      "candles",', 'troca'],
  ["    // candle colours from indicators (Pine's barcolor), only on charts drawn from the real bars\n", `    // >>> gex-sync footprint
    if (this.cfg.type === "footprint" && n && !this.cfg.indicators.some((x) => x.id === "custom:footprint-win" && !x.hidden)) {
      let fp = { barras: [], aviso: "Footprint: sem negocios ainda. WIN/WDO: Atualizar WIN e WDO; ES, NQ, MYM e QQQ: tempo real do BlackArrow com o mercado aberto." };
      if (BY_ID["custom:footprint-win"] && /^CSV:(WIN|WDO|BIT|ES|NQ|MNQ|MYM|QQQ|MCL|MGC)(?![A-Z])/.test(this.cfg.symbol || "")) {
        try { fp = compute("custom:footprint-win", bars, {}).footprint || fp; } catch { /* sem dados */ }
      } else if (BY_ID["custom:footprint-win"]) fp.aviso = "Footprint so tem dados no CSV:WIN, WDO, BIT, ES, NQ, MYM e QQQ. Aqui: candles.";
      const prim = new Footprint(this, { ...fp, tipo: true });
      this.main.attachPrimitive(prim);
      this.vpPrims.push(prim);
    }
    // <<< gex-sync footprint
`, true],
];
function aplicarTipo(b) {
  // tira a versão anterior (se houver) antes de pôr a atual
  b = b.replace('  ["footprint", "Footprint"], // gex-sync\n', '')
    .replace(/    else if \(t === "footprint"\) \/\/ gex-sync\n[\s\S]*?      \}\);\n/, '')
    .replace('      "footprint", // gex-sync\n', '')
    .replace(/    \/\/ >>> gex-sync footprint\n[\s\S]*?    \/\/ <<< gex-sync footprint\n/, '');
  for (const [ancora, novo, antes] of TIPO) {
    if (!b.includes(ancora)) return null;
    b = b.replace(ancora, antes === 'troca' ? novo : antes ? novo + ancora : ancora + novo);
  }
  return b;
}

// Perfil de volume como ferramenta de desenho (barra da esquerda): dois cliques, início e fim.
const DESENHO = [
  ['import { BY_ID, compute } from "../lib/indicators.js"; // gex-sync\nimport { PerfilVolume } from "./volume-profile.js"; // gex-sync\n', null, 'topo'],
  ['  {\n    id: "fib",\n    label: "Fib retracement",', `  {
    id: "vprofile", // gex-sync
    label: "Perfil de volume (POC VAH VAL)",
    points: 2,
    icon: '<path d="M4 3v18M4 6h8M4 9h13M4 12h16M4 15h10M4 18h5"/>',
  },
`, true],
  ['      case "rect": {\n', `      case "vprofile": { // gex-sync
        desenharPerfil(this, ctx, size, d, a, b, active);
        break;
      }
`, true],
  ['      else if (["rect", "fib", "measure", "long", "short"].includes(d.type)) {', '      else if (["rect", "fib", "measure", "long", "short", "vprofile"].includes(d.type)) {', 'troca'],
];
const FUNCAO_PERFIL = `
// >>> gex-sync perfil
const _pvCache = new Map();
function desenharPerfil(layer, ctx, size, d, a, b, active) {
  const pane = layer.pane, bars = pane.shown || [];
  const t0 = Math.min(d.points[0].time, d.points[1].time), t1 = Math.max(d.points[0].time, d.points[1].time);
  const key = [t0, t1, bars.length, bars.at(-1)?.time, pane.cfg?.symbol, pane.cfg?.tf].join(":");
  let pf = _pvCache.get(key);
  if (pf === undefined) {
    pf = null;
    try {
      if (BY_ID["custom:perfil-volume"])
        pf = compute("custom:perfil-volume", bars, { inicio: t0, fim: t1, modo: "Periodo escolhido", estender: "Nao", largura: 70 }).perfisVolume?.[0] || null;
    } catch { pf = null; }
    if (_pvCache.size > 60) _pvCache.clear();
    _pvCache.set(key, pf);
  }
  ctx.save();
  ctx.strokeStyle = active ? "#2962ff" : "rgba(41,98,255,0.45)";
  ctx.setLineDash([4, 3]);
  ctx.beginPath(); ctx.moveTo(a.x, 0); ctx.lineTo(a.x, size.height); ctx.moveTo(b.x, 0); ctx.lineTo(b.x, size.height); ctx.stroke();
  ctx.setLineDash([]);
  if (!pf) {
    ctx.fillStyle = "#cfd6e4"; ctx.textAlign = "left";
    ctx.fillText(BY_ID["custom:perfil-volume"] ? "Perfil de volume: sem velas nesse trecho" : "Perfil de volume: rode node scripts/win-sync.mjs", Math.min(a.x, b.x) + 6, 30);
  } else {
    const pv = new PerfilVolume(pane, [pf]);
    pv.series = layer.series;
    pv.desenhar(ctx, size, false);
    pv.desenhar(ctx, size, true);
  }
  ctx.restore();
}
// <<< gex-sync perfil
`;
function aplicarDesenho(c) {
  c = c.replace('      case "rect": { // gex-sync estilo: cor e opacidade do interior\n', '      case "rect": {\n        // gex-sync estilo: cor e opacidade do interior\n')
    .replace('["rect", "ellipse", "fib",', '["rect", "fib",')
    .replace(/import \{ BY_ID, compute \} from "\.\.\/lib\/indicators\.js"; \/\/ gex-sync\n/, '')
    .replace(/import \{ PerfilVolume \} from "\.\/volume-profile\.js"; \/\/ gex-sync\n/, '')
    .replace(/  \{\n    id: "vprofile", \/\/ gex-sync\n[\s\S]*?  \},\n/, '')
    .replace(/      case "vprofile": \{ \/\/ gex-sync\n[\s\S]*?        break;\n      \}\n/, '')
    .replace('"long", "short", "vprofile"].includes', '"long", "short"].includes')
    .replace(/\n\/\/ >>> gex-sync perfil\n[\s\S]*?\/\/ <<< gex-sync perfil\n/, '');
  for (const [ancora, novo, modo] of DESENHO) {
    if (modo === 'topo') { const k = c.indexOf('\nexport const TOOLS'); if (k < 0) return null; c = c.slice(0, k + 1) + ancora + c.slice(k + 1); continue; }
    if (!c.includes(ancora)) return null;
    c = c.replace(ancora, modo === 'troca' ? novo : modo ? novo + ancora : ancora + novo);
  }
  return c + FUNCAO_PERFIL;
}

// Botão (seta) na legenda para recolher / mostrar a lista de indicadores do gráfico.
const LEGENDA = [
  ['    html += "</div>";\n    for (const sym of this.cfg.compare) {',
   '    html += `<button data-act="legtoggle" title="${this.cfg.legendaRecolhida ? "Mostrar indicadores" : "Recolher indicadores"}" style="pointer-events:auto;margin-left:8px;padding:0 6px;border:1px solid rgba(128,128,128,.4);border-radius:4px;background:rgba(128,128,128,.12);color:inherit;cursor:pointer;font-size:11px;line-height:16px">${this.cfg.legendaRecolhida ? "&#9660; " + this.cfg.indicators.length : "&#9650;"}</button>`; // gex-sync\n    html += "</div>";\n    for (const sym of this.cfg.compare) {'],
  ['    for (const ind of this.cfg.indicators) {\n      const def = BY_ID[ind.id];\n      if (!def) continue;\n      const res = this.indResults[ind.uid] || {};',
   '    for (const ind of this.cfg.legendaRecolhida ? [] : this.cfg.indicators) { // gex-sync\n      const def = BY_ID[ind.id];\n      if (!def) continue;\n      const res = this.indResults[ind.uid] || {};'],
  ['    for (const note of this.notes || [])', '    for (const note of this.cfg.legendaRecolhida ? [] : this.notes || []) // gex-sync'],
  ['      if (act === "symbol") return this.app.openSymbolSearch();',
   '      if (act === "symbol") return this.app.openSymbolSearch();\n      if (act === "legtoggle") { this.cfg.legendaRecolhida = !this.cfg.legendaRecolhida; this.app.persist(); return this.updateLegend(); } // gex-sync'],
];
function aplicarLegenda(b) {
  if (b.includes('data-act="legtoggle"')) return b;
  for (const [ancora, novo] of LEGENDA) { if (!b.includes(ancora)) return null; b = b.replace(ancora, novo); }
  return b;
}

// Botao "Resetar" no canto do grafico: volta para o ultimo candle (no replay, o ultimo desenhado) e zoom normal
const RESET_ANCORA = '    this.chart.subscribeCrosshairMove((p) => this.onCrosshair(p));\n';
const RESET = `    { // gex-sync reset
      // escala de preco mais aberta: os candles usam mais altura (margem de 5% em cima e 10% embaixo)
      try { this.chart.priceScale("right").applyOptions({ scaleMargins: { top: 0.05, bottom: 0.1 } }); } catch { /* ok */ }
      const bt = document.createElement("button");
      bt.textContent = "\u21BB Resetar"; bt.title = "Voltar para o ultimo candle e zoom normal";
      bt.style.cssText = "position:absolute;right:78px;bottom:36px;z-index:6;padding:3px 9px;border:1px solid rgba(128,128,128,.45);border-radius:5px;background:rgba(30,34,45,.85);color:#d1d4dc;font-size:11px;cursor:pointer";
      bt.addEventListener("mousedown", (e) => e.stopPropagation(), true);
      bt.addEventListener("click", (e) => {
        e.stopPropagation();
        const ts = this.chart.timeScale(), n = (this.shown || []).length;
        // mesmo enquadramento de quando o grafico abre: os ultimos 60 candles
        if (n) ts.setVisibleLogicalRange({ from: Math.max(0, n - 60), to: n + 8 }); else ts.scrollToRealTime();
        try { this.chart.priceScale("right").applyOptions({ autoScale: true }); } catch { /* ok */ }
      });
      const casa = this.chartEl.parentElement || this.chartEl;
      if (getComputedStyle(casa).position === "static") casa.style.position = "relative";
      casa.appendChild(bt);
      // barra de configuracao do desenho selecionado: cor, preenchimento, opacidade, espessura, bloquear, excluir
      const cfg = document.createElement("div");
      cfg.style.cssText = "position:absolute;left:50%;top:6px;transform:translateX(-50%);z-index:7;display:none;align-items:center;gap:8px;padding:4px 10px;border:1px solid rgba(128,128,128,.45);border-radius:8px;background:rgba(30,34,45,.95);color:#d1d4dc;font-size:11px;white-space:nowrap;box-shadow:0 4px 14px rgba(0,0,0,.4)";
      cfg.innerHTML = '<label title="Cor da linha">Cor <input data-k="color" type="color" style="width:26px;height:20px;border:0;padding:0;background:none;vertical-align:middle"></label>' +
        '<label data-so="fill" title="Cor do interior">Preench. <input data-k="fill" type="color" style="width:26px;height:20px;border:0;padding:0;background:none;vertical-align:middle"></label>' +
        '<label data-so="fill" title="Opacidade do interior">Interior <input data-k="fillOpacity" type="range" min="0" max="100" style="width:60px;vertical-align:middle"></label>' +
        '<label title="Opacidade do desenho">Opac. <input data-k="opacity" type="range" min="10" max="100" style="width:60px;vertical-align:middle"></label>' +
        '<label title="Espessura da borda">Esp. <select data-k="lineWidth" style="background:#131722;color:inherit;border:1px solid rgba(128,128,128,.4);border-radius:4px;font-size:11px"><option value="1">1</option><option value="1.5">1,5</option><option value="2">2</option><option value="3">3</option><option value="4">4</option><option value="5">5</option></select></label>' +
        '<button data-a="trava" type="button" style="font-size:11px;padding:1px 7px;border:1px solid rgba(128,128,128,.45);border-radius:5px;background:transparent;color:inherit;cursor:pointer">🔓 Bloquear</button>' +
        '<button data-a="excluir" type="button" style="font-size:11px;padding:1px 7px;border:1px solid rgba(239,68,68,.6);border-radius:5px;background:transparent;color:#ef4444;cursor:pointer">🗑 Excluir</button>';
      ["mousedown", "dblclick", "wheel"].forEach((ev) => cfg.addEventListener(ev, (e) => e.stopPropagation()));
      casa.appendChild(cfg);
      const hex = (c, pad) => { if (/^#[0-9a-f]{6}$/i.test(c || "")) return c; const m = /rgba?\\((\\d+),\\s*(\\d+),\\s*(\\d+)/.exec(c || ""); return m ? "#" + [m[1], m[2], m[3]].map((x) => (+x).toString(16).padStart(2, "0")).join("") : pad; };
      const salvar = () => { this.drawings.update(); this.app.saveDrawings(this.cfg.symbol, this.drawings.items); };
      let mostrado = null;
      const sincronizar = () => {
        const it = this.app.tool === "cursor" ? this.drawings.selected : null;
        cfg.style.display = it ? "flex" : "none";
        if (!it || it === mostrado) return;
        mostrado = it;
        const temFill = it.type === "rect" || it.type === "ellipse";
        cfg.querySelectorAll('[data-so="fill"]').forEach((el) => { el.style.display = temFill ? "" : "none"; });
        cfg.querySelector('[data-k="color"]').value = hex(it.color, "#2962ff");
        cfg.querySelector('[data-k="fill"]').value = hex(it.fill || it.color, "#2962ff");
        cfg.querySelector('[data-k="fillOpacity"]').value = Math.round((it.fillOpacity ?? 0.12) * 100);
        cfg.querySelector('[data-k="opacity"]').value = Math.round((it.opacity ?? 1) * 100);
        cfg.querySelector('[data-k="lineWidth"]').value = String(it.lineWidth || 1.5);
        cfg.querySelector('[data-a="trava"]').textContent = it.locked ? "🔒 Bloqueado" : "🔓 Bloquear";
      };
      cfg.addEventListener("input", (e) => {
        const it = this.drawings.selected, k = e.target.dataset.k; if (!it || !k) return;
        if (k === "color" || k === "fill") it[k] = e.target.value;
        else if (k === "lineWidth") it.lineWidth = +e.target.value;
        else it[k] = +e.target.value / 100;
        salvar();
      });
      cfg.addEventListener("change", (e) => { if (e.target.dataset.k === "lineWidth") { this.drawings.selected.lineWidth = +e.target.value; salvar(); } });
      cfg.addEventListener("click", (e) => {
        const a = e.target.dataset.a, it = this.drawings.selected; if (!a || !it) return;
        if (a === "trava") { it.locked = !it.locked; mostrado = null; salvar(); sincronizar(); }
        if (a === "excluir") {
          if (it.locked && !confirm("Este desenho está bloqueado. Excluir mesmo assim?")) return;
          this.drawings.items = this.drawings.items.filter((x) => x !== it); this.drawings.selected = null; mostrado = null; salvar(); sincronizar();
        }
      });
      setInterval(sincronizar, 200);
    } // fim gex-sync reset
`;
function aplicarGrade(b) { // grade de niveis redondos junto da serie principal
  if (b.includes('// gex-sync grade')) return b;
  const ancora = '    this.main.attachPrimitive(this.drawings);\n';
  if (!b.includes(ancora)) return b;
  return b.replace(ancora, ancora + '    try { this.main.attachPrimitive(new GradeNiveis(this)); } catch { /* ok */ } // gex-sync grade\n');
}
// Estilo dos desenhos (espessura, preenchimento, opacidade, bloquear) e ferramenta de circulo/elipse: drawings.js
// Cada parte entra so se ainda nao estiver la, sem mexer nos trechos que o instalador do perfil procura.
function aplicarEstilo(c) {
  const passo = (marca, ancora, novoTexto) => { if (c.includes(marca)) return true; if (!c.includes(ancora)) return false; c = c.replace(ancora, novoTexto); return true; };
  const ok = [
    passo('id: "ellipse"', '  {\n    id: "fib",', '  { id: "ellipse", label: "Círculo / elipse", points: 2, icon: \'<ellipse cx="12" cy="12" rx="8" ry="6"/>\' }, // gex-sync estilo\n  {\n    id: "fib",'),
    passo('ctx.globalAlpha = d.opacity ?? 1; this.drawOne', 'this.drawOne(ctx, size, d, d === this.selected || d === this.temp);', 'ctx.save(); ctx.globalAlpha = d.opacity ?? 1; this.drawOne(ctx, size, d, d === this.selected || d === this.temp); ctx.restore(); // gex-sync estilo'),
    passo('const alfa0 = ctx.globalAlpha;', 'ctx.lineWidth = active ? 2 : 1.5;', 'ctx.lineWidth = (d.lineWidth || 1.5) + (active ? 0.5 : 0); const alfa0 = ctx.globalAlpha; // gex-sync estilo'),
    passo('// gex-sync estilo: cor e opacidade do interior', `      case "rect": {
        ctx.globalAlpha = 0.12;
        ctx.fillRect(a.x, a.y, b.x - a.x, b.y - a.y);
        ctx.globalAlpha = 1;
        ctx.strokeRect(a.x, a.y, b.x - a.x, b.y - a.y);
        break;`, `      case "rect": {
        // gex-sync estilo: cor e opacidade do interior
        ctx.globalAlpha = alfa0 * (d.fillOpacity ?? 0.12); ctx.fillStyle = d.fill || color;
        ctx.fillRect(a.x, a.y, b.x - a.x, b.y - a.y);
        ctx.globalAlpha = alfa0; ctx.fillStyle = color;
        ctx.strokeRect(a.x, a.y, b.x - a.x, b.y - a.y);
        break;
      }
      case "ellipse": { // gex-sync estilo: circulo / elipse no retangulo entre os dois pontos
        ctx.beginPath();
        ctx.ellipse((a.x + b.x) / 2, (a.y + b.y) / 2, Math.max(1, Math.abs(b.x - a.x) / 2), Math.max(1, Math.abs(b.y - a.y) / 2), 0, 0, Math.PI * 2);
        ctx.globalAlpha = alfa0 * (d.fillOpacity ?? 0.12); ctx.fillStyle = d.fill || color; ctx.fill();
        ctx.globalAlpha = alfa0; ctx.fillStyle = color; ctx.stroke();
        break;`),
    passo('d.type === "ellipse") { // gex-sync estilo hit', '      else if (d.type === "long" || d.type === "short") { // gex-sync posicao hit', `      else if (d.type === "ellipse") { // gex-sync estilo hit
        dist = x >= Math.min(a.x, b.x) - 4 && x <= Math.max(a.x, b.x) + 4 && y >= Math.min(a.y, b.y) - 4 && y <= Math.max(a.y, b.y) + 4 ? 3 : Infinity;
      }
      else if (d.type === "long" || d.type === "short") { // gex-sync posicao hit`),
    passo('// gex-sync hit preciso', `      else if (d.type === "ellipse") { // gex-sync estilo hit
        dist = x >= Math.min(a.x, b.x) - 4 && x <= Math.max(a.x, b.x) + 4 && y >= Math.min(a.y, b.y) - 4 && y <= Math.max(a.y, b.y) + 4 ? 3 : Infinity;
      }
`, `      else if (d.type === "ellipse") { // gex-sync hit preciso: so na borda ou no interior do circulo
        const rx = Math.max(1, Math.abs(b.x - a.x) / 2), ry = Math.max(1, Math.abs(b.y - a.y) / 2), cx = (a.x + b.x) / 2, cy = (a.y + b.y) / 2;
        const k = Math.hypot((x - cx) / rx, (y - cy) / ry);
        dist = k <= 1 ? 3 : Math.abs(k - 1) * Math.min(rx, ry);
      }
      else if (d.type === "rect") { // gex-sync hit preciso: so na borda ou no interior do retangulo
        const x1 = Math.min(a.x, b.x), x2 = Math.max(a.x, b.x), y1 = Math.min(a.y, b.y), y2 = Math.max(a.y, b.y);
        const fx = Math.max(x1 - x, 0, x - x2), fy = Math.max(y1 - y, 0, y - y2);
        dist = fx || fy ? Math.hypot(fx, fy) : 3;
      }
`),
  ];
  if (ok.some((x) => !x)) return null;
  return c.split('ctx.globalAlpha = 1;').join('ctx.globalAlpha = alfa0;');
}
function aplicarEstiloApp(t) { // salvar os campos novos junto com o desenho
  if (t.includes('// gex-sync estilo')) return t;
  const a = '({ id, type, points, text, color, rr, alvo }) => ({', b = '        alvo, // gex-sync posicao\n';
  if (!t.includes(a) || !t.includes(b)) return t;
  return t.replace(a, '({ id, type, points, text, color, rr, alvo, lineWidth, fill, fillOpacity, opacity, locked }) => ({')
    .replace(b, b + '        lineWidth, fill, fillOpacity, opacity, locked, // gex-sync estilo\n');
}
function aplicarReset(b) {
  // desenho bloqueado: seleciona, mas nao move nem sai com a tecla Delete
  if (!b.includes('// gex-sync trava')) {
    b = b.replace('    d.selected = item;\n    d.update();\n    const orig = item.points.map((p) => ({ ...p }));', '    d.selected = item;\n    d.update();\n    if (item.locked) return; // gex-sync trava\n    const orig = item.points.map((p) => ({ ...p }));');
    b = b.replace('    if (!d.selected) return false;\n    d.items = d.items.filter', '    if (!d.selected || d.selected.locked) return false; // gex-sync trava\n    d.items = d.items.filter');
  }
  // desenho bloqueado: o clique seleciona mas deixa o grafico arrastar (antes o desenho segurava o mouse)
  b = b.replace('    if (item.locked) return; // gex-sync trava\n', '');
  if (!b.includes('// gex-sync trava2')) b = b.replace('    if (!item) return;\n    e.stopPropagation(); // keeps the chart from panning while the drawing moves', '    if (!item) return;\n    if (item.locked) { d.selected = item; d.update(); return; } // gex-sync trava2\n    e.stopPropagation(); // keeps the chart from panning while the drawing moves');
  // legenda: botoes (configurar, ocultar, remover) logo depois do nome; os parametros vem depois e cortados
  b = b.replace('<span class="name">${esc(short)} ${esc(params)}</span><span class="vals">${vals}</span><span class="acts"><button data-act="settings" title="Settings">${ICON.gear}</button><button data-act="hide" title="Show/hide">${ICON.eye}</button><button data-act="remove" title="Remove">${ICON.x}</button></span></div>', '<span class="name">${esc(short)}</span><span class="acts"><button data-act="settings" title="Settings">${ICON.gear}</button><button data-act="hide" title="Show/hide">${ICON.eye}</button><button data-act="remove" title="Remove">${ICON.x}</button></span><span class="muted" title="${esc(params)}" style="display:inline-block;max-width:220px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;vertical-align:bottom;opacity:.7">${esc(params)}</span> <span class="vals">${vals}</span></div><!-- gex-sync legenda -->');
  // clique na escala de preco (a direita da area do grafico) e so da escala: nao seleciona nem arrasta desenho
  b = b.replace('    if (y0 > this.chart.panes()[0].getHeight()) return;\n    const d = this.drawings;', '    if (y0 > this.chart.panes()[0].getHeight()) return;\n    if (x0 < 0 || x0 > this.chart.timeScale().width()) return; // gex-sync escala\n    const d = this.drawings;');
  b = b.replace('      if (!p.point) return;\n      this.drawings.selected = this.drawings.hitTest(p.point.x, p.point.y);', '      if (!p.point) return;\n      if (p.point.x > this.chart.timeScale().width()) return; // gex-sync escala\n      this.drawings.selected = this.drawings.hitTest(p.point.x, p.point.y);');
  // ao abrir: 60 candles na tela (eram 160, ficava espremido)
  b = b.replace('from: Math.max(0, this.shown.length - 160),', 'from: Math.max(0, this.shown.length - 60), // gex-sync zoom inicial');
  b = b.replace('from: Math.max(0, this.shown.length - 100), // gex-sync zoom inicial', 'from: Math.max(0, this.shown.length - 60), // gex-sync zoom inicial');
  b = b.replace(/    \{ \/\/ gex-sync reset[\s\S]*?\} \/\/ fim gex-sync reset\n/g, ''); // troca pela versao atual
  b = b.replace(/    \{ \/\/ gex-sync reset[\s\S]*?casa\.appendChild\(bt\);\n    \}\n/g, ''); // versao antiga (sem a barra de configuracao)
  if (!b.includes(RESET_ANCORA)) return null;
  return b.replace(RESET_ANCORA, RESET + RESET_ANCORA);
}

// Ferramenta de posição comprada / vendida: entrada, stop e alvo ajustáveis separadamente, R:R livre (padrão 3:1).
const CASO_POSICAO = `      case "long":
      case "short": { // gex-sync posicao
        const dir = d.type === "long" ? 1 : -1;
        const entrada = a.price, stop = b.price, risco = Math.abs(entrada - stop) || entrada * 0.001;
        const alvo = d.alvo ?? alvoDe(d);
        const G = this.posGeo(d);
        if (!G) break;
        const { x1, w, ye, ys, yt } = G;
        ctx.fillStyle = COLORS.up + "0.2)";
        ctx.fillRect(x1, Math.min(ye, yt), w, Math.abs(yt - ye));
        ctx.fillStyle = COLORS.down + "0.2)";
        ctx.fillRect(x1, Math.min(ye, ys), w, Math.abs(ys - ye));
        ctx.lineWidth = active ? 2 : 1;
        ctx.strokeStyle = COLORS.up + "0.95)"; line(x1, yt, x1 + w, yt);
        ctx.strokeStyle = COLORS.down + "0.95)"; line(x1, ys, x1 + w, ys);
        ctx.strokeStyle = "#b2b5be"; line(x1, ye, x1 + w, ye);
        const rr = Math.abs(alvo - entrada) / risco;
        const ganho = (alvo - entrada) * dir, perda = (stop - entrada) * dir;
        const pts = (v) => (v >= 0 ? "+" : "-") + price(Math.abs(v));
        const pct = (v) => (v >= 0 ? "+" : "") + ((v / entrada) * 100).toFixed(2).replace(".", ",") + "%";
        ctx.font = "bold 11px -apple-system, Segoe UI, Roboto, sans-serif";
        // etiquetas à direita da caixa, para não cobrir as alças
        const tAlvo = "Alvo " + price(alvo) + "   " + pts(ganho) + " pts (" + pct(ganho) + ")";
        const tStop = "Stop " + price(stop) + "   " + pts(perda) + " pts (" + pct(perda) + ")";
        const tEnt = (dir > 0 ? "Compra " : "Venda ") + price(entrada) + "   R:R " + rr.toFixed(1).replace(".", ",") + " : 1";
        const larg = Math.max(...[tAlvo, tStop, tEnt].map((t) => ctx.measureText(t).width)) + 14;
        const cabe = x1 + w + 8 + larg <= size.width; // não cabe à direita: vai para a esquerda da caixa
        const xl = cabe ? x1 + w + 8 : x1 - 8, al = cabe ? "left" : "right";
        const sep = (y1, y2) => (Math.abs(y1 - y2) < 20 ? (y1 < y2 ? -10 : 10) : 0);
        label(tAlvo, xl, yt + sep(yt, ye), al, COLORS.up + "0.95)");
        label(tStop, xl, ys + sep(ys, ye), al, COLORS.down + "0.95)");
        label(tEnt, xl, ye, al, "rgba(55,60,72,0.95)");
        if (active) { ctx.font = "10px -apple-system, Segoe UI, Roboto, sans-serif"; ctx.fillStyle = "#b2b5be"; ctx.textAlign = al; ctx.fillText("duplo clique = digitar o R:R", xl, ys + (ys > ye ? 24 : -24)); }
        ctx.font = "11px -apple-system, Segoe UI, Roboto, sans-serif";
        break;
      }
`;
const GEO_POSICAO = `  // >>> gex-sync posicao geo
  posGeo(d) {
    const [e, s] = d.points;
    const xa = this.x(e.time), xb = this.x(s.time);
    const ye = this.y(e.price), ys = this.y(s.price), yt = this.y(d.alvo ?? alvoDe(d));
    if ([xa, xb, ye, ys, yt].some((v) => v == null)) return null;
    const x1 = Math.min(xa, xb), w = Math.max(Math.abs(xb - xa), 60);
    return { x1, w, ye, ys, yt, top: Math.min(ye, ys, yt), bottom: Math.max(ye, ys, yt) };
  }
  // alças: 0 entrada (esquerda), 1 stop, 2 alvo, 3 largura (direita)
  posHandles(d) {
    const G = this.posGeo(d);
    if (!G) return [];
    return [{ x: G.x1, y: G.ye }, { x: G.x1 + G.w / 2, y: G.ys }, { x: G.x1 + G.w / 2, y: G.yt }, { x: G.x1 + G.w, y: G.ye }];
  }
  // <<< gex-sync posicao geo
`;
const FUNCS_POSICAO = `
// >>> gex-sync posicao funcs
export function rrPadrao() {
  try { const v = parseFloat(localStorage.getItem("qt-rr")); return v > 0 ? v : 3; } catch { return 3; }
}
export function alvoDe(d) {
  const dir = d.type === "long" ? 1 : -1, e = d.points[0].price, s = d.points[1].price;
  const risco = Math.abs(e - s) || e * 0.001;
  return e + dir * risco * (d.rr || rrPadrao());
}
// duplo clique numa posição: digitar o R:R; o valor digitado vira o padrão das próximas
export function pedirRR(d) {
  const dir = d.type === "long" ? 1 : -1, e = d.points[0].price, s = d.points[1].price;
  const risco = Math.abs(e - s) || e * 0.001;
  const atual = Math.abs((d.alvo ?? alvoDe(d)) - e) / risco;
  const txt = prompt("Relacao risco:retorno (alvo em vezes o stop). Ex.: 3 = alvo 3x o stop", atual.toFixed(1).replace(".", ","));
  const v = parseFloat(String(txt || "").replace(",", "."));
  if (!(v > 0)) return false;
  d.alvo = e + dir * risco * v;
  try { localStorage.setItem("qt-rr", String(v)); } catch { /* sem armazenamento */ }
  return true;
}
// <<< gex-sync posicao funcs
`;
function aplicarPosicaoDesenhos(c) {
  const ini = c.indexOf('      case "long":\n      case "short": {'), fim = c.indexOf('      case "text": {');
  if (ini < 0 || fim < ini) return null;
  c = c.slice(0, ini) + CASO_POSICAO + c.slice(fim);
  c = c.replace(/  \/\/ >>> gex-sync posicao geo\n[\s\S]*?  \/\/ <<< gex-sync posicao geo\n/, '');
  const h = '  // Index of the drawing\'s point under (x, y), or -1, for resizing by its handles.\n';
  if (!c.includes(h)) return null;
  c = c.replace(h, GEO_POSICAO + h);
  c = c.replace(/    if \(d\.type === "long" \|\| d\.type === "short"\) \{ \/\/ gex-sync posicao handles\n[\s\S]*?    \}\n/, '');
  const ha = '  handleAt(d, x, y) {\n';
  if (!c.includes(ha)) return null;
  c = c.replace(ha, ha + '    if (d.type === "long" || d.type === "short") { // gex-sync posicao handles\n      return this.posHandles(d).findIndex((h) => Math.hypot(h.x - x, h.y - y) <= 8);\n    }\n');
  c = c.replace(/      else if \(d\.type === "long" \|\| d\.type === "short"\) \{ \/\/ gex-sync posicao hit\n[\s\S]*?      \}\n/, '');
  const hi = '      else if (["rect", "fib", "measure", "long", "short"';
  if (!c.includes(hi)) return null;
  c = c.replace(hi, '      else if (d.type === "long" || d.type === "short") { // gex-sync posicao hit\n        const G = this.posGeo(d);\n        dist = G && x >= G.x1 - 4 && x <= G.x1 + G.w + 4 && y >= G.top - 6 && y <= G.bottom + 6 ? 3 : Infinity;\n      }\n' + hi);
  const al = '      for (const p of pts) {\n        ctx.beginPath();\n        ctx.arc(p.x, p.y, 4, 0, Math.PI * 2);';
  const alNovo = '      for (const p of d.type === "long" || d.type === "short" ? this.posHandles(d) : pts) { // gex-sync posicao\n        ctx.beginPath();\n        ctx.arc(p.x, p.y, 5, 0, Math.PI * 2);';
  if (!c.includes(alNovo)) { if (!c.includes(al)) return null; c = c.replace(al, alNovo); }
  c = c.replace(/\n\/\/ >>> gex-sync posicao funcs\n[\s\S]*?\/\/ <<< gex-sync posicao funcs\n/, '');
  return c + FUNCS_POSICAO;
}
const POSICAO_CHART = [
  [/import \{ DrawingLayer, TOOL_BY_ID, constrain45, snapToOHLC( , alvoDe, pedirRR)? \} from "\.\/drawings\.js";/, 'import { DrawingLayer, TOOL_BY_ID, constrain45, snapToOHLC, alvoDe, pedirRR } from "./drawings.js";'],
  ['    const orig = item.points.map((p) => ({ ...p }));\n', '    const orig = item.points.map((p) => ({ ...p }));\n    if ((item.type === "long" || item.type === "short") && item.alvo == null) item.alvo = alvoDe(item); // gex-sync posicao\n    const origAlvo = item.alvo; // gex-sync posicao\n'],
  ['      if (handle >= 0) {\n        const pt = this.pointAt({ point: { x, y }, logical: ts.coordinateToLogical(x) });',
   '      if (handle >= 0 && (item.type === "long" || item.type === "short")) { // gex-sync posicao\n        const pt = this.pointAt({ point: { x, y }, logical: ts.coordinateToLogical(x) });\n        const tick = /^CSV:WIN/.test(this.cfg.symbol || "") ? 5 : /^CSV:WDO/.test(this.cfg.symbol || "") ? 0.5 : 0;\n        const pr = (v) => (tick ? Math.round(v / tick) * tick : v);\n        if (pt) {\n          if (handle === 0) item.points[0] = { ...item.points[0], time: pt.time, price: pr(pt.price) };\n          else if (handle === 1) item.points[1] = { ...item.points[1], price: pr(pt.price) };\n          else if (handle === 2) item.alvo = pr(pt.price);\n          else if (handle === 3) item.points[1] = { ...item.points[1], time: pt.time };\n        }\n      } else if (handle >= 0) {\n        const pt = this.pointAt({ point: { x, y }, logical: ts.coordinateToLogical(x) });'],
  ['          return time == null || price == null ? p : { ...p, time, price };\n        });\n',
   '          return time == null || price == null ? p : { ...p, time, price };\n        });\n        if (origAlvo != null) item.alvo = origAlvo + (item.points[0].price - orig[0].price); // gex-sync posicao\n'],
  ['      if (item.points.some((p, i) => p.time !== orig[i].time || p.price !== orig[i].price))',
   '      if (item.alvo !== origAlvo || item.points.some((p, i) => p.time !== orig[i].time || p.price !== orig[i].price)) // gex-sync posicao'],
  ['      d.items.push(item);\n      d.selected = item;',
   '      if ((item.type === "long" || item.type === "short") && item.alvo == null) item.alvo = alvoDe(item); // gex-sync posicao\n      d.items.push(item);\n      d.selected = item;'],
  ['    this.chartEl.addEventListener("mousedown", (e) => this.startDrag(e), true);\n',
   '    this.chartEl.addEventListener("mousedown", (e) => this.startDrag(e), true);\n    this.chartEl.addEventListener("dblclick", () => { const it = this.drawings.selected; if (it && (it.type === "long" || it.type === "short") && pedirRR(it)) { this.drawings.update(); this.app.saveDrawings(this.cfg.symbol, this.drawings.items); } }); // gex-sync posicao\n'],
];
function aplicarPosicaoChart(b) {
  if (b.includes('gex-sync posicao')) return b.replace(POSICAO_CHART[0][0], POSICAO_CHART[0][1]);
  for (const [ancora, novo] of POSICAO_CHART) {
    if (ancora instanceof RegExp) { if (!ancora.test(b)) return null; b = b.replace(ancora, novo); continue; }
    if (!b.includes(ancora)) return null;
    b = b.replace(ancora, novo);
  }
  return b;
}

// index.html: o semaforo (versao compacta do Radar, ?semaforo=1) em cima das abas do painel da direita
const RADAR_SEMAFORO = 'https://raw.githack.com/vovo301/nft-farm-adventure/344181509d53d22526d9e5b13f67e9c4c1d5048a/dashboard-radar/index.html?semaforo=1';
const SEMAFORO_HTML = `<!-- gex-sync semaforo --><div id="qtSemaforo" style="border-bottom:1px solid var(--border);position:relative">
          <button id="qtSemaforoBtn" type="button" title="Recolher / mostrar o semaforo" style="position:absolute;right:4px;top:2px;z-index:2;font-size:10px;padding:0 5px;background:transparent;color:inherit;border:1px solid rgba(128,128,128,.4);border-radius:4px;cursor:pointer" onclick="var f=document.getElementById('qtSemaforoFrame');var r=f.style.display==='none';f.style.display=r?'block':'none';this.textContent=r?'\u25B2':'\u25BC semaforo';try{localStorage.setItem('qtSemaforoRecolhido',r?'0':'1')}catch(e){}">\u25B2</button>
          <iframe id="qtSemaforoFrame" src="${RADAR_SEMAFORO}" onload="globalThis.QT_FLUXO_EM=0;this.style.background='transparent'" scrolling="no" style="width:100%;height:260px;border:0;display:block;background:transparent;overflow:hidden"></iframe>
          <script>try{if(localStorage.getItem('qtSemaforoRecolhido')==='1'){document.getElementById('qtSemaforoFrame').style.display='none';document.getElementById('qtSemaforoBtn').textContent='\u25BC semaforo';}}catch(e){}</script>
        </div><!-- /gex-sync semaforo -->
        `;
function aplicarSemaforo(h) {
  h = h.replace(/<!-- gex-sync semaforo -->[\s\S]*?<!-- \/gex-sync semaforo -->\s*/, '');
  const ancora = '<div class="tabs" id="sideTabs">';
  if (!h.includes(ancora)) return h; // outra versao do terminal: sem semaforo, sem quebrar nada
  return h.replace(ancora, SEMAFORO_HTML + ancora);
}

// app.js: salvar o alvo da posição junto com o desenho
const VIVO_APP = `    // >>> gex-sync vivo
    // redesenha sem perder o zoom: guarda a faixa de tempo (se nao estiver no fim) e a de preco (se ajustada a mao)
    const redesenhar = (p) => {
      const ts = p.chart.timeScale(), r = ts.getVisibleLogicalRange(), ps = p.chart.priceScale("right");
      let pr = null; try { if (ps.options().autoScale === false) pr = ps.getVisibleRange(); } catch { /* ok */ }
      const fim = r && r.to >= p.shown.length - 3;
      p.render(false);
      try {
        if (r && !fim && !p.replay) ts.setVisibleLogicalRange(r);
        if (pr) { ps.applyOptions({ autoScale: false }); ps.setVisibleRange(pr); }
      } catch { /* ok */ }
    };
    globalThis.QT_REDESENHAR = redesenhar;
    // o semaforo informa a altura do conteudo: o painel fica do tamanho exato, sem rolagem
    window.addEventListener("message", (ev) => {
      const d = ev.data, fr = document.getElementById("qtSemaforoFrame");
      if (d && d.tipo === "qt-semaforo" && d.altura > 60 && fr && fr.style.display !== "none") fr.style.height = Math.min(900, d.altura) + "px";
    });
    // o semaforo (iframe) usa as cores do terminal
    const temaSemaforo = () => {
      const fr = document.getElementById("qtSemaforoFrame"); if (!fr || !fr.contentWindow) return;
      const cs = getComputedStyle(document.documentElement);
      fr.contentWindow.postMessage({ tipo: "qt-tema", bg: (cs.getPropertyValue("--panel") || cs.getPropertyValue("--bg") || "#131722").trim(), texto: (cs.getPropertyValue("--text") || "#d1d4dc").trim() }, "*");
    };
    const protegerZoom = () => {
    const proto = this.panes[0] && Object.getPrototypeOf(this.panes[0]);
    if (proto && !proto.__qtZoom) {
      proto.__qtZoom = true;
      for (const nome of ["render", "renderIndicators"]) {
        const orig = proto[nome];
        proto[nome] = function (...a) {
          let ps = null, pr = null, tr = null, n0 = 0;
          try { ps = this.chart.priceScale("right"); if (ps.options().autoScale === false) pr = ps.getVisibleRange(); } catch { /* ok */ }
          if (nome === "render" && !a[0]) { try { tr = this.chart.timeScale().getVisibleLogicalRange(); n0 = (this.shown || []).length; } catch { /* ok */ } }
          const out = orig.apply(this, a);
          if (pr && !a[0]) { try { ps.applyOptions({ autoScale: false }); ps.setVisibleRange(pr); } catch { /* ok */ } }
          // mesma largura de zoom (o terminal forcava no minimo 20 velas e o footprint sumia); no fim, anda junto
          if (tr && n0) {
            try {
              const n1 = (this.shown || []).length, fim = tr.to >= n0 - 3, d = fim ? n1 - n0 : 0;
              this.chart.timeScale().setVisibleLogicalRange({ from: tr.from + d, to: tr.to + d });
            } catch { /* ok */ }
          }
          return out;
        };
      }
    }
    };
    // velas de 1 min ao vivo -> tempo do grafico (2m, 5m, 15m, 1h, 4h...): a vela atual anda em qualquer tempo grafico
    const QT_SEG = (tf) => { const m = /^([0-9]+)(m|h)$/.exec(tf || ""); return m ? +m[1] * (m[2] === "h" ? 3600 : 60) : 0; };
    const juntarVivo = (p, vs) => {
      if (!vs || !vs.length || p.replay) return;
      if (p.cfg.tf === "1m" || p.cfg.tf === "30s") { p.merge(vs); return; }
      const seg = QT_SEG(p.cfg.tf); if (!seg || seg > 4 * 3600 || !p.bars || !p.bars.length) return;
      const grupos = new Map();
      for (const v of vs) {
        const t = v.time - (v.time % seg), g = grupos.get(t);
        if (!g) grupos.set(t, { time: t, open: v.open, high: v.high, low: v.low, close: v.close, volume: v.volume || 0, inicio: v.time === t });
        else { g.high = Math.max(g.high, v.high); g.low = Math.min(g.low, v.low); g.close = v.close; g.volume += v.volume || 0; }
      }
      const ult = p.bars[p.bars.length - 1], novas = [];
      for (const g of [...grupos.values()].sort((a, b) => a.time - b.time)) {
        if (g.time < ult.time) continue;
        if (g.time === ult.time && !g.inicio) { // a janela de 1 min nao pega o comeco da vela: junta com a que o grafico ja tem
          novas.push({ time: g.time, open: ult.open, high: Math.max(ult.high, g.high), low: Math.min(ult.low, g.low), close: g.close, volume: Math.max(ult.volume || 0, g.volume) });
        } else novas.push({ time: g.time, open: g.open, high: g.high, low: g.low, close: g.close, volume: g.volume });
      }
      if (novas.length) p.merge(novas);
    };
    const vivo = async () => { // dados ao vivo do MT5 (mt5-sync): redesenha o WIN e o WDO quando mudam
      protegerZoom();
      temaSemaforo();
      // fluxo Estrangeiros x Bancos (win-sync) para o semaforo do painel da direita, a cada minuto
      if (Date.now() - (globalThis.QT_FLUXO_EM || 0) > 20000) {
        globalThis.QT_FLUXO_EM = Date.now();
        try {
          const rf = await fetch("/custom/fluxo-players.json?t=" + Date.now(), { cache: "no-store" });
          const fr = document.getElementById("qtSemaforoFrame");
          if (fr && fr.contentWindow) {
            if (rf.ok) fr.contentWindow.postMessage({ tipo: "qt-fluxo", dados: await rf.json() }, "*");
            else fr.contentWindow.postMessage({ tipo: "qt-fluxo", erro: "o terminal ainda nao tem o arquivo de fluxo (HTTP " + rf.status + ")" }, "*");
          }
        } catch (e) { const fr = document.getElementById("qtSemaforoFrame"); if (fr && fr.contentWindow) fr.contentWindow.postMessage({ tipo: "qt-fluxo", erro: "erro ao ler o fluxo: " + e.message }, "*"); }
      }
      try {
        const r = await fetch("/custom/qt-vivo.json?t=" + Date.now(), { cache: "no-store" });
        if (r.ok) {
          const j = await r.json();
          if (j && j.versao !== globalThis.QT_VIVO?.versao) {
            globalThis.QT_VIVO = j;
            { // preco ao vivo (Profit) para o semaforo: a B3 da internet tem ~15 min de atraso
              const fr = document.getElementById("qtSemaforoFrame"), ult = (k) => { const v = j.velas && j.velas[k]; return v && v.length ? v[v.length - 1].close : null; };
              if (fr && fr.contentWindow && j.fonte === "ao-vivo") {
                // outras linhas da planilha do Profit (DI1F29, INDZ26...): a cada 2 s pelo proprio servidor
                if (Date.now() - (globalThis.QT_EXTRAS_EM || 0) > 2000) {
                  globalThis.QT_EXTRAS_EM = Date.now();
                  fetch("/qt-radar?t=" + Date.now(), { cache: "no-store" }).then((r) => (r.ok ? r.json() : null)).then((d) => { globalThis.QT_EXTRAS = d && d.profit; globalThis.QT_DIA = d && d.dia; globalThis.QT_EXT = d && d.exterior; }).catch(() => {});
                }
                fr.contentWindow.postMessage({ tipo: "qt-preco", em: j.versao, WIN: ult("WIN"), WDO: ult("WDO"), extras: globalThis.QT_EXTRAS || null, dia: globalThis.QT_DIA || null, exterior: globalThis.QT_EXT || null }, "*");
              }
            }
            const agora = Date.now(), cheio = agora - (globalThis.QT_VIVO_REDESENHO || 0) > 2000;
            if (cheio) globalThis.QT_VIVO_REDESENHO = agora;
            for (const p of this.panes) {
              const m = /^CSV:(WIN|WDO|BIT|ES|NQ|MNQ|MYM|QQQ|MCL|MGC)(?![A-Z])/.exec(p.cfg.symbol || ""); if (!m) continue;
              // candle atual ao vivo (grafico de 1 minuto): anda como na corretora
              const vs = p.cfg.tf === "30s" ? j.velas30 && j.velas30[m[1]] : j.velas && j.velas[m[1]];
              if (vs && vs.length && (p.cfg.tf === "30s" || QT_SEG(p.cfg.tf)) && !p.replay) { try { juntarVivo(p, vs); } catch { /* ok */ } }
              if (cheio) redesenhar(p); // footprint, bolhas e indicadores: a cada 2 s
            }
          }
        }
      } catch { /* sem dados ao vivo */ }
      // ES, NQ, MYM e QQQ (EUA): ultimas velas de 1 min do us-sync (custom/qt-vivo-us.json), a cada 1 s (tempo real do BlackArrow pelo profit-ponte, ou Yahoo com atraso)
      const frUs = document.getElementById("qtSemaforoFrame"), semUs = frUs && frUs.contentWindow && frUs.style.display !== "none";
      if (Date.now() - (globalThis.QT_US_EM || 0) > 1000 && (semUs || this.panes.some((p) => /^CSV:(ES|NQ|MNQ|MYM|QQQ|MCL|MGC)(?![A-Z])/.test(p.cfg.symbol || "") || /(^|[^A-Z])(ES|NQ|MYM|YM|MES|MNQ|QQQ)([^A-Z]|$)/.test((p.cfg.symbol || "").toUpperCase())))) {
        globalThis.QT_US_EM = Date.now();
        try {
          const ru = await fetch("/custom/qt-vivo-us.json?t=" + Date.now(), { cache: "no-store" });
          const ju = ru.ok ? await ru.json() : null;
          // termometro (semaforo): preco ao vivo do ES, NQ, MYM e QQQ
          if (ju && ju.contrato && semUs && Date.now() - ju.versao < 120000) {
            const eua = {};
            for (const [k, vs] of Object.entries(ju.velas || {})) if (vs && vs.length) eua[k] = { preco: vs[vs.length - 1].close, anterior: (ju.anterior || {})[k] || null, closes: vs.slice(-30).map((v) => v.close), em: (ju.atualizado || {})[k] || ju.versao, tempoReal: !!(ju.tempoReal || {})[k], estimado: (ju.estimado || {})[k] || null };
            try { frUs.contentWindow.postMessage({ tipo: "qt-eua", dados: eua, em: ju.versao }, "*"); } catch { /* ok */ }
          }
          // aviso no canto do grafico: o ES/NQ/MYM/QQQ esta em tempo real (BlackArrow) ou atrasado, e por que
          try {
            const usPanes = this.panes.map((p) => /^CSV:(ES|NQ|MNQ|MYM|QQQ|MCL|MGC)(?![A-Z])/.exec(p.cfg.symbol || "")).filter(Boolean).map((m) => m[1]);
            let av = document.getElementById("qtUsStatus");
            if (!av) { av = document.createElement("div"); av.id = "qtUsStatus"; av.style.cssText = "position:fixed;left:56px;bottom:46px;z-index:50;max-width:560px;font:12px/1.35 sans-serif;padding:5px 9px;border-radius:6px;background:rgba(15,23,42,.92);border:1px solid #334155;color:#e2e8f0;pointer-events:none"; document.body.appendChild(av); }
            const outroSym = this.panes.map((p) => p.cfg.symbol || "").find((x) => !/^CSV:/.test(x) && /(^|[^A-Z])(ES|NQ|MYM|YM|MES|MNQ|QQQ)([^A-Z]|$)/.test(x.toUpperCase()));
            if (!usPanes.length && outroSym) { av.style.display = "block"; av.innerHTML = "<b style='color:#fbbf24'>" + outroSym + ": este grafico vem da internet, com atraso.</b> Para o tempo real do BlackArrow abra <b>CSV:ES</b>, <b>CSV:NQ</b>, <b>CSV:MYM</b> ou <b>CSV:QQQ</b>."; }
            else if (!usPanes.length) av.style.display = "none";
            else {
              av.style.display = "block";
              const idade = ju ? Math.round((Date.now() - ju.versao) / 1000) : null, D = (ju && ju.diag) || {}, cot = D.cotEm ? Math.round((Date.now() - D.cotEm) / 1000) : null;
              const linhas = [...new Set(usPanes)].map((A) => {
                if (ju && !ju.contrato) return "<b style='color:#f87171'>" + A + ": PRECO ERRADO</b> - um leitor antigo (us-sync) ainda esta rodando no vencimento errado. Clique em Atualizar extras e reinicie o terminal; se continuar, reinicie o computador.";
                if (!ju || idade > 60) return "<b style='color:#f87171'>" + A + ": ATRASADO</b> - o leitor ao vivo (us-sync) esta parado" + (idade ? " ha " + idade + " s" : "") + ". Ligue Dados > Tempo real e reinicie o programa.";
                const ctr = ju.contrato && ju.contrato[A] ? " [" + String(ju.contrato[A]).split(".")[0] + "]" : "";
                const c0 = ju.primeiro && ju.primeiro[A], cA = ju.contrato && ju.contrato[A];
                if (ju.tempoReal && ju.tempoReal[A] && c0 && cA && c0 !== cA) return "<b style='color:#f87171'>" + A + ": VENCIMENTO ERRADO NA PLANILHA</b> - a linha " + ju.tempoReal[A] + " do Excel esta no vencimento " + String(cA).split(".")[0] + ", mas o atual e " + String(c0).split(".")[0] + ". Na planilha troque " + ju.tempoReal[A] + " por " + String(c0).split(".")[0].replace(/([A-Z])[0-9]([0-9])$/, "$1$2") + " (igual ao grafico do BlackArrow).";
                if (ju.tempoReal && ju.tempoReal[A]) return "<b style='color:#34d399'>" + A + ": TEMPO REAL</b> do BlackArrow (" + ju.tempoReal[A] + ")";
                const est = ju.estimado && ju.estimado[A] ? "<b style='color:#38bdf8'>" + A + ctr + ": AO VIVO ESTIMADO pelo " + ju.estimado[A] + "</b> (ultimos minutos = " + ju.estimado[A] + " x razao; preco exato so com o BlackArrow) - " : "";
                const atr = est || "<b style='color:#fbbf24'>" + A + ctr + ": ATRASADO ~10 min (Yahoo)</b> - ";
                if (cot === null) return atr + "a ponte do Excel nao esta gravando precos (data/profit/cotacoes.json nao existe). Ligue Dados > Tempo real e deixe o Excel com a planilha do BlackArrow aberta.";
                if (cot > 10) return atr + "a planilha parou de mandar precos ha " + cot + " s (o Excel fechou ou o RTD do BlackArrow parou).";
                const naA = (D.na || []).find((n) => new RegExp("^(@|CME[:._-]?)?(M?" + (A === "MYM" ? "MYM|YM" : A === "QQQ" ? "QQQ" : A) + ")").test(n));
                if (naA) return atr + "o Excel mostra #N/A na linha " + naA + ": o BlackArrow nao esta mandando dados para a planilha (formula: " + String(D.formula || "?").replace(/</g, "&lt;") + ").";
                if (!(D.achados && D.achados[A])) return atr + "a planilha esta mandando, mas nao achei a linha do " + A + ". Linhas lidas: " + ((D.nomes || []).join(", ") || "nenhuma");
                return atr + "a linha " + D.achados[A] + " esta com o preco parado (mercado fechado ou RTD sem atualizar).";
              });
              av.innerHTML = linhas.join("<br>");
            }
          } catch { /* ok */ }
          if (ju && ju.contrato && ju.versao !== globalThis.QT_VIVO_US?.versao && Date.now() - ju.versao < 60000) {
            globalThis.QT_VIVO_US = ju;
            for (const p of this.panes) {
              const m = /^CSV:(ES|NQ|MNQ|MYM|QQQ|MCL|MGC)(?![A-Z])/.exec(p.cfg.symbol || ""); if (!m || p.replay) continue;
              const vs = ju.velas && ju.velas[m[1]];
              // com os negocios do BlackArrow (profit-ponte -> qt-vivo.json) a vela atual vem de la (com volume): aqui so o resto
              const V = globalThis.QT_VIVO, temNeg = V && V.fonte === "ao-vivo" && Date.now() - V.versao < 15000 && V.velas && V.velas[m[1]] && V.velas[m[1]].length;
              if (vs && vs.length && QT_SEG(p.cfg.tf)) { try { juntarVivo(p, temNeg ? vs.filter((x) => x.time < V.velas[m[1]][0].time) : vs); } catch { /* ok */ } }
              redesenhar(p);
            }
          }
        } catch { /* sem ES/NQ ao vivo */ }
      }
      // dias antigos pedidos pelos indicadores (replay): custom/fp/<ATIVO>-<dia>.json
      const ped = globalThis.QT_FP_PEDIR;
      if (ped && ped.size) {
        const F = globalThis.QT_FP || (globalThis.QT_FP = { versao: 0, ativos: {}, falhou: {} });
        if (!F.indice || Date.now() - F.indiceEm > 60000) { // dias que existem em custom/fp
          try { const ri = await fetch("/custom/fp/index.json", { cache: "no-store" }); F.indice = ri.ok ? await ri.json() : {}; } catch { F.indice = {}; }
          F.indiceEm = Date.now();
        }
        let novo = false;
        for (const k of [...ped]) {
          ped.delete(k); if (F.falhou[k]) continue;
          const [nome, dia] = k.split("|");
          if (!(F.indice[nome] || []).includes(dia)) continue;
          try {
            const r = await fetch("/custom/fp/" + nome + "-" + dia + ".json", { cache: "no-store" });
            if (!r.ok) { F.falhou[k] = 1; continue; }
            (F.ativos[nome] ||= {})[dia] = await r.json(); novo = true;
          } catch { F.falhou[k] = 1; }
        }
        if (novo) { F.versao++; for (const p of this.panes) if (/^CSV:(WIN|WDO|BIT|ES|NQ|MNQ|MYM|QQQ|MCL|MGC)(?![A-Z])/.test(p.cfg.symbol || "")) redesenhar(p); }
      }
      const aoVivo = globalThis.QT_VIVO && globalThis.QT_VIVO.fonte === "ao-vivo" && Date.now() - globalThis.QT_VIVO.versao < 15000;
      setTimeout(vivo, (globalThis.QT_FP_PEDIR && globalThis.QT_FP_PEDIR.size) || aoVivo ? 400 : 1500);
    };
    vivo();
    // <<< gex-sync vivo
`;
const RADAR_SERVIDOR = `  // >>> gex-sync radar
  if ((req.url || "").startsWith("/qt-radar")) {
    const o = req.headers.origin || "", hostOk = /^(localhost|127\\.0\\.0\\.1)(:\\d+)?$/.test(req.headers.host || "");
    const okO = /^https:\\/\\/(raw\\.githack\\.com|vovo301\\.github\\.io|[a-z0-9-]+\\.vercel\\.app)$/.test(o);
    const h = { "Access-Control-Allow-Origin": okO ? o : "null", "Access-Control-Allow-Private-Network": "true", "Access-Control-Allow-Methods": "GET", "Access-Control-Allow-Headers": "*", Vary: "Origin" };
    if (!hostOk) return send(res, 403, "Forbidden");
    if (req.method === "OPTIONS") { res.writeHead(204, h); return res.end(); }
    if (req.method !== "GET") return send(res, 405, "GET only", h);
    const ler = (f) => { try { return JSON.parse(fs.readFileSync(path.join(CUSTOM, f), "utf8")); } catch { return null; } };
    const v = ler("qt-vivo.json"), ult = (k) => { const x = v && v.velas && v.velas[k]; return x && x.length ? x[x.length - 1].close : null; };
    let cot = null; try { cot = JSON.parse(fs.readFileSync(path.join(ROOT, "data", "profit", "cotacoes.json"), "utf8")); } catch { /* sem a ponte */ }
    // abertura de hoje e fechamento de ontem do WIN e do WDO, do arquivo de velas do terminal (nao depende da B3 da internet)
    const diaDe = (t) => Math.floor((t - 10800) / 86400);
    const abre = (a) => {
      try {
        const f = path.join(ROOT, "data", "imports", a + ".csv"), st = fs.statSync(f), C = globalThis.__qtAbre || (globalThis.__qtAbre = {});
        if (C[a] && C[a].m === st.mtimeMs) return C[a].v;
        const n = Math.min(st.size, 600000), buf = Buffer.alloc(n), fd = fs.openSync(f, "r");
        fs.readSync(fd, buf, 0, n, st.size - n); fs.closeSync(fd);
        const hoje = diaDe(Date.now() / 1000); let open = null, prev = null;
        for (const l of buf.toString("utf8").split("\\n")) {
          const r = l.split(","), t = Date.parse(r[0]) / 1000; if (!(t > 0) || r.length < 5) continue;
          if (diaDe(t) === hoje) { if (open === null) open = +r[1]; } else if (diaDe(t) < hoje) prev = +r[4];
        }
        const v = { open, prev }; C[a] = { m: st.mtimeMs, v }; return v;
      } catch { return null; }
    };
    const profit = cot && Date.now() - cot.em < 15000 ? cot.ativos : null; // ultimo preco de cada linha da planilha do Profit
    // fatores dos EUA antes das 11h30: futuros e pre-mercado (Yahoo, gratis, sem chave), atualizados a cada 30 s
    const X = globalThis.__qtExt || (globalThis.__qtExt = { em: 0, d: {} });
    if (Date.now() - X.em > 30000) {
      X.em = Date.now();
      const MAPA = [["EWZ", "EWZ", 1], ["SPX", "ES=F", 1], ["VIXY", "^VIX", 0.6], ["UUP", "DX-Y.NYB", 1], ["TLT", "ZN=F", 2.5], ["CEW", "USDMXN=X", -0.8], ["CEW", "USDZAR=X", -0.8], ["CEW", "USDCLP=X", -0.8]];
      Promise.all(MAPA.map(([k, sym, mult]) => fetch("https://query1.finance.yahoo.com/v8/finance/chart/" + encodeURIComponent(sym) + "?interval=1m&range=1d&includePrePost=true", { headers: { "User-Agent": "Mozilla/5.0" }, signal: AbortSignal.timeout(8000) })
        .then((r) => (r.ok ? r.json() : null)).then((j) => {
          const R = j && j.chart && j.chart.result && j.chart.result[0]; if (!R) return null;
          const c = (R.indicators && R.indicators.quote && R.indicators.quote[0] && R.indicators.quote[0].close) || [], ts = R.timestamp || [];
          let i = c.length - 1; while (i >= 0 && !(c[i] > 0)) i--;
          const prev = R.meta.chartPreviousClose || R.meta.previousClose, preco = i >= 0 ? c[i] : R.meta.regularMarketPrice;
          if (!(prev > 0) || !(preco > 0)) return null;
          return { k, pct: (preco / prev - 1) * mult, t: (i >= 0 ? ts[i] : R.meta.regularMarketTime) * 1000 };
        }).catch(() => null))).then((L) => {
        const d = {};
        for (const x of L) { if (!x) continue; const a = d[x.k] || (d[x.k] = { s: 0, n: 0, t: 0 }); a.s += x.pct; a.n++; a.t = Math.max(a.t, x.t); }
        const out = {}; for (const k in d) out[k] = [100 * (1 + d[k].s / d[k].n), 100, d[k].t];
        X.d = out; X.ok = Date.now();
      });
    }
    const exterior = X.ok && Date.now() - X.ok < 120000 ? X.d : null; // [preco, fechamento de ontem, hora] em base 100
    // ES, NQ, MNQ, MYM e QQQ ao vivo (us-sync): o radar no navegador atualiza o preco a cada 2 s
    const vu = ler("qt-vivo-us.json"), eua = {};
    if (vu && vu.contrato && Date.now() - vu.versao < 120000) for (const [k, vs] of Object.entries(vu.velas || {})) if (vs && vs.length) eua[k] = { preco: vs[vs.length - 1].close, anterior: (vu.anterior || {})[k] || null, closes: vs.slice(-30).map((x) => x.close), em: (vu.atualizado || {})[k] || vu.versao, tempoReal: !!(vu.tempoReal || {})[k], estimado: (vu.estimado || {})[k] || null };
    return send(res, 200, { app: "quant-terminal", em: v && v.versao, aoVivo: !!(v && v.fonte === "ao-vivo" && Date.now() - v.versao < 30000), WIN: ult("WIN"), WDO: ult("WDO"), BIT: ult("BIT"), dia: { WIN: abre("WIN"), WDO: abre("WDO") }, profit, exterior, eua, fluxo: ler("fluxo-players.json") }, h);
  }
  // <<< gex-sync radar
`;
function aplicarApp(t) {
  if (!t.includes('alvo, // gex-sync posicao')) {
    const a = '      ({ id, type, points, text, color, rr }) => ({', b = '        rr,\n      }),';
    if (!t.includes(a) || !t.includes(b)) return null;
    t = t.replace(a, '      ({ id, type, points, text, color, rr, alvo }) => ({').replace(b, '        rr,\n        alvo, // gex-sync posicao\n      }),');
  }
  t = t.replace(/    \/\/ >>> gex-sync vivo\n[\s\S]*?    \/\/ <<< gex-sync vivo\n/, '');
  const c = '    await this.loadCustomIndicators();\n';
  if (!t.includes(c)) return null;
  return t.replace(c, c + VIVO_APP);
}

export function instalarDesenhos(raiz) {
  const vp = path.join(raiz, 'public', 'js', 'volume-profile.js'), ch = path.join(raiz, 'public', 'js', 'chart.js');
  if (!fs.existsSync(vp) || !fs.existsSync(ch)) return 'nao achei public/js do terminal';
  const a0 = fs.readFileSync(vp, 'utf8'), b0 = fs.readFileSync(ch, 'utf8');
  // volume-profile.js: troca o bloco inteiro pela versão atual
  let a = a0;
  const i = a.indexOf(INICIO), f = a.indexOf(FIM);
  a = i < 0 ? a + BLOCO : a.slice(0, i) + BLOCO + a.slice(f + FIM.length + 1);
  // chart.js: import e gancho
  let b = b0;
  if (!IMPORT_RE.test(b) || !b.includes(PONTO)) return 'esta versao do terminal mudou; me avise no chat';
  b = b.replace(IMPORT_RE, IMPORT);
  for (const g of GANCHOS_ANTIGOS) b = b.replace(g, '');
  const gi = b.indexOf('      // >>> gex-sync\n'), gf = b.indexOf('      // <<< gex-sync\n');
  if (gi >= 0 && gf > gi) b = b.slice(0, gi) + b.slice(gf + '      // <<< gex-sync\n'.length);
  b = b.replace(PONTO, GANCHO + PONTO);
  const bt = aplicarTipo(b);
  if (bt === null) return 'esta versao do terminal mudou (tipo footprint); me avise no chat';
  b = bt;
  const bl = aplicarLegenda(b);
  if (bl === null) return 'esta versao do terminal mudou (legenda); me avise no chat';
  b = bl;
  b = aplicarGrade(b);
  const br = aplicarReset(b);
  if (br === null) return 'esta versao do terminal mudou (botao resetar); me avise no chat';
  b = br;
  const bp = aplicarPosicaoChart(b);
  if (bp === null) return 'esta versao do terminal mudou (posicao no grafico); me avise no chat';
  b = bp;
  const dr = path.join(raiz, 'public', 'js', 'drawings.js');
  const c0 = fs.existsSync(dr) ? fs.readFileSync(dr, 'utf8') : null;
  let c = c0 === null ? null : aplicarDesenho(c0);
  if (c0 !== null && c === null) return 'esta versao do terminal mudou (ferramenta perfil); me avise no chat';
  if (c !== null) { c = aplicarPosicaoDesenhos(c); if (c === null) return 'esta versao do terminal mudou (ferramenta posicao); me avise no chat'; }
  if (c !== null) { const ce = aplicarEstilo(c); if (ce !== null) c = ce; } // estilo dos desenhos (se a versao do terminal permitir)
  const ap = path.join(raiz, 'public', 'js', 'app.js');
  const t0 = fs.existsSync(ap) ? fs.readFileSync(ap, 'utf8') : null;
  const t1 = t0 === null ? null : aplicarApp(t0);
  const t = t1 === null ? null : aplicarEstiloApp(t1);
  if (t0 !== null && t === null) return 'esta versao do terminal mudou (salvar posicao); me avise no chat';
  if (t !== t0) fs.writeFileSync(ap, t);
  // linhas de GEX que ja estao no computador: nao entram na escala de preco (nao espremem os candles)
  try {
    const cd = path.join(raiz, 'custom');
    for (const f of fs.existsSync(cd) ? fs.readdirSync(cd) : []) {
      if (!/^gex-.*\.js$/.test(f)) continue;
      const arq = path.join(cd, f), txt = fs.readFileSync(arq, 'utf8');
      if (txt.includes('noAutoscale') || !txt.includes('\n  overlay: true,\n')) continue;
      fs.writeFileSync(arq, txt.replace('\n  overlay: true,\n', '\n  overlay: true,\n  noAutoscale: true, // as linhas de GEX nao espremem os candles\n'));
    }
  } catch { /* ok */ }
  // servidor (server.js): o Radar GEX (site) le daqui o preco ao vivo do Profit e o fluxo dos players.
  // So leitura, so este computador (localhost) e so o site do Radar. Vale depois de reabrir o programa.
  try {
    const sv = path.join(raiz, 'server.js');
    if (fs.existsSync(sv)) {
      let t = fs.readFileSync(sv, 'utf8');
      const ancora = 'async function handle(req, res) {\n';
      t = t.replace(/  \/\/ >>> gex-sync radar\n[\s\S]*?  \/\/ <<< gex-sync radar\n/, '');
      if (t.includes(ancora)) {
        fs.writeFileSync(sv, t.replace(ancora, ancora + RADAR_SERVIDOR));
      }
    }
  } catch { /* ok */ }
  // servidor (lib/imports.js): o intervalo das velas do arquivo e o MENOR intervalo frequente (dias antigos em 1 min
  // e os novos em 30 s no mesmo arquivo: assim o grafico aceita 30s). Vale depois de reabrir o programa.
  try {
    const im = path.join(raiz, 'lib', 'imports.js');
    if (fs.existsSync(im)) {
      const t0i = fs.readFileSync(im, 'utf8');
      const velho = `  const base = [...gaps.entries()].sort(
    (a, b) => b[1] - a[1] || a[0] - b[0],
  )[0][0];`;
      if (t0i.includes(velho)) fs.writeFileSync(im, t0i.replace('for (let i = 1; i < Math.min(out.length, 5000); i++) {', 'for (let i = 1; i < out.length; i++) { // gex-sync 30s').replace(velho, `  const freq = [...gaps.entries()].filter(([g, n]) => g > 0 && n >= 20).map(([g]) => g); // gex-sync 30s
  const base = freq.length ? Math.min(...freq) : [...gaps.entries()].sort(
    (a, b) => b[1] - a[1] || a[0] - b[0],
  )[0][0];`));
    }
  } catch { /* ok */ }
  // semaforo de direcao no topo do painel da direita (antes de Watchlist / Alerts / Calendar / News)
  const ix = path.join(raiz, 'public', 'index.html');
  const h0 = fs.existsSync(ix) ? fs.readFileSync(ix, 'utf8') : null;
  const h = h0 === null ? null : aplicarSemaforo(h0);
  if (h !== null && h !== h0) fs.writeFileSync(ix, h);
  if (a === a0 && b === b0 && c === c0) return t !== t0 || h !== h0 ? 'instalado' : 'ok';
  fs.writeFileSync(vp, a); fs.writeFileSync(ch, b);
  if (c !== c0) fs.writeFileSync(dr, c);
  return 'instalado';
}
