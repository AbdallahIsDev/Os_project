# Two-process synchronization proof: builds sync_test, launches A and B
# concurrently, twice back-to-back. Each run must exit 0 with 20 in-order
# received messages per process (validated inside sync_test.cpp).
param(
    [string]$Compiler = "C:\msys64\mingw64\bin\g++.exe",
    [int]$Count = 20,
    [int]$Runs = 2,
    [int]$TimeoutMs = 30000
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root "build"
New-Item -ItemType Directory -Force -Path $build | Out-Null
$env:PATH = "$(Split-Path $Compiler);$env:PATH"

$exe = Join-Path $build "sync_test.exe"
& $Compiler -std=c++17 -Wall -Wextra -mconsole -static `
    -I (Join-Path $root "common") -I (Join-Path $root "src/synchronization") `
    (Join-Path $root "tests/sync_test.cpp") `
    (Join-Path $root "src/synchronization/Synchronization.cpp") `
    -o $exe
if ($LASTEXITCODE -ne 0) { Write-Host "BUILD FAIL"; exit 1 }
Write-Host "built $exe"

foreach ($run in 1..$Runs) {
    $logA = Join-Path $build "sync_A.log"
    $logB = Join-Path $build "sync_B.log"
    Remove-Item $logA, $logB -ErrorAction SilentlyContinue
    $gate = Join-Path $build "start_gate.txt"
    Remove-Item $gate -ErrorAction SilentlyContinue
    # NOTE: no -NoNewWindow: on Windows PowerShell 5.1 it loses the exit code.
    # Both processes wait on the gate file, then race CreateFileMapping together.
    $pA = Start-Process $exe -ArgumentList @("A", $logA, $Count, $gate) -PassThru
    $pB = Start-Process $exe -ArgumentList @("B", $logB, $Count, $gate) -PassThru
    Set-Content $gate "go"
    $doneA = $pA.WaitForExit($TimeoutMs)
    $doneB = $pB.WaitForExit($TimeoutMs)
    if (-not $doneA -or -not $doneB) {
        foreach ($p in @($pA, $pB)) { if (-not $p.HasExited) { $p.Kill() } }
        Write-Host "run $run TIMEOUT (both killed; a surviving peer would poison the next run)"
        exit 1
    }
    $pA.WaitForExit() | Out-Null; $pB.WaitForExit() | Out-Null # populate ExitCode
    Write-Host "run $run exit codes A=$($pA.ExitCode) B=$($pB.ExitCode)"
    if ($pA.ExitCode -ne 0 -or $pB.ExitCode -ne 0) { Write-Host "run $run FAIL (exit code)"; exit 1 }
    foreach ($pair in @(@($logA, "A"), @($logB, "B"))) {
        $lines = @(Get-Content $pair[0])
        $bad = @($lines | Where-Object { $_ -notmatch "OK$" }).Count
        $firstOk = $lines[0] -match "^recv seq=0 "
        $lastOk  = $lines[-1] -match "^recv seq=$($Count - 1) "
        Write-Host "run $run $($pair[1]) lines=$($lines.Count) bad=$bad first=$firstOk last=$lastOk"
        if ($lines.Count -ne $Count -or $bad -ne 0 -or -not $firstOk -or -not $lastOk) {
            Write-Host "run $run FAIL (log check $($pair[1]))"; exit 1
        }
    }
}
Write-Host "SYNC TEST PASS"
exit 0
