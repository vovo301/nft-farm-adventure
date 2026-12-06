# PhaseXpert 1.0.2

Alinhamento de fase kick/baixo com ducking sincronizado à grade do host. JUCE 8, VST3.

## Gerar o instalador no Windows (automatico)

1. Instale Visual Studio Community com o workload "Desenvolvimento para desktop com C++" e o Inno Setup 6. Git e CMake são opcionais.
2. De dois cliques em `build.bat`.
3. O instalador sai em `dist\PhaseXpert-Setup-1.0.2.exe`.

## Compilar manualmente

```
git clone --depth 1 --branch 8.0.4 https://github.com/juce-framework/JUCE.git JUCE
cmake -B build -A x64
cmake --build build --config Release
```

O plugin sai em `build/PhaseXpert_artefacts/Release/VST3/PhaseXpert.vst3`.
Para gerar o instalador, aponte o seu script do Inno Setup para esse caminho e mude a versão para 1.0.0.

Testes offline (opcional): `cmake -B build -DPHASEXPERT_BUILD_TESTS=ON` e rode `PhaseXpertTests`.

## O que mudou em relação à 0.6

### Sidechain e grade
- A curva era aplicada antes da linha de atraso, então o ducking era empurrado pelo Delay (até 20 ms fora da grade, variando no modo adaptativo). Agora o ganho é aplicado na saída e calculado no tempo da saída, com compensação da latência.
- O editor desenhava a grade num retângulo recuado 12 px, mas posicionava e encaixava os nós no retângulo inteiro: os nós nunca caíam nas linhas. Agora grade, nós, scope e playhead usam o mesmo sistema de coordenadas e a mesma função `gridSteps()`.
- A curva desenhada (Bézier) era diferente da aplicada no áudio (Catmull-Rom em y). Agora o editor desenha amostrando a mesma função do áudio, uma cúbica monotônica sem overshoot.
- Os presets eram invertidos (começavam em ganho cheio e terminavam em ducking total). Foram refeitos.
- O parâmetro "Shape" aplicava preset quando o host mudava o valor (automação ou recarga de sessão), apagando a curva do usuário. Os presets agora são botões.
- Com o transporte parado, a curva continua rodando no BPM do host para pré-escuta.

### Modo adaptativo
- Antes: autocorrelação de período do baixo (até ~115 mil operações) várias vezes por segundo dentro do loop de amostras, limiar fixo de 0,08 e alinhamento por cruzamento de zero, sem olhar a forma de onda do kick. A mudança de atraso deslizava em 12 ms, causando variação de pitch.
- Agora: detecção de transiente relativa com limiar ajustável (Kick detect), correlação cruzada normalizada kick × baixo filtrados em 160 Hz e decimados a ~4 kHz (cerca de 8 mil operações por kick), refinamento sub-amostra, histerese contra oscilação e consideração da polaridade (Invert).
- Os 25 ms de lookahead (reportados ao host como latência) fazem a análise terminar antes do kick chegar à saída. A troca de atraso é um crossfade de 8 ms entre duas leituras, sem glide e sem warble.
- "Learn 8 hits" mede 8 kicks e grava a mediana no Delay manual.

### Áudio em tempo real
- Removido o `CriticalSection` travado a cada amostra na thread de áudio. Scope e histórico estéreo agora são lock-free; a curva usa spin-lock com try-lock por bloco e tabela de 2048 pontos.
- Interpolação Hermite nas leituras de atraso, layouts mono/estéreo e sidechain mono/estéreo/desligado.

### Interface
- Visual clean em fundo quase preto com um único destaque verde-limão neon: teclas com relevo suave que acendem em limão quando ativas, knobs com arco de valor em neon, ciclo em botões rápidos (1/1 a 1/32), presets em blocos com miniatura da curva e medidores de LED de kick e saída no topo.
- No display, o kick aparece em branco, o baixo alinhado em limão e a curva de ganho em limão forte.
- Redimensionável com proporção fixa (60–160%); o tamanho fica salvo na sessão.
- Mix mostrava "1,0 %" (faixa 0–1 com sufixo de %). Corrigido.

## 1.0 - ajustes após teste
- **Ducking visível no scope:** o baixo aparece antes (cinza) e depois do ducking (limão) na mesma escala, com o kick em branco.
- **Clique no silêncio corrigido:** a calibração Stereo L/R subtraía um offset fixo que, com o áudio parado, virava um nível constante modulado pelo ducking. Agora um filtro de DC de 2 Hz trata o DC (também o DC do próprio baixo), e o offset não é mais aplicado.
- **Smooth (0,1 a 10 ms):** suaviza as bordas do ducking em curvas duras.
- **Adaptive em tempo real:** além de cada kick, reanalisa a cada 30 ms enquanto o kick soa, detecta kicks mais baixos (padrão -40 dB) e corrige desvios a partir de ~0,2 ms.

