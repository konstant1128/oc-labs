@echo off
rem ============================================================
rem  Сборка memlab — MinGW-w64, x64
rem  Использование:  build        — собрать
rem                  build run    — собрать и запустить
rem ============================================================
setlocal

set CXX=g++
set CXXFLAGS=-std=c++17 -Wall -Wextra -m64 -g -finput-charset=UTF-8 -fexec-charset=UTF-8
set LDFLAGS=-lpsapi
set SRC=src\main.cpp src\mem.cpp src\proc.cpp src\exc.cpp src\report.cpp
set OUT=memlab.exe

where %CXX% >nul 2>nul
if errorlevel 1 (
    echo [build] %CXX% не найден в PATH — нужен MinGW-w64
    exit /b 1
)

echo [build] %CXX% %CXXFLAGS%
%CXX% %CXXFLAGS% %SRC% -o %OUT% %LDFLAGS%

if errorlevel 1 (
    echo [build] FAILED
    exit /b 1
)

echo [build] OK: %OUT%

if "%~1"=="run" %OUT%

endlocal