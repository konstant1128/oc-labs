@echo off
rem Unified MinGW-w64 toolchain setup. Called from build.bat.
rem No setlocal here on purpose: PATH and CXX must reach the caller.

if not defined MINGW_DIR (
    for %%G in ("C:\msys64\mingw64" "C:\mingw64" "C:\winlibs\mingw64" "C:\MinGW") do (
        if exist "%%~G\bin\g++.exe" set "MINGW_DIR=%%~G"
    )
)

if defined MINGW_DIR if exist "%MINGW_DIR%\bin\g++.exe" set "PATH=%MINGW_DIR%\bin;%PATH%"

where g++ >nul 2>nul
if errorlevel 1 (
    echo [ERROR] g++ not found. Install MinGW-w64 or set MINGW_DIR in tools\env.bat
    exit /b 1
)

where gdb >nul 2>nul
if errorlevel 1 echo [WARN] gdb not found - VS Code debugging unavailable

set "CXX=g++"
exit /b 0