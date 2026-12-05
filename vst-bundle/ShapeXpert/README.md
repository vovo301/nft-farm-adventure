# ShapeXpert 1.0.0

Shaper de envelope multibanda (4 bandas): realça ou suaviza o ataque e a cauda de cada faixa de frequência. JUCE 8, VST3. Mesmo visual do PhaseXpert e do SpectraXpert.

## Gerar o instalador no Windows

1. Visual Studio Community com "Desenvolvimento para desktop com C++" e Inno Setup 6 (os mesmos do PhaseXpert).
2. Coloque esta pasta ao lado da pasta `PhaseXpert`: o `build.bat` copia o JUCE de lá.
3. Dê dois cliques em `build.bat`. O instalador sai em `dist\ShapeXpert-Setup-1.0.0.exe`.

## Controles

- **Crossover/Spectrum:** espectro da saída com as 4 bandas. Arraste as linhas para mudar as divisões (duplo clique volta ao padrão).
- **Por banda:**
  - **Attack** (±20 dB): ganho aplicado no golpe, por **Length** (5 a 200 ms).
  - **Release** (±20 dB): ganho da cauda até o próximo golpe.
  - **Sensitivity**: golpes mais baixos que isso são ignorados.
  - **Output**: nível da banda.
  - **S/M/B**: solo, mute e bypass.
  - O gráfico mostra o envelope de um golpe já moldado. Os 3 pontos são arrastáveis.
- **Master:**
  - **LIVE**: desliga o lookahead de 2 ms (latência zero).
  - **Mix**: original/processado.
  - **Output**: nível final.
- As transições de ganho usam suavização em dois estágios (curvas em S): sem estalos nem "spikes".
- **Presets:** 25 de fábrica (Basic, Drums, Instruments, Mix & Master), também na lista de programas da DAW. Para salvar os seus, use "Save preset..." no menu. Eles ficam em `%APPDATA%\YourCompany\ShapeXpert\Presets`.

## Compilar manualmente

```
git clone --depth 1 --branch 8.0.4 https://github.com/juce-framework/JUCE.git JUCE
cmake -B build -A x64
cmake --build build --config Release
```

Testes offline: `cmake -B build -DSHAPEXPERT_BUILD_TESTS=ON` e rode `ShapeXpertTests`. Passe um caminho `.png` como argumento para salvar um print da interface.
