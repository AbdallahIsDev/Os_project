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

cmake -S $root -B $build -G Ninja -DCMAKE_CXX_COMPILER=$Compiler | Out-Null
if ($LASTEXITCODE -ne 0) { Write-Host "CMAKE FAIL"; exit 1 }
cmake --build $build | Out-Null
if ($LASTEXITCODE -ne 0) { Write-Host "BUILD FAIL"; exit 1 }
Write-Host "built"

$serverExe = Join-Path $build "socket_server.exe"
$clientExe = Join-Path $build "socket_client_test.exe"

foreach ($run in 1..$Runs) {
    $server = Start-Process $serverExe -PassThru -WindowStyle Hidden
    try {
        Start-Sleep -Seconds 1
        $pA = Start-Process $clientExe -ArgumentList @("A") -PassThru
        $pB = Start-Process $clientExe -ArgumentList @("B") -PassThru
        $doneA = $pA.WaitForExit($TimeoutMs)
        $doneB = $pB.WaitForExit($TimeoutMs)
        if (-not $doneA -or -not $doneB) {
            foreach ($p in @($pA, $pB)) { if (-not $p.HasExited) { $p.Kill() } }
            Write-Host "run $run TIMEOUT"; exit 1
        }
        $pA.WaitForExit() | Out-Null; $pB.WaitForExit() | Out-Null
        Write-Host "run $run exit codes A=$($pA.ExitCode) B=$($pB.ExitCode)"
        if ($pA.ExitCode -ne 0 -or $pB.ExitCode -ne 0) { Write-Host "run $run FAIL"; exit 1 }
    } finally {
        if (-not $server.HasExited) { $server.Kill() }
        Start-Sleep -Milliseconds 500
    }
}
Write-Host "SOCKET TEST PASS"
exit 0
