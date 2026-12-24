# WaxXpert 1.5.7 — sintetizador wavetable (VST3)

Sintetizador wavetable polifônico feito para ser **leve com muitas vozes e muito unison**.

![SYNTH](docs/waxxpert-synth.png)

## Interface (8 abas)

Visual preto e grafite: o preto domina; o metal (chumbo/prata) aparece só nos detalhes — bordas dos módulos, faixas de título e tampas dos knobs. **Só as linhas são verde neon** (curvas, arcos dos knobs, cabos, LEDs).

| Aba | O que mostra |
|---|---|
| **SYNTH** | SUB e NOISE à esquerda, OSC A, OSC B e FILTER (F1/F2 em abas, paralelo ou serial) lado a lado; embaixo MACROS, **ENV 1–4**, **LFO 1–4** e VOICING; teclado no rodapé. |
| **GEN** | **Motor de prompt** (descreva o som) e **motor de voz** (texto vira wavetable que fala). |
| **KICK** | **KICK LOCK**: janela para soltar o loop de kick de 8 batidas; o baixo nasce em fase com o kick. |
| **MIX** | Só endereçamento: nível, pan e envio F1/F2 de cada fonte, filtros paralelo/serial, cadeia de FX e saída. Sem animação. |
| **ARP** | Arpejador (7 modos, sync, oitavas, gate, swing, latch), padrão de 16 passos, entrada MIDI e teclado. |
| **MATRIX** | 16 slots Source × Via → Destination. |
| **FX** | Rack vertical: lista da cadeia à esquerda (liga/desliga e pular para o efeito) e uma linha por efeito com bloco de nome e ícone, tela de análise e knobs. Cada tela mostra o que o efeito faz: campo de unison e radar estéreo do Hyper; transferência, forma de onda e harmônicos da distorção; resposta em pente do flanger e notches do phaser (com grade de frequência); atraso modulado e campo estéreo do chorus; ecos L/R, régua de tempo e filtro do feedback do delay; curva de ganho e medidores de redução do Squash; espectrograma de decaimento do reverb (RT60); curva paramétrica do EQ com nós numerados. |
| **OPTIONS** | Voicing, ECO e DSP ao vivo. |

**Envelope com pontos:** arraste os cantos para mudar attack, hold, decay + sustain e release; arraste os pontinhos no meio das rampas para curvar attack, decay e release (cada um tem sua curva). Duplo clique no pontinho zera a curva.

**LFO desenhável:** clique na tela do LFO para desenhar sua própria forma (vira "Custom"): clique adiciona ponto, arraste move, pontinhos entre pontos curvam o segmento, duplo clique apaga. Shift desliga o grid. Botão direito: formas iniciais, grid (2 a 32), espelhar e inverter. A forma desenhada é salva com a sessão.

**Atalho do envelope do filtro:** logo acima do Cutoff (F1 e F2) fica a barra **ENV 2 > CUT**: arraste para a direita para o Env 2 abrir o filtro, para a esquerda para fechar. Duplo clique zera; Shift para ajuste fino. 100 % = faixa inteira de 20 Hz a 20 kHz.

**Modular é arrastar:** puxe um chip ENV / LFO / MACRO / VEL até qualquer knob. Botão direito no knob edita as rotas.

## KICK LOCK: o baixo já nasce em fase com o kick

Em vez de corrigir a fase depois (com o PhaseXpert), o WaxXpert lê o kick antes e ajusta a fase de cada nota no momento em que ela começa.

