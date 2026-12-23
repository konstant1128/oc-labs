@echo off
rem ============================================================
rem  Architecture guard (lab manual, section 5).
rem  HANDLE-based WinAPI is allowed only in dev/io/spool and in
rem  the device project.
rem
rem  The checker looks for USAGE PATTERNS, not mere mentions:
rem    "FuncName("  - an actual API call
rem    "HANDLE "    - a handle type declaration
rem  so API names inside comments or help strings pass cleanly.
rem ============================================================
setlocal
cd /d "%~dp0.."
set "BAD=0"

for %%f in (devlab\include\*.h common\*.h devlab\src\main.cpp devlab\src\cli.cpp devlab\src\report.cpp common\*.cpp) do (
    if exist "%%f" (
        for %%K in ("HANDLE " "CreateFile(" "ReadFile(" "WriteFile(" "CreateNamedPipe(" "ConnectNamedPipe(" "PeekNamedPipe(" "WaitForSingleObject(" "WaitForMultipleObjects(" "GetOverlappedResult(" "CreateEvent(" "CloseHandle(" "OVERLAPPED ") do (
            findstr /c:"%%~K" "%%f" >nul 2>nul
            if not errorlevel 1 (
                echo [ARCH] %%f contains "%%~K" - move handle work into dev/io/spool
                set "BAD=1"
            )
        )
    )
)

if "%BAD%"=="1" exit /b 1
echo [ARCH] OK: handles are isolated in io/dev/spool
exit /b 0