- **Balance L/R:** nivela o volume de L e R do baixo em tempo real (janela de 400 ms, correção suave de 150 ms, limite de ±9 dB). Preserva o volume total, não mexe em fase nem timing e congela os ganhos no silêncio. O antigo Stereo L/R virou **Stereo Fix**, a correção de uma vez só que inclui atraso e polaridade.

- **Adaptive só no tempo:** o baixo é apenas atrasado para alinhar com o kick, nunca invertido nem com a fase rodada. Uma análise por kick, a mais próxima do atraso em uso (nunca pula um ciclo), seguindo a mediana dos últimos 3 kicks em passos de no máximo 1 ms, com transição de 15 ms escondida sob o kick. Isso elimina o "roncado" de correções seguidas.
- **Stereo Fix sem inversão:** corrige nível e só erros reais de tempo entre L e R (até 1 ms); nunca inverte a polaridade nem desloca um lado em meio ciclo.

## 1.0.1
- **Adaptive nota a nota:** em cada kick compara o baixo com o do kick anterior. Se a nota mudou, ou se o alinhamento atual ficou abaixo de 80% do melhor possível, realinha já naquele kick. Se é a mesma nota, fica parado (só muda se dois kicks seguidos concordarem). Só tempo: nunca inverte nem roda a fase.
- **Alcance de 35 ms** (antes 20 ms): cobre um ciclo inteiro até ~30 Hz, então notas graves também alinham. O knob Delay vai até 35 ms.
- **Lookahead de 40 ms** (antes 25 ms): a correção fica pronta e a transição termina antes de o kick soar. A DAW compensa a latência automaticamente.
- **SYMMETRY (compressão por semiciclo):** divide o baixo em semiciclos pelos cruzamentos por zero dos graves, mede o pico real de cada um e comprime só o semiciclo maior até a média dos dois vizinhos do lado oposto. O lado menor nunca é tocado, o alvo acompanha o decaimento natural da nota e a troca de ganho é uma rampa suave de ~1,5 ms no cruzamento por zero (sem estalo nem zumbido). Usa o lookahead para ver o semiciclo seguinte (funciona até ~25 Hz). Comprimir um lado mexe um pouco nos harmônicos pares, proporcional à assimetria corrigida.
- Botões 1/16 e 1/32 não são mais cortados e a versão não fica por cima do título.

- **Adaptive alinha o que se ouve:** a análise é ponderada pela curva de ducking (onde o baixo está mudo, peso zero) e cobre até 200 ms após o kick. Com ducking forte, mede onde o baixo volta junto com a cauda do kick, e a troca de alinhamento acontece só enquanto o baixo está mudo (inaudível). Sem ducking, funciona imediato como antes.

