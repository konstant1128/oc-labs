@echo off
rem ============================================================
rem  build.bat [release|debug]
rem  Builds device.exe and devlab.exe with MinGW-w64 g++.
rem  IMPORTANT: keep all .bat files ASCII-only. Cyrillic text
rem  plus chcp inside a batch file corrupts cmd.exe parsing.
rem ============================================================
setlocal
cd /d "%~dp0"
set "ROOT=%CD%"

set "MODE=%~1"
if "%MODE%"=="" set "MODE=release"
set "OPT="
if /i "%MODE%"=="release" set "OPT=-O2"
if /i "%MODE%"=="debug"   set "OPT=-O0 -DDEVLAB_DEBUG"
if not defined OPT (
    echo [ERROR] Unknown mode "%MODE%". Usage: build.bat [release^|debug]
    exit /b 1
)

call tools\env.bat
if errorlevel 1 goto :fail

set "DEFS=-DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00"
set "WARN=-Wall -Wextra -Wpedantic"
set "CXXFLAGS=-std=c++17 %OPT% -g %WARN% %DEFS% -finput-charset=UTF-8 -fexec-charset=UTF-8"
set "LDFLAGS=-municode -static -static-libgcc -static-libstdc++ -lwinmm"

call :build_proj device
if errorlevel 1 goto :fail
call :build_proj devlab
if errorlevel 1 goto :fail

call tools\check_arch.bat
if errorlevel 1 goto :fail

echo.
echo [OK] build\bin\device.exe  build\bin\devlab.exe
exit /b 0

rem ------------------------------------------------------------
:build_proj
set "PROJ=%~1"
set "SRC=%ROOT%\%PROJ%\src"
set "OBJ=%ROOT%\build\obj\%PROJ%\%MODE%"
set "BIN=%ROOT%\build\bin"
set INC=-I"%ROOT%\%PROJ%\include" -I"%ROOT%\common"
if not exist "%OBJ%" mkdir "%OBJ%"
if not exist "%BIN%" mkdir "%BIN%"
echo.
echo === %PROJ% [%MODE%] ===
set "OBJS="
for %%f in ("%SRC%\*.cpp") do (
    echo   [CXX] %%~nxf
    %CXX% %CXXFLAGS% %INC% -c "%%f" -o "%OBJ%\%%~nf.o"
    if errorlevel 1 goto :fail
    call :add_obj "%OBJ%\%%~nf.o"
)
for %%f in ("%ROOT%\common\*.cpp") do (
    echo   [CXX] common\%%~nxf
    %CXX% %CXXFLAGS% %INC% -c "%%f" -o "%OBJ%\common_%%~nf.o"
    if errorlevel 1 goto :fail
    call :add_obj "%OBJ%\common_%%~nf.o"
)
echo   [LD ] %PROJ%.exe
%CXX% %CXXFLAGS% %OBJS% -o "%BIN%\%PROJ%.exe" %LDFLAGS%
if errorlevel 1 goto :fail
exit /b 0

rem Subroutine trick: each "call" is a fresh parse context,
rem so %OBJS% expands up-to-date without delayed expansion.
:add_obj
set "OBJS=%OBJS% "%~1""
exit /b 0

:fail
echo.
echo [FAIL] Build aborted.
exit /b 1