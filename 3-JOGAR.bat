@echo off
setlocal
title Midnight Club LA Recomp

REM ===========================================================================
REM  PASSO 3 - Corre o jogo.
REM
REM  Os dados sao os do ISO extraidos para ..\game (montados como d: pelo VFS).
REM  As definicoes ficam em mclarecomp.toml, ao lado do exe; na primeira vez
REM  sao semeadas a partir de mclarecomp.default.toml (config\mcla.toml).
REM
REM  Teclas:
REM    F1  MENU DE DEFINICOES do jogo (o nosso: so o que interessa, em pt)
REM    F3  estatisticas de frame
REM    F4  definicoes cruas do SDK (todos os cvars, em ingles)
REM    F7  achievements
REM    F9  liga/desliga o teclado-como-comando (liberta o rato)
REM    `   consola
REM
REM  Teclado: o driver mnk do SDK emula um comando 360. Enquanto o menu F1
REM  estiver aberto, o mnk fica desligado sozinho para o rato funcionar.
REM ===========================================================================

cd /d "%~dp0"
set BDIR=out\build\win-amd64
set GAME=%~dp0..\game

if not exist "%BDIR%\Midnight Club L.A RECOMP.exe" (
  echo [ERRO] nao ha executavel. Corre primeiro o 2-BUILD.bat
  pause & exit /b 1
)
if not exist "%GAME%\default.xex" (
  echo [ERRO] faltam os dados do jogo em ..\game. Extrai-os do ISO:
  echo   python tools\extract_xiso.py "..\C22167221459861C74BD18B65940C9DB.iso" --extract-all --out ..\game
  pause & exit /b 1
)

"%BDIR%\Midnight Club L.A RECOMP.exe" --game_data_root "%GAME%" %*