1. Na aba **KICK**, arraste o loop do kick (WAV / AIFF / FLAC, 8 batidas, uma por tempo, cortado nos 2 compassos) ou clique em LOAD KICK LOOP.
2. O plugin acha as 8 batidas e o BPM do loop, tira a média das batidas (um kick de referência limpo) e extrai a fundamental: fase, envelope e curva de pitch. Mostra a nota do rabo do kick e a nota de baixo que casa melhor.
3. Ligue **KICK LOCK**. Com o transporte da DAW rodando, a cada nota o WaxXpert vê em que ponto do kick ela cai e acerta a fase de OSC A, OSC B e SUB. A fase da wavetable e o atraso de fase do filtro entram na conta.
4. **WIN START / WIN LENGTH** (passos de 0,1 ms) escolhem o pedaço do kick em que o baixo se alinha. Também dá para arrastar a janela rosa no visor REFERENCE KICK: arraste as bordas ou o meio; com Shift o ajuste fica 10× mais fino; duplo clique volta ao padrão (20 ms + 200 ms).
5. Dentro da janela, cada instante pesa pelo nível do kick **e** pela proximidade do pitch do kick com a nota do baixo. O transiente e o começo da varredura (bem acima do baixo) quase não contam, mesmo sendo os trechos mais altos. Nos testes, um clique 5× mais alto mudou a fase travada em só 0,4°.
6. **GLIDE** (ms): se a nota é redisparada com o baixo ainda soando, ele não salta de fase; desliza até a fase certa (com 12 ms: no máximo 5° a cada 0,33 ms).
7. **FOLLOW** (%): enquanto a janela dura, o baixo continua sendo puxado para a fase do kick a cada 16 amostras, com um limite de poucos cents, para ser ouvido como fase e não como desafinação. O cutoff real do filtro (Env 2, matriz, LFO) é relido a cada bloco. Nos testes: baixo em 55 Hz sobre um rabo de 51 Hz passou de 0,46 para 0,81 de correlação em 200 ms; afinado perto do kick (52 Hz), de 0,83 para 0,91.
8. **OFFSET** (ms) desloca a grade se o kick estiver adiantado ou atrasado na DAW; **PHASE TRIM** gira o resultado (180° = invertido).

**O lock ouve o próprio som (1.5.3).** A fase calculada no início da nota é só o ponto de partida. Enquanto o kick soa, o WaxXpert mede a fundamental do baixo no **som final**, depois de filtros, unison, warp e FX, e compara com a fundamental do kick a cada dois ciclos do baixo. A diferença é corrigida aos poucos, sem salto. A correção que funcionou fica guardada para cada nota, então a próxima já começa no ponto certo.

Também entram na conta:
- **Varredura do filtro:** quando o filtro varre (Env 2, LFO, matriz), a fase que o próprio filtro gira é compensada por inteiro a cada 16 amostras. Isso não muda a afinação, só cancela o desvio que o filtro criou.
- **Filtro pré-aquecido:** numa nota que começa do silêncio, o filtro é aquecido na fase certa antes de a nota começar. Assim ele não "toca" sozinho nos primeiros 20 a 40 ms, que é justamente onde o kick é mais forte.

Medido no som final, como erro médio de fase da fundamental do baixo contra a do kick dentro da janela:

| Patch | Antes | Agora |
|---|---|---|
| Psy Rolling Bass (filtro com envelope e sub) | 61° | 18° |
| Acid Squelch (filtro ressonante e distorção) | 17° | 8° |
| Reese Wax (unison e duas wavetables) | 9° | 7° |
| Saw com warp, unison, EQ, compressor e phaser | 53° | 11° |

O pior caso que sobra é a nota que começa exatamente na batida do kick: nos primeiros 40 ms o kick ainda está varrendo acima do baixo, e nenhuma fase acompanha isso sem mudar a afinação.

A aba mostra:
- a janela e o peso realmente usado sobre o kick;
- o alinhamento na entrada da nota;
- o gráfico **OUTPUT PHASE ERROR**: o erro de fase medido no som real ao longo de 240 ms, com e sem o lock;
- o **STATUS**, que mostra o último erro medido no som real (ex.: LOCKED 4°).

O loop analisado fica salvo na sessão. Os presets de fábrica não mexem nos ajustes do KICK LOCK.

![KICK](docs/waxxpert-kick.png)

## GEN: motor de IA, gerador e voz

**Botão ENGINE:** escolhe quem desenha o som: OFFLINE, OLLAMA ou CLAUDE.

**Motor de IA grátis (OLLAMA, no seu computador):** a IA roda no próprio PC, sem chave, sem custo e sem limite de uso.
1. Instale o Ollama (ollama.com) e deixe-o aberto.
2. No terminal (cmd), baixe um modelo: `ollama pull qwen3:8b-q4_K_M` (uns 5 GB).
3. No WaxXpert, escolha **ENGINE → OLLAMA**. O botão **MODEL** mostra o modelo em uso e lista os que estão instalados.

