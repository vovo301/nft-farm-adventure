# Notas para a retomada (sábado)

## Ajustes pedidos
- **ShapeXpert, gráfico do envelope de cada banda:** o primeiro degrau (antes do ataque) precisa começar mais baixo,
  subindo de baixo até o pico do Attack, em vez de sair da linha de 0 dB.
- **ShapeXpert, transientes muito pontudos ("spikes"):** suavizar o formato do ataque, com subida e entrada no
  patamar arredondadas em vez de quinas, no gráfico e, se fizer sentido, também na curva de ganho aplicada ao áudio.

## Falta fazer
- ShapeXpert: PluginProcessor.cpp e editor (interface).
- DriveXpert completo (processador, editor, presets).
- CMakeLists, build.bat, instalador Inno Setup e README de cada um (mesmo padrão do PhaseXpert).
- Compilar com JUCE 8.0.4, testes offline e prints reais da interface.
