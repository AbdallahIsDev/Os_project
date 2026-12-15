# Socket end-to-end proof: real server (Person 3) + two real clients (Person 4).
# Builds with CMake, starts socket_server on port 5000, runs client A and B.
# Expected: SOCKET TEST PASS. Run from the repo root; MinGW g++ must be on PATH
# or edit $Compiler below.
param(
    [string]$Compiler = "C:\msys64\mingw64\bin\g++.exe",
    [int]$Runs = 2,
    [int]$TimeoutMs = 15000
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root "build"
$env:PATH = "$(Split-Path $Compiler);$env:PATH"

$cCompiler = Join-Path (Split-Path $Compiler) "gcc.exe"
cmake -S $root -B $build -G Ninja "-DCMAKE_CXX_COMPILER=$Compiler" "-DCMAKE_C_COMPILER=$cCompiler" | Out-Null
if ($LASTEXITCODE -ne 0) { Write-Host "CMAKE FAIL"; exit 1 }
cmake --build $build | Out-Null
if ($LASTEXITCODE -ne 0) { Write-Host "BUILD FAIL"; exit 1 }
Write-Host "built"

$serverExe = Join-Path $build "socket_server.exe"
$clientExe = Join-Path $build "socket_client_test.exe"

foreach ($run in 1..$Runs) {
    $server = Start-Process $serverExe -PassThru -WindowStyle Hidden -RedirectStandardOutput (Join-Path $build "server_out.txt") -RedirectStandardError (Join-Path $build "server_err.txt")
    try {
        # wait until the server is actually listening (port probe, no connect:
        # a connect probe is accepted as a phantom client and stalls the test)
        $ready = $false
        for ($i = 0; $i -lt 50 -and -not $ready; $i++) {
            $ready = (Test-NetConnection -ComputerName 127.0.0.1 -Port 5000 -WarningAction SilentlyContinue -InformationLevel Quiet)
            if (-not $ready) { Start-Sleep -Milliseconds 200 }
        }
        if (-not $ready) { Write-Host "run $run server never listened"; exit 1 }
        Start-Sleep -Milliseconds 300
        # B first: B blocks waiting for A's line, so A must connect and send
        # only after B is registered on the server (avoid forward-to-nobody).
        $pB = Start-Process $clientExe -ArgumentList @("B") -PassThru -RedirectStandardOutput (Join-Path $build "client_B.txt") -RedirectStandardError (Join-Path $build "client_B_err.txt")
        Start-Sleep -Seconds 2
        $pA = Start-Process $clientExe -ArgumentList @("A") -PassThru -RedirectStandardOutput (Join-Path $build "client_A.txt") -RedirectStandardError (Join-Path $build "client_A_err.txt")
        $doneA = $pA.WaitForExit($TimeoutMs)
        $doneB = $pB.WaitForExit($TimeoutMs)
        if (-not $doneA -or -not $doneB) {
            foreach ($p in @($pA, $pB)) { if (-not $p.HasExited) { $p.Kill() } }
            Write-Host "run $run TIMEOUT"; exit 1
        }
        # populate ExitCode, then read it via the process object
        $pA.WaitForExit() | Out-Null; $pB.WaitForExit() | Out-Null
        Write-Host "run $run exit codes A=$($pA.ExitCode) B=$($pB.ExitCode)"
        $logA = Get-Content (Join-Path $build "client_A.txt") -Raw
        $logB = Get-Content (Join-Path $build "client_B.txt") -Raw
        if ($logA -notmatch "DONE failures=0" -or $logB -notmatch "DONE failures=0") { Write-Host "run $run FAIL (client logs)"; exit 1 }
    } finally {
        if (-not $server.HasExited) { $server.Kill() }
        Start-Sleep -Milliseconds 500
    }
}
Write-Host "SOCKET TEST PASS"
exit 0
