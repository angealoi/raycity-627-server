# Loader-level smoke test for the stage-0 patched EXEs. Does NOT start a server: the folder has no config.xml, so the
# process is expected to end by itself. Any listening socket/connection => the process is killed at once and
# the run is reported as a failure. Everything is killed after 5 s.
#   powershell -File tools\smoke.ps1
$ErrorActionPreference = "Stop"
$native = Split-Path -Parent $PSScriptRoot
$work = Split-Path -Parent $native
$items = @(
    @{ Name = "GameServer";   Dll = "rc627gs.dll"; Log = "rc627_gs.log"; Src = "server\GameServer" },
    @{ Name = "RaceAgent";    Dll = "rc627ra.dll"; Log = "rc627_ra.log"; Src = "server\Agent\Race" },
    @{ Name = "AuctionAgent"; Dll = "rc627aa.dll"; Log = "rc627_aa.log"; Src = "server\Agent\Auction" }
)
$allOk = $true
foreach ($it in $items) {
    $dir = Join-Path $native ("smoke\" + $it.Name)
    if (Test-Path $dir) { Remove-Item -Recurse -Force $dir }
    New-Item -ItemType Directory -Force $dir | Out-Null
    Copy-Item (Join-Path $native ("patched\" + $it.Name + ".exe")) $dir
    Copy-Item (Join-Path $native ("build\bin\" + $it.Dll)) $dir
    # runtime DLLs the original EXE needs next to it (copied, never moved); no config files
    Get-ChildItem (Join-Path $work $it.Src) -Filter *.dll | ForEach-Object { Copy-Item $_.FullName $dir }
    $exe = Join-Path $dir ($it.Name + ".exe")
    $p = Start-Process -FilePath $exe -WorkingDirectory $dir -PassThru
    $netSeen = @()
    $sw = [Diagnostics.Stopwatch]::StartNew()
    while (-not $p.HasExited -and $sw.ElapsedMilliseconds -lt 5000) {
        $c = Get-NetTCPConnection -OwningProcess $p.Id -ErrorAction SilentlyContinue
        $u = Get-NetUDPEndpoint -OwningProcess $p.Id -ErrorAction SilentlyContinue
        if ($c -or $u) { $netSeen += ($c | ForEach-Object { "tcp " + $_.LocalPort + " " + $_.State }) + ($u | ForEach-Object { "udp " + $_.LocalPort }); try { $p.Kill() } catch {}; break }
        Start-Sleep -Milliseconds 100
    }
    $exited = $p.HasExited
    $killed = $false
    if (-not $exited) { try { $p.Kill(); $killed = $true } catch {} ; Start-Sleep -Milliseconds 300 }
    $p.Refresh()
    $code = if ($p.HasExited) { "0x{0:X}" -f $p.ExitCode } else { "?" }
    $log = Join-Path $dir ("log\" + $it.Log)
    $loaded = $false
    if (Test-Path $log) { $loaded = [bool](Select-String -Path $log -Pattern "loaded: version" -Quiet) }
    "{0}: self-exit={1} killed-after-5s={2} exitcode={3} elapsed={4}ms net={5} dllmain-logged={6}" -f $it.Name, $exited, $killed, $code, $sw.ElapsedMilliseconds, ($netSeen -join ";"), $loaded
    if (Test-Path $log) { Get-Content $log -Encoding UTF8 | ForEach-Object { "    " + $_ } }
    if ($netSeen.Count -gt 0 -or -not $loaded) { $allOk = $false }
}
if ($allOk) { "SMOKE OK" } else { "SMOKE FAILED"; exit 1 }
