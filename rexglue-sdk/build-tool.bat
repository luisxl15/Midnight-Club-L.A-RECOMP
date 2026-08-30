@echo off
REM Build only the rexglue codegen tool from the v0.9.0 SDK (host executable).
REM Same toolchain gymnastics as the PES project: native CMake must precede the
REM MSYS2 one, vswhere must be on PATH, and CMake 4 needs the policy floor.

REM O vcvars e procurado onde o Visual Studio costuma ficar. Se o teu estiver
REM noutro sitio, poe VCVARS a apontar para o vcvars64.bat antes de correr.
set PATH=C:\Program Files (x86)\Microsoft Visual Studio\Installer;%PATH%
if not defined VCVARS set VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat
if not exist "%VCVARS%" set VCVARS=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat
if not exist "%VCVARS%" set VCVARS=C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat
if not exist "%VCVARS%" ( echo [ERRO] nao achei o vcvars64.bat. Poe VCVARS a apontar para ele. & exit /b 1 )
call "%VCVARS%" >nul
set PATH=C:\Program Files\CMake\bin;C:\Program Files\LLVM\bin;%PATH%

cd /d "%~dp0"

if not defined INCLUDE ( echo [ERRO] vcvars nao definiu INCLUDE & exit /b 1 )

echo === CONFIGURE (win-amd64, Release) ===
cmake --preset win-amd64 -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_C_FLAGS="-msse4.1" -DCMAKE_CXX_FLAGS="-msse4.1"
if errorlevel 1 ( echo [ERRO] configure falhou & exit /b 1 )

echo === BUILD rexglue (Release, jobs=4) ===
REM Ninja Multi-Config: MUST pass --config Release or it builds Debug (slow).
cmake --build out/build/win-amd64 --config Release --target rexglue --parallel 4
echo EXITCODE=%errorlevel%
exit /b %errorlevel%
