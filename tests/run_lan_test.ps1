# Cross-interface socket proof: real server on 0.0.0.0:5000, client A joins via
# 127.0.0.1 (what the Host GUI does) and client B joins via this PC's real LAN
# address (what the other PC does). Both directions must deliver.
# Run from the repo root:  powershell -File tests\run_lan_test.ps1
param(
    [string]$Compiler = "C:\msys64\mingw64\bin\g++.exe",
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

# Real LAN address: IPv4 of an adapter that has a default gateway, preferring
# physical adapters over virtual ones.
$iface = Get-NetIPConfiguration |
    Where-Object { $_.IPv4DefaultGateway -and $_.IPv4Address } |
    Sort-Object { if ($_.InterfaceAlias -match 'vEthernet|Tailscale|VirtualBox|VMware|WSL|Loopback|ZeroTier') { 1 } else { 0 } } |
    Select-Object -First 1
if (-not $iface) { Write-Host "LAN TEST SKIP: no adapter with a default gateway"; exit 2 }
$lanIp = $iface.IPv4Address[0].IPAddress
Write-Host "LAN address under test: $lanIp ($($iface.InterfaceAlias))"

$serverExe = Join-Path $build "socket_server.exe"
$clientExe = Join-Path $build "socket_client_test.exe"

$server = Start-Process $serverExe -PassThru -WindowStyle Hidden -RedirectStandardOutput (Join-Path $build "lan_server_out.txt") -RedirectStandardError (Join-Path $build "lan_server_err.txt")
try {
    $ready = $false
    for ($i = 0; $i -lt 50 -and -not $ready; $i++) {
        $ready = (Test-NetConnection -ComputerName 127.0.0.1 -Port 5000 -WarningAction SilentlyContinue -InformationLevel Quiet)
        if (-not $ready) { Start-Sleep -Milliseconds 200 }
    }
    if (-not $ready) { Write-Host "LAN TEST FAIL: server never listened"; exit 1 }
    Start-Sleep -Milliseconds 500

    # B (the "other PC" path) waits for A's line; A connects and sends first.
    $pB = Start-Process $clientExe -ArgumentList @("B", $lanIp, "5000") -PassThru -RedirectStandardOutput (Join-Path $build "lan_client_B.txt") -RedirectStandardError (Join-Path $build "lan_client_B_err.txt")
    Start-Sleep -Seconds 2
    $pA = Start-Process $clientExe -ArgumentList @("A", "127.0.0.1", "5000") -PassThru -RedirectStandardOutput (Join-Path $build "lan_client_A.txt") -RedirectStandardError (Join-Path $build "lan_client_A_err.txt")
    $doneA = $pA.WaitForExit($TimeoutMs)
    $doneB = $pB.WaitForExit($TimeoutMs)
    if (-not $doneA -or -not $doneB) {
        foreach ($p in @($pA, $pB)) { if (-not $p.HasExited) { $p.Kill() } }
        Write-Host "LAN TEST FAIL: TIMEOUT"
        exit 1
    }
    $pA.WaitForExit() | Out-Null; $pB.WaitForExit() | Out-Null
    $logA = Get-Content (Join-Path $build "lan_client_A.txt") -Raw
    $logB = Get-Content (Join-Path $build "lan_client_B.txt") -Raw
    Write-Host "--- client A (127.0.0.1) ---"; Write-Host $logA.Trim()
    Write-Host "--- client B ($lanIp) ---"; Write-Host $logB.Trim()
    Write-Host "exit codes A=$($pA.ExitCode) B=$($pB.ExitCode)"
    if ($logA -notmatch "DONE failures=0" -or $logB -notmatch "DONE failures=0") { Write-Host "LAN TEST FAIL (client logs)"; exit 1 }
} finally {
    if (-not $server.HasExited) { $server.Kill() }
}
Write-Host "LAN TEST PASS (client B reached the server through $lanIp and both directions delivered)"
exit 0
