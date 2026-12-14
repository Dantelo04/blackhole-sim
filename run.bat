@echo off
rem ======================================================================
rem  Black Hole Simulator - one-click build & run for Windows
rem  Needs: Visual Studio 2022 (or newer) with "Desktop development with C++".
rem  First run compiles everything (about 1 minute); later runs start at once.
rem  Usage:  run.bat            build (if needed) and start
rem          run.bat clean      delete the build folder and rebuild from scratch
rem ======================================================================
setlocal EnableDelayedExpansion
title Black Hole Simulator
cd /d "%~dp0"

if /i "%~1"=="clean" (
    echo Removing old build folder...
    rmdir /s /q build 2>nul
    shift
)

rem ---- 1. Find CMake: on PATH, otherwise the copy that ships with Visual Studio
set "CMAKE=cmake"
where cmake >nul 2>nul
if not errorlevel 1 goto have_cmake

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto no_vs
set "VSDIR="
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR goto no_vs
set "CMAKE=%VSDIR%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not exist "%CMAKE%" goto no_cmake

:have_cmake
echo Using CMake: "%CMAKE%"

rem ---- 2. Configure once (CMake picks the newest Visual Studio it finds)
if exist "build\CMakeCache.txt" goto build
echo.
echo === Configuring (first run only) ===
"%CMAKE%" -S . -B build -A x64
if errorlevel 1 goto failed

rem ---- 3. Build (incremental, takes seconds after the first time)
:build
echo.
echo === Building ===
"%CMAKE%" --build build --config Release --parallel
if errorlevel 1 goto failed

rem ---- 4. Run
set "EXE=build\Release\BlackHoleSim.exe"
if not exist "%EXE%" goto failed
echo.
echo === Starting Black Hole Simulator ===
echo (Close the simulator window to exit. Press F1 inside for help.)
pushd "build\Release"
BlackHoleSim.exe %1 %2 %3 %4 %5 %6 %7 %8 %9
set "RC=%ERRORLEVEL%"
popd
if not "%RC%"=="0" (
    echo.
    echo The simulator exited with an error ^(code %RC%^). See the messages above.
    echo Tip: update your NVIDIA driver - OpenGL 4.3 or newer is required.
    pause
)
exit /b %RC%

:no_vs
echo.
echo ERROR: Visual Studio with C++ support was not found.
echo Install "Visual Studio 2022 Community" from https://visualstudio.microsoft.com/
echo and tick the workload "Desktop development with C++", then run this file again.
pause
exit /b 1

:no_cmake
echo.
echo ERROR: Visual Studio was found but its CMake component is missing.
echo Open "Visual Studio Installer" ^> Modify ^> Individual components ^> tick
echo "C++ CMake tools for Windows", then run this file again.
pause
exit /b 1

:failed
echo.
echo BUILD FAILED - see the messages above.
echo If you recently updated Visual Studio, try:  run.bat clean
pause
exit /b 1
