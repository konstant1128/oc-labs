@echo off
rem Test file for step 4: 256 MiB (manual range: 256 - 512 MiB)

cd /d "%~dp0.."
if not exist data mkdir data
if not exist out mkdir out
if exist data\big.bin (
    echo [OK] data\big.bin already exists
    exit /b 0
)
fsutil file createnew data\big.bin 268435456
if errorlevel 1 (
    echo [FAIL] cannot create data\big.bin
    exit /b 1
)
echo [OK] data\big.bin: 256 MiB
exit /b 0