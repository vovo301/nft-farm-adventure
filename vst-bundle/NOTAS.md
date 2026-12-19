# Notas

## Feito
- WaxXpert 1.0.0 (sintetizador wavetable): 2 osciladores wavetable com warp e unison de 16 vozes, sub, noise, 2 filtros, 4 envelopes, 4 LFOs, matrix de 16 slots, 4 macros, 9 FX e 18 presets. Testes offline passando; o patch pesado (512 osciladores) usa cerca de 20 % de um núcleo. Nome provisório: a alternativa "Rosin" ainda está em discussão.
- ShapeXpert 1.0.0 e DriveXpert 1.0.0 completos: DSP, interface, presets de fábrica, build.bat, instalador e testes offline (todos passando).
- ShapeXpert: o envelope começa embaixo (silêncio). No áudio, o ganho muda em curvas em S (dois estágios de suavização).
- Espectro (nos dois): suavização leve (~1/24 de oitava): os picos de harmônicos continuam visíveis, com as pontas arredondadas.

## Para testar no Windows
- Rodar `build.bat` em cada pasta (ao lado de `PhaseXpert`) e testar numa DAW.
