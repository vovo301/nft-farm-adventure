# DriveXpert 1.0.0

Saturador multibanda (4 bandas) com 5 tipos de saturação por banda. JUCE 8, VST3. Mesmo visual do PhaseXpert e do SpectraXpert.

## Gerar o instalador no Windows

1. Visual Studio Community com "Desenvolvimento para desktop com C++" e Inno Setup 6 (os mesmos do PhaseXpert).
2. Coloque esta pasta ao lado da pasta `PhaseXpert`: o `build.bat` copia o JUCE de lá.
3. Dê dois cliques em `build.bat`. O instalador sai em `dist\DriveXpert-Setup-1.0.0.exe`.

## Controles

- **Crossover/Spectrum:** espectro da saída com as 4 bandas. Arraste as linhas para mudar as divisões (duplo clique volta ao padrão).
- **Por banda:**
  - **Tipo:**
    - **TAPE**: suave, com leve corte de agudos.
    - **TUBE**: quente e assimétrico (harmônicos pares).
    - **DIST**: joelho duro, agressivo.
    - **AMP**: dois estágios, crunch.
    - **DEC**: redução de bits e de taxa de amostragem.
  - **Drive** (0 a 36 dB), com a curva de transferência desenhada acima.
  - **Gate**: silencia a banda abaixo do nível escolhido, antes de saturar.
  - **Width**: 0 % é mono, 200 % é extra largo.
  - **Pan**, **Mix** (original/saturado da banda) e **Out**.
  - **S/M/B**: solo, mute e bypass.
  - Medidores IN/OUT da banda.
- **Master:**
  - **Oversampling** OFF, 2X ou 4X (menos aliasing; a latência é informada à DAW).
  - **Auto Gain**: mantém o volume de cada banda enquanto você aumenta o Drive.
  - **Mix** e **Output**.
- **Presets:** 22 de fábrica (Basic, Mix & Master, Drums, Bass, Vocals, Guitars & Synths, Stereo & FX), também na lista de programas da DAW. Os seus ficam em `%APPDATA%\YourCompany\DriveXpert\Presets`.

## Compilar manualmente

```
git clone --depth 1 --branch 8.0.4 https://github.com/juce-framework/JUCE.git JUCE
cmake -B build -A x64
cmake --build build --config Release
```

Testes offline: `cmake -B build -DDRIVEXPERT_BUILD_TESTS=ON` e rode `DriveXpertTests`.
