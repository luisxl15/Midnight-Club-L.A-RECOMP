@echo off
setlocal
title Midnight Club LA - Patches

REM ===========================================================================
REM  PASSO 0 - Aplica os patches do Xenia Canary ao XEX.
REM
REM  Tem de correr ANTES do codegen: os patches sao escritas a CODIGO, e num
REM  recomp estatico so conta o que o tradutor ve. Mudar o
REM  config\mcla_patches_enabled.txt obriga a repetir 0, 1 e 2.
REM ===========================================================================

cd /d "%~dp0"
set PATCHES=..\patches\mcla_ce_xenia.patch.toml
set LOCAL=..\patches\mcla_local.patch.toml

if not exist "%PATCHES%" (
  echo [ERRO] falta %PATCHES%. Descarrega-o com:
  echo   curl -L -o "%PATCHES%" "https://raw.githubusercontent.com/xenia-canary/game-patches/main/patches/545407F8%%20-%%20Midnight%%20Club%%20Los%%20Angeles%%20(Complete%%20Edition).patch.toml"
  pause & exit /b 1
)

python tools\apply_patches.py ..\extracted\default.xex "%PATCHES%" ^
  --enabled-from config\mcla_patches_enabled.txt ^
  --out ..\extracted\default.patched.xex
if errorlevel 1 ( pause & exit /b 1 )

echo.
echo Agora corre:  1-CODEGEN.bat
pause
