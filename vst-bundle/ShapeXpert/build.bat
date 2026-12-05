@echo off
setlocal
cd /d "%~dp0"
title ShapeXpert - build 1.0.0

echo.
echo ==== ShapeXpert 1.0.0 - compilacao e instalador ====
echo.

rem ---------------------------------------------------------------- Visual Studio
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo [ERRO] Visual Studio nao encontrado.
    echo        Instale o Visual Studio Community em https://visualstudio.microsoft.com
    echo        marcando "Desenvolvimento para desktop com C++".
    goto :fail
)

rem ---------------------------------------------------------------- CMake
rem Usa o CMake do PATH, depois o instalado em Program Files, depois o que vem no Visual Studio.
set "CMAKE="
where cmake >nul 2>nul
if not errorlevel 1 set "CMAKE=cmake"
if not defined CMAKE if exist "%ProgramFiles%\CMake\bin\cmake.exe" set "CMAKE=%ProgramFiles%\CMake\bin\cmake.exe"
if not defined CMAKE for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -find Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`) do set "CMAKE=%%i"
if not defined CMAKE (
    echo [ERRO] CMake nao encontrado.
    echo        Abra o "Visual Studio Installer", clique em Modificar e confirme que
    echo        "Ferramentas CMake do C++ para Windows" esta marcado. Ou instale em https://cmake.org/download
    goto :fail
)
echo CMake: %CMAKE%

rem ---------------------------------------------------------------- JUCE
if exist "JUCE\CMakeLists.txt" (
    echo [1/4] JUCE ja presente.
    goto :juce_ok
)
if exist "JUCE" rmdir /s /q "JUCE"
if exist "..\PhaseXpert\JUCE\CMakeLists.txt" (
    echo [1/4] Copiando JUCE da pasta do PhaseXpert...
    xcopy /e /i /q "..\PhaseXpert\JUCE" "JUCE" >nul
    if exist "JUCE\CMakeLists.txt" goto :juce_ok
)

where git >nul 2>nul
if errorlevel 1 goto :juce_zip
echo [1/4] Baixando JUCE 8.0.4 com Git...
git clone --depth 1 --branch 8.0.4 https://github.com/juce-framework/JUCE.git JUCE
if exist "JUCE\CMakeLists.txt" goto :juce_ok
if exist "JUCE" rmdir /s /q "JUCE"

:juce_zip
echo [1/4] Baixando JUCE 8.0.4 (zip, sem Git) - pode levar alguns minutos...
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$ErrorActionPreference='Stop'; $ProgressPreference='SilentlyContinue';" ^
  "[Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12;" ^
  "if (Test-Path 'JUCE-8.0.4') { Remove-Item 'JUCE-8.0.4' -Recurse -Force };" ^
  "Invoke-WebRequest -Uri 'https://github.com/juce-framework/JUCE/archive/refs/tags/8.0.4.zip' -OutFile 'juce.zip';" ^
  "Expand-Archive -Path 'juce.zip' -DestinationPath '.' -Force;" ^
  "Rename-Item 'JUCE-8.0.4' 'JUCE'; Remove-Item 'juce.zip'"
if not exist "JUCE\CMakeLists.txt" (
    echo [ERRO] Nao foi possivel baixar o JUCE. Verifique a internet ou antivirus/firewall.
    goto :fail
)

:juce_ok
rem ---------------------------------------------------------------- build
echo [2/4] Configurando o projeto...
"%CMAKE%" -B build -A x64
if errorlevel 1 (
    echo [ERRO] Falha ao configurar. Confira o workload "Desenvolvimento para desktop com C++".
    goto :fail
)

echo [3/4] Compilando o VST3 (Release) - a primeira vez demora alguns minutos...
rem Compila com pouca paralelizacao: os arquivos do JUCE sao grandes e, com
rem muitos processos ao mesmo tempo, o compilador pode ficar sem memoria (erro D8040).
"%CMAKE%" --build build --config Release --target ShapeXpert_VST3 -- /m:1 /p:CL_MPCount=2
if not errorlevel 1 goto :built
echo.
echo [AVISO] O compilador falhou. Tentando de novo, um arquivo por vez...
"%CMAKE%" --build build --config Release --target ShapeXpert_VST3 -- /m:1 /p:CL_MPCount=1
if errorlevel 1 goto :fail
:built

if not exist "build\ShapeXpert_artefacts\Release\VST3\ShapeXpert.vst3" (
    echo [ERRO] O VST3 nao foi gerado.
    goto :fail
)

rem ---------------------------------------------------------------- instalador
echo [4/4] Gerando o instalador...
set "ISCC=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" set "ISCC=%ProgramFiles%\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" set "ISCC=%LocalAppData%\Programs\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" (
    echo [AVISO] Inno Setup 6 nao encontrado. O plugin ja esta pronto em:
    echo         build\ShapeXpert_artefacts\Release\VST3\ShapeXpert.vst3
    echo         Instale o Inno Setup em https://jrsoftware.org/isdl.php e rode este arquivo de novo.
    goto :done
)
"%ISCC%" /Q "installer\ShapeXpert.iss"
if errorlevel 1 goto :fail

echo.
echo ==== PRONTO ====
echo Instalador: dist\ShapeXpert-Setup-1.0.0.exe
start "" explorer "%~dp0dist"
goto :done

:fail
echo.
echo ==== A compilacao parou com erro. Copie as mensagens acima e me envie. ====
pause
exit /b 1

:done
echo.
pause
exit /b 0