O que esperar:
- A IA monta o patch e cria wavetables novas.
- Cada VARIATE pede um desenho diferente.
- Leva de 1 a 5 minutos, conforme o PC. Recomendado: 16 GB de RAM ou mais; com placa de vídeo fica bem mais rápido.
- O pedido local é enxuto (cerca de 3,5 mil tokens, um terço do pedido do Claude) e a resposta chega em partes: o RESULT mostra quantos tokens já foram escritos, então dá para ver que está andando. O modelo fica carregado por 30 minutos, e os pedidos seguintes começam mais rápido.
- Se o Ollama travar (ex.: `exit status 0xc0000409`, falta de memória ou driver de vídeo), o WaxXpert tenta de novo sozinho só no processador e depois com configurações mais leves. Se ainda assim falhar: atualize o Ollama e o driver de vídeo, feche programas pesados ou use um modelo menor (`ollama pull qwen3:4b`).

**Motor de IA (CLAUDE, online):** clique em **SET AI KEY** e cole sua chave da API da Anthropic (console.anthropic.com).
- A chave fica só nas configurações do seu usuário neste computador, não no projeto nem nos presets, e aparece apenas pelos 4 últimos caracteres.
- Com **ENGINE: CLAUDE**, o GENERATE manda a descrição para o Claude (modelo Claude Opus 5.6). Ele monta o patch inteiro: osciladores, filtros, envelopes, LFOs, rotas da matriz, efeitos e **wavetables novas** para OSC A/B, escritas harmônico por harmônico.
- Cada VARIATE pede um desenho claramente diferente dos anteriores para a mesma descrição.
- Leva em geral de 20 a 60 s, e dá para continuar tocando enquanto isso.
- Cada pedido é cobrado na sua conta da API.
- O Claude Opus 5.6 exige retenção de dados de 30 dias na organização da API.

**Gerador (OFFLINE, sem internet):** as palavras escolhem o tipo de som e os descritores (escuro, brilhante, vocal, metálico, oco, agressivo...). A cada aperto, um designer espectral cria uma **wavetable nova** que se transforma ao longo dos quadros.
- O GENERATE é repetível para as mesmas palavras.
- O **VARIATE** sorteia uma semente nova a cada vez: wavetable, warp, tipo de filtro e movimento do WT Pos mudam.

Nos dois motores, as wavetables geradas ficam salvas na sessão.

**Motor de voz (texto → wavetable):** digite palavras e aperte GENERATE VOICE. Cada som da fala (vogais, nasais, chiados, plosivas) vira quadros do wavetable com os formantes da voz; ao percorrer o WT Pos de 0 a 100 % o oscilador "fala" o texto. Com AUTO-SPEAK ligado, o Env 3 já é roteado para o WT Pos e cada nota fala a frase (aumente o attack do Env 3 para falar mais devagar). O texto é salvo com a sessão e a voz é recriada ao abrir.

![GEN](docs/waxxpert-gen.png)
![FX](docs/waxxpert-fx.png)
![FX (parte de baixo do rack)](docs/waxxpert-fx2.png)
![MIX](docs/waxxpert-mix.png)
![ARP](docs/waxxpert-arp.png)

## Arquitetura

| Bloco | O que tem |
|---|---|
| **2 osciladores wavetable (A e B)** | 11 wavetables de fábrica (32 frames cada) + carregar **WAV** (frames de 2048 amostras, o formato padrão de wavetable). WT Pos, Octave, Semi, Fine, Level, Pan, Phase e Random Phase. |
| **Warp** | Off, Sync, Bend +, Bend −, PWM, Asym, Mirror, Quantize, Flip, FM (do outro oscilador), RM (do outro oscilador). |
| **Unison** | Até 16 vozes por oscilador, com Detune, Blend (centro × laterais) e Width (estéreo). O volume fica estável ao somar vozes. |
| **Sub** | SIN, TRI, SAW, SQR e PLS; oitava −2 a +1; Level e Pan. |
| **Noise** | White, Pink, Brown, Crackle e Pitched (acompanha a nota); Color, Level e Pan. |
| **2 filtros por voz** | LP 12/24, HP 12/24, BP 12/24, Notch, Peak, All-pass, Comb +/−, Formant (vogais) e Psy LP. Cutoff, Reso, Drive, Key Track e Mix. Roteamento **paralelo ou serial**, com F1/F2 escolhidos por fonte (A, B, Sub, Noise). |
| **4 envelopes** | Attack, Hold, Decay, Sustain e Release, com curva de attack e de decay/release. O ENV 1 é o de volume. |
| **4 LFOs** | Sine, Triangle, Saw Up/Down, Square, Steps, S&H, Smooth Random, Exp Rise/Fall. Rate em Hz ou sincronizado (8 compassos até 1/64, com pontuado e tercina). Modos Free (segue o transporte), Retrig e Envelope (one-shot). Rise, Phase, Smooth e Unipolar. |
| **Matrix** | 16 slots: Source × Via → Destination com Amount ±100 %. Fontes: Env 1–4, LFO 1–4, Velocity, Note, Mod Wheel, Aftertouch (canal e polifônico), Pitch Bend, Macro 1–4 e Random por nota. Destinos: parâmetros dos osciladores, sub, noise, filtros, rate dos LFOs, Pitch (all), Amp e os mixes e parâmetros principais dos FX. |
| **4 macros** | Para mapear na matrix e automatizar na DAW. |
| **FX** | Hyper (dimension), Distortion (7 tipos), Flanger, Phaser, Chorus, Delay (sync, ping-pong e filtros na realimentação), Squash (compressor estilo OTT, multibanda), Reverb e EQ de 3 bandas. |
| **Voicing** | Até 32 vozes; Mono, Legato, Glide (sempre ou só em legato), Bend Range, Velocity → Amp, sustain pedal (CC64) e **ECO**. |

