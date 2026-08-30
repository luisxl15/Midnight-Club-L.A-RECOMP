@echo off
REM Abre o launcher. O Electron vive em node_modules, por isso este ficheiro
REM tem de ficar ao lado dele.
cd /d "%~dp0"
if not exist "node_modules\electron\dist\electron.exe" (
  echo O Electron nao esta instalado. Corra:  npm install
  pause
  exit /b 1
)
start "" "node_modules\electron\dist\electron.exe" "%~dp0."
