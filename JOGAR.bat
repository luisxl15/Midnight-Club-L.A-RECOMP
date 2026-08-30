@echo off
REM Abre o launcher. O -ExecutionPolicy Bypass e preciso porque o Windows nao
REM deixa correr scripts baixados da internet sem isso, e -WindowStyle Hidden
REM evita a janela preta do console atras do launcher.
start "" powershell -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "%~dp0launcher\launcher.ps1"