## Por que é leve

**Interface (1.4.0):** nada redesenha a tela à toa. Cada parte só redesenha quando o valor muda; o MIX é estático; as telas do FX só animam com o efeito ligado e a 15 fps; a wavetable 3D guarda o fundo em imagem; os visores animados são opacos (não forçam o redesenho do painel por trás). Medido com a janela aberta e notas tocando: a thread de interface ficou entre 9 % e 22 % em todas as abas (antes: MIX 88 %, GEN 66 %, FX 63 %, o que travava a DAW).

**Áudio:**

- **Wavetables já filtradas por oitava.** Cada frame é guardado em 11 versões, cada uma sem os harmônicos que passariam de Nyquist naquela região. O oscilador só lê a versão certa, sem precisar de oversampling.
- **Modulação a cada 16 amostras.** Envelopes, LFOs, matrix, pitch e coeficientes dos filtros rodam a cada 16 amostras. O laço de áudio só lê a tabela, filtra e soma. Os 16 slots da matrix custam praticamente o mesmo que 1.
- **Unison somado antes do filtro.** Os 16 unisons de uma voz passam pelo mesmo filtro estéreo, em vez de um filtro por unison.
- **Nada é processado quando está desligado.** Vozes em silêncio, osciladores, sub, noise, filtros e FX desligados não consomem CPU. Os FX rodam uma vez só, na soma das vozes.
- **Modo ECO.** Lê o frame mais próximo em vez de interpolar entre dois. É útil para pads enormes.

Medição no teste offline (um núcleo, 48 kHz):
- 16 vozes × 2 osciladores × 16 unison (512 osciladores), sub, noise, 2 filtros, matrix e os 9 FX ligados: **cerca de 20 % de um núcleo**;
- 16 vozes simples: **cerca de 3 %**.

O painel OUTPUT mostra o número de vozes ativas e a carga de DSP em tempo real.

## Presets de fábrica (18)

- **Init**
- **Bass:** Psy Rolling Bass, Reese Wax, Acid Squelch
- **Drums:** Psy Kick Body
- **Lead:** Supersaw Wax Lead, Fold Screamer
- **Pluck:** Glass Pluck, Psy Sync Pluck
- **Pad:** Warm Wax Pad, Organ Haze
- **FX:** Laser Zap, Noise Riser
- **Atmos:** Dark Drone
- **Synth:** Gated Sequence, Acid Stab, Vox Morph, Comb Metal

Os presets do usuário ficam em `%APPDATA%\YourCompany\WaxXpert\Presets`.

## Compilar no Windows

Dê dois cliques em `build.bat`. Ele usa o JUCE da pasta do PhaseXpert, se existir, ou baixa o JUCE 8.0.4. Depois compila o VST3 e, se o Inno Setup estiver instalado, gera `dist\WaxXpert-Setup-1.5.7.exe`.

## Ainda não incluído (próximas versões)

- clip sequencer;
- osciladores de sample, granular e espectral;
- editor de wavetable dentro do plugin;
- reordenar os FX.
