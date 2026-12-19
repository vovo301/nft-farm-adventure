# WaxXpert 1.1.0 — sintetizador wavetable (VST3)

Sintetizador wavetable polifônico feito para ser **leve com muitas vozes e muito unison**.

![SYNTH](docs/waxxpert-synth.png)

## Interface (6 abas)

| Aba | O que mostra |
|---|---|
| **SYNTH** | Tudo na tela principal: OSC A e B (wavetable 3D animada com a posição ao vivo), Sub, Noise, Filtro 1 e 2 (curva ao vivo), Macros e as janelas agrupadas **ENVELOPES** (botões ENV 1–4) e **LFO** (botões LFO 1–4). |
| **MIX** | Roteamento: nível, pan e envio F1/F2 de cada fonte, filtros paralelo/serial, cadeia de FX (liga/desliga) e saída, com cabos animados mostrando o caminho do sinal. |
| **ARP** | Arpejador (Up, Down, Up/Down, Down/Up, As Played, Random, Chord; rate sincronizado, oitavas, gate, swing, latch), padrão de 16 passos (liga, transposição e velocity por passo), entrada MIDI (transpose, faixa de notas, curva de velocity) e teclado clicável. |
| **MATRIX** | Os 16 slots com Source × Via → Destination e barra de Amount bipolar. |
| **FX** | Os 9 efeitos. |
| **OPTIONS** | Voicing, modo ECO e uso de DSP ao vivo. |

Knobs com visual 3D (vistos de cima). **Modular é arrastar**: puxe um chip ENV / LFO / MACRO / VEL até qualquer knob; o anel colorido mostra a rota e o ponto branco o valor ao vivo. Botão direito no knob edita ou remove as rotas.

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

Dê dois cliques em `build.bat`. Ele usa o JUCE da pasta do PhaseXpert, se existir, ou baixa o JUCE 8.0.4. Depois compila o VST3 e, se o Inno Setup estiver instalado, gera `dist\WaxXpert-Setup-1.0.0.exe`.

## Ainda não incluído (próximas versões)

- clip sequencer;
- osciladores de sample, granular e espectral;
- editor de wavetable dentro do plugin;
- LFOs com forma desenhada à mão;
- reordenar os FX.