## 1.0.2
- **Notas vizinhas da tônica (ex.: E com kick em F):** duas notas diferentes sempre batem entre si, e em algum ponto da sobreposição se cancelam. Antes, o plugin escolhia a maior correlação, o que punha esse cancelamento justamente onde kick e baixo estão fortes (E/F: buraco de -6,5 dB). Agora, para notas que não são a tônica, ele escolhe o atraso (e a polaridade, com +/- ligado) cujo pior buraco da soma kick + baixo é o menor, olhando os 300 ms inteiros da sobreposição. E/F: de -6,5 para -0,4 a -2,2 dB (ideal +0,3 dB); G/F: de -7,2 para -5,6 dB. A tônica (F/F) agora chega exatamente ao ideal. A tônica é detectada no fim do corpo do kick, depois da varredura de pitch.
- **Alinhamento adaptativo em notas diferentes da tônica do kick:** a decisão continua pronta antes do kick (40 ms de lookahead), mas agora vale para o corpo inteiro do kick (~200 ms), não só para os primeiros 24 ms. O plugin guarda o corpo do kick anterior e prevê o baixo pelo próprio período da nota. Antes, o alinhamento só acertava o ataque, e em notas como 55, 49, 36 e 73 Hz o corpo ficava até invertido.
- **Segue a nota kick a kick:** em nota sustentada cuja duração de ciclo não divide o tempo, a relação de fase muda a cada kick. Agora ele realinha sempre que o encaixe cai abaixo de 92% do melhor possível. Medido com 8 notas (36–73 Hz): de 19% para 99,6% do ideal.
- **Lookahead de 80 ms** (antes 40 ms): o plugin lê 64 ms do baixo antes de decidir, mais de dois ciclos de uma nota de 30 Hz. Assim a primeira nota já entra em fase, sem soar fora antes de alinhar. Nota que muda exatamente junto com o kick: no primeiro kick, de ~85% para 91–100% do ideal; com nota nova em todo kick, de 85% para 99,7%. A DAW compensa a latência automaticamente (mais 40 ms de PDC).
- Baixo que é cópia do próprio kick (layer/mesmo sample) continua com alinhamento exato.
- **SYMMETRY corrigido acima de ~70 Hz:** os limites de cada semiciclo agora caem no cruzamento por zero real do áudio, e não no do filtro detector, que atrasa conforme a frequência. Cada semiciclo também é medido nele mesmo. Antes, em 82 Hz e 110 Hz a correção passava do ponto e invertia o desequilíbrio (até 1,65:1). Agora fica em 1,00 de 41 a 110 Hz.
- **Curva por trecho:** cada trecho entre dois pontos tem um losango no meio. Arraste para cima ou para baixo para entortar (Shift = ajuste fino). Clique direito no losango escolhe Exponencial ou Parabólica, duplo clique volta ao automático. Tudo é salvo com a sessão.
- **SNAP não impede mais criar pontos:** se a linha da grade já tem um ponto, o novo ponto fica onde você clicou. Arrastando, se não há linha da grade entre os vizinhos, o ponto acompanha o mouse em vez de travar.
- **Adaptive com ducking sem atraso de um kick:** antes, com ducking, a análise esperava o baixo voltar do duck. A decisão saía tarde demais e só era aplicada no kick seguinte, com o alinhamento do kick anterior, o que causava variação de timbre e cancelamento no sub. Agora a decisão sai 24 ms após o kick, usando o corpo previsto e a curva de ducking (conhecida de antemão pela grade), e é aplicada no próprio kick, enquanto o baixo está mudo. Medido: de 15% para ~90% do ideal.
- Na mesma nota, o realinhamento escolhe a posição equivalente mais próxima da atual. O salto fica menor, então a transição (quando o duck não muta o baixo) não cancela o sub.
- **SYMMETRY no início do transiente:** o primeiro semiciclo de uma nota usava como referência o fim, já decaído, da nota anterior (ou silêncio), e a correção passava do ponto (até 1,21:1). Agora, num início de nota, só o semiciclo seguinte serve de referência, e o primeiro ciclo já sai equilibrado (0,99 a 1,00).
- **Correções no detector para notas diferentes da tônica do kick:**
  - a curva de ducking era avaliada deslocada pelo delay em uso (até 35 ms) e agora é avaliada no tempo do kick;
  - o filtro passa-alta de 25 Hz do detector girava a fase de um kick de 43 Hz e de um baixo de 65 Hz por quantidades diferentes; agora o corte é em 8 Hz;
  - o corpo do kick passa a ser guardado sempre, mesmo quando o kick e o baixo combinam pouco (antes, uma nota diferente podia travar o detector para sempre);
  - o corpo guardado é alinhado ao kick atual, e o período do baixo é medido com precisão abaixo de uma amostra.
- **Limite físico:** com o kick e o baixo em notas diferentes (ex.: kick em Fá a 43,6 Hz e baixo em Dó a 65,4 Hz), as duas notas batem uma contra a outra (~22 vezes por segundo). Onde se sobrepõem com níveis parecidos sempre haverá algum vale, qualquer que seja o atraso. O alinhamento só muda onde ele cai. Medido: o plugin fica a até ~1 dB do melhor atraso possível em 55, 58 e 65 Hz, e a ~5 dB em 49 Hz.
- **CYCLE LOCK (novo):** enquanto a cauda do kick e o baixo tocam juntos com volume parecido, o atraso do baixo é ajustado amostra a amostra para manter os ciclos do baixo em cima dos ciclos do kick (um laço PLL de 2ª ordem). Com o kick e o baixo em notas diferentes, isso só é possível curvando de leve a afinação do baixo durante a sobreposição. A curva é limitada pelo parâmetro "Cycle Lock Amount" (100% por padrão) e, quando a cauda do kick some, o atraso volta suavemente ao alinhamento normal. Se os ciclos já coincidem (mesma nota), uma zona morta deixa o baixo em paz. Medido (kick em Fá, baixo serrote, vale mais fundo na entrada do baixo): Sol -4,6 → -2,3 dB, Lá -5,3 → -4,3 dB; Lá# e Dó praticamente iguais (-4,3 → -4,5 dB e -2,5 → -2,4 dB). Desligado por padrão.
- **+/- (polaridade automática, junto do ADAPTIVE):** o modo adaptativo pode inverter a polaridade de uma nota quando isso a alinha com o kick melhor do que movê-la no tempo (meio ciclo sem atrasar o ataque do baixo). A troca acontece sob o duck, na mesma transição do atraso. A tônica nunca é invertida: o plugin mede a nota da cauda do kick (pelo desenho guardado) e, se o baixo está na mesma nota ou uma oitava acima/abaixo, mantém a polaridade (inverter ali só tiraria loudness do sub). Nas outras notas, só inverte se o alinhamento invertido for pelo menos 10% melhor. Desligado por padrão.
- Ferramenta de medição opcional: `-DPHASEXPERT_BUILD_MEASURE=ON` (`Tests/Measure.cpp`).

## Compatibilidade de sessões
Os pontos da curva, a calibração estéreo e todos os parâmetros são lidos de sessões 0.6. O parâmetro "Shape Preset" deixou de existir. O plugin agora reporta 25 ms de latência ao host.
