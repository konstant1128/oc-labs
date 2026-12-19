param([ValidateSet("all","worker","lab1","clean")][string]$Target="all")
$ErrorActionPreference="Stop"
$CXX="g++"; $STD="-std=c++17"
$FLAGS=@("-municode","-O2","-Wall","-Wextra","-pedantic")
$LDFLAGS=@("-static")

# Worker теперь включает pipe.cpp для доступа к NamedPipe
$WORKER_SRCS=@("worker/worker.cpp","lab1/core/pipe.cpp")
$WORKER_OUT="worker.exe"

# Lab1 включает все модули ядра: proc, pipe и gantt
$LAB1_SRCS=@(
    "lab1/main.cpp",
    "lab1/core/proc.cpp",
    "lab1/core/pipe.cpp",
    "lab1/core/gantt.cpp"  # ← Добавлено!
)
$LAB1_OUT="lab1.exe"

function Build-Worker { Write-Host "[BUILD] worker.exe" -ForegroundColor Cyan; & $CXX $STD $FLAGS $WORKER_SRCS -o $WORKER_OUT $LDFLAGS; if($LASTEXITCODE -ne 0){throw "Build worker failed"}; Write-Host "[OK] worker.exe" -ForegroundColor Green }
function Build-Lab1 { Write-Host "[BUILD] lab1.exe" -ForegroundColor Cyan; & $CXX $STD $FLAGS $LAB1_SRCS -o $LAB1_OUT $LDFLAGS; if($LASTEXITCODE -ne 0){throw "Build lab1 failed"}; Write-Host "[OK] lab1.exe" -ForegroundColor Green }
function Clean { Write-Host "[CLEAN]" -ForegroundColor Yellow; Remove-Item -Force -EA SilentlyContinue $WORKER_OUT,$LAB1_OUT; Write-Host "[OK] Cleaned" -ForegroundColor Green }
switch($Target){"worker"{Build-Worker}"lab1"{Build-Lab1}"clean"{Clean}default{Build-Worker;Build-Lab1}}