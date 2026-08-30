@echo off
setlocal
title Midnight Club LA - Build

REM ===========================================================================
REM  PASSO 2 - Compila o Midnight Club L.A RECOMP.exe a partir do codigo gerado.
REM
REM  4 processos em paralelo de proposito: a maquina tem 8 GB de RAM e cada
REM  ficheiro gerado sao ~2 MB de C++, com o clang a gastar 1-2 GB por
REM  processo. Com mais jobs fica sem memoria. Passa outro numero se quiseres:
REM      2-BUILD.bat 6
REM
REM  Notas de ambiente (herdadas do PES 2017 e do GH3, mesmo SDK 0.9.0):
REM   - o CMake nativo tem de vir antes do MSYS2/devkitPro no PATH;
REM   - o vcvars64 precisa do vswhere.exe no PATH;
REM   - CMake 4 precisa de -DCMAKE_POLICY_VERSION_MINIMUM=3.5 para os
REM     thirdparty antigos do SDK;
REM   - -msse4.1 e obrigatorio (o SDK usa intrinsecos SSSE3 e o clang exige a
REM     flag, ao contrario do MSVC).
REM ===========================================================================

cd /d "%~dp0"

set VSWHERE_DIR=C:\Program Files (x86)\Microsoft Visual Studio\Installer
set VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat
set CMAKE_BIN=C:\Program Files\CMake\bin
set LLVM_BIN=C:\Program Files\LLVM\bin
REM  O ninja vem do PATH. Se estiver noutro sitio, poe NINJA_BIN antes.
if not defined NINJA_BIN for %%N in (ninja.exe) do set NINJA_BIN=%%~dp$PATH:N
REM  O SDK vem com o projeto, em rexglue-sdk\. Quem o tiver noutro sitio

REM  poe o caminho em REXSDK_DIR antes de correr isto.

if defined REXSDK_DIR (set REXSDK=%REXSDK_DIR%) else (set REXSDK=%~dp0rexglue-sdk)

if not exist "%REXSDK%\include\rex" set REXSDK=%~dp0..\rexglue-sdk
set BDIR=out/build/win-amd64
set JOBS=%1
if "%JOBS%"=="" set JOBS=4

if not exist generated\default\sources.cmake (
  echo [ERRO] nao ha codigo gerado. Corre primeiro o 1-CODEGEN.bat
  pause & exit /b 1
)

set PATH=%VSWHERE_DIR%;%PATH%
call "%VCVARS%" >nul
set PATH=%CMAKE_BIN%;%LLVM_BIN%;%NINJA_BIN%;%PATH%
if not defined INCLUDE (
  echo [ERRO] o vcvars64 nao configurou o ambiente MSVC.
  pause & exit /b 1
)

echo ===========================================================
echo  BUILD - Midnight Club: Los Angeles      jobs: %JOBS%
echo  inicio : %TIME%
echo ===========================================================
echo.
echo [1/2] configure...
REM  O FidelityFX (FSR) e opcional: sem ele o build passa, so fica sem FSR.
REM  Poe FIDELITYFX_DIR a apontar para o SDK se o tiveres.
set OPCAO_FFX=
if defined FIDELITYFX_DIR set OPCAO_FFX=-DREXGLUE_FIDELITYFX_SOURCE_DIR="%FIDELITYFX_DIR%"
cmake -S . -B %BDIR% -G Ninja ^
  -DCMAKE_BUILD_TYPE=Release ^
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ ^
  -DREXSDK_DIR="%REXSDK%" ^

  %OPCAO_FFX% ^
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 ^
  -DCMAKE_C_FLAGS="-msse4.1" -DCMAKE_CXX_FLAGS="-msse4.1" ^
  -DCMAKE_EXE_LINKER_FLAGS="-Wl,/MAP:mcla.map" > build.log 2>&1
if errorlevel 1 (
  echo [ERRO] configure falhou:
  powershell -NoProfile -Command "Get-Content build.log -Tail 20"
  pause & exit /b 1
)

echo [2/2] a compilar (podes minimizar esta janela)...
echo.
cmake --build %BDIR% --target mcla --parallel %JOBS% >> build.log 2>&1
set RC=%errorlevel%

echo ===========================================================
if not "%RC%"=="0" (
  echo  BUILD FALHOU  ^(codigo %RC%^)   fim: %TIME%
  echo ===========================================================
  powershell -NoProfile -Command "Select-String -Path 'build.log' -Pattern 'error:|FAILED:' | Select-Object -First 10 | ForEach-Object { $_.Line }"
  pause & exit /b 1
)

echo  BUILD OK   fim: %TIME%
echo ===========================================================
copy /y config\mcla.toml %BDIR%\mclarecomp.default.toml >nul
powershell -NoProfile -Command "$f=Get-Item '%BDIR%/Midnight Club L.A RECOMP.exe'; 'tamanho: {0:N1} MB' -f ($f.Length/1MB)"
echo.
echo Tudo pronto. Agora corre:  3-JOGAR.bat
pause
