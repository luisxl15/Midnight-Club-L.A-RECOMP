@echo off
setlocal
title Midnight Club LA - Codegen

REM ===========================================================================
REM  PASSO 1 - Gera o codigo C++ a partir do XEX do jogo.
REM
REM  Usa o rexglue 0.9.0 do projeto PES 2017 (nao ha copia local do SDK).
REM  Na ronda que ficou boa levou 13 segundos e emitiu 30.009 funcoes em 64
REM  ficheiros. Se demorar muito mais, algo mudou nos hints.
REM ===========================================================================

REM  O SDK vem com o projeto, em rexglue-sdk\. Quem o tiver noutro sitio
REM  poe o caminho em REXSDK_DIR antes de correr isto.
if defined REXSDK_DIR (set REXSDK=%REXSDK_DIR%) else (set REXSDK=%~dp0rexglue-sdk)
if not exist "%REXSDK%\include\rex" set REXSDK=%~dp0..\rexglue-sdk
set REXGLUE=%REXSDK%\out\win-amd64\Release\rexglue.exe
cd /d "%~dp0"

if not exist "%REXGLUE%" (
  echo [ERRO] rexglue.exe nao encontrado:
  echo        %REXGLUE%
  echo        Constroi a ferramenta com "rexglue-sdk\build-tool.bat"
  pause & exit /b 1
)

if not exist "..\extracted\default.xex" (
  echo [ERRO] ..\extracted\default.xex nao existe. Extrai-o do ISO:
  echo   python tools\extract_xiso.py "..\C22167221459861C74BD18B65940C9DB.iso" --extract default.xex --out ..\extracted
  pause & exit /b 1
)

echo ===========================================================
echo  CODEGEN - Midnight Club: Los Angeles
echo  inicio : %TIME%
echo ===========================================================
echo.
if exist generated\default rmdir /s /q generated\default
mkdir generated\default

"%REXGLUE%" --log-level info codegen mcla_manifest.toml > codegen.log 2> codegen.err.log
set RC=%errorlevel%

echo ===========================================================
if not "%RC%"=="0" (
  echo  CODEGEN FALHOU  ^(codigo %RC%^)   fim: %TIME%
  echo ===========================================================
  echo.
  echo Os UnresolvedCall abaixo sao fronteiras de funcao que faltam. Para cada
  echo endereco corre:  python tools\xex_image.py ..\extracted\default.xex --sweep 0x...
  echo e mete a linha resultante em config\mcla_functions.toml.
  echo.
  powershell -NoProfile -Command "Select-String -Path 'codegen.err.log' -Pattern 'UnresolvedCall|not in any function|Total:|Failed:' | Select-Object -Last 15 | ForEach-Object { $_.Line }"
  pause & exit /b 1
)

echo  CODEGEN OK   fim: %TIME%
echo ===========================================================
for /f %%i in ('powershell -NoProfile -Command "(Get-ChildItem generated\default -Filter *.cpp).Count"') do echo  ficheiros gerados: %%i
echo.
echo A validar rotulos do codigo gerado...
python tools\check_generated_labels.py
if errorlevel 1 (
  echo [AVISO] ha hints que partem funcoes - ve a lista acima.
  pause & exit /b 1
)
echo.
echo Tudo pronto. Agora corre:  2-BUILD.bat
pause
