# End-to-end test of rc627server.exe against seven FAKE server processes (tests\fake_server.cpp) in a temporary tree.
# Nothing of the real server tree is started or changed. Ports used: 32080/32081 (center), 32180..32185, relay 14431.
#
#   powershell -ExecutionPolicy Bypass -File e2e_fake.ps1 [-RealCenterConfig <...\server\CenterServer\config.xml>]
#
# With -RealCenterConfig (and a running LocalDB instance) the temporary CenterServer config gets the real DB
# accounts with the address changed to the test relay port, so the launcher's relay and DB checks run against the
# real LocalDB (read only). Without it the DB part is switched off ([db] check=0, mode=tcp).
param(
    [string]$Bin = (Join-Path $PSScriptRoot '..\..\build\bin-launcher'),
    [string]$RealCenterConfig = '',
    [string]$Instance = 'RC627H231127',
    [switch]$Keep
)
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [Text.Encoding]::UTF8   # the launcher writes UTF-8 when its output is redirected
$Bin = (Resolve-Path $Bin).Path
$launcher = Join-Path $Bin 'rc627server.exe'
$work = Join-Path $env:TEMP ("rc627-e2e-" + $PID)
$tree = Join-Path $work 'server'
$script:failed = 0
$script:checks = 0
$script:started = @()

function Check([bool]$cond, [string]$what) {
    $script:checks++
    if ($cond) { Write-Host "  ok    $what" } else { $script:failed++; Write-Host "  FAIL  $what" }
}

$mods = @(
    @{ key = 'CS'; dir = 'CenterServer';    exe = 'CenterServer.exe';   ports = '32080,32081'; center = 0 },
    @{ key = 'GS'; dir = 'GameServer';      exe = 'GameServer.exe';     ports = '32180'; center = 32080 },
    @{ key = 'AA'; dir = 'Agent\Auction';   exe = 'AuctionAgent.exe';   ports = '32185'; center = 32081 },
    @{ key = 'CA'; dir = 'Agent\Chat';      exe = 'ChatAgent.exe';      ports = '32182'; center = 32081 },
    @{ key = 'MA'; dir = 'Agent\Messenger'; exe = 'MessengerAgent.exe'; ports = '32183'; center = 32081 },
    @{ key = 'RA'; dir = 'Agent\Race';      exe = 'RaceAgent.exe';      ports = '32184'; center = 32081 },
    @{ key = 'TA'; dir = 'Agent\Traffic';   exe = 'TrafficAgent.exe';   ports = '32181'; center = 32081 }
)

function Write-Utf16([string]$path, [string]$text) { [IO.File]::WriteAllText($path, $text, [Text.Encoding]::Unicode) }

function Set-Fake([string]$key, [string]$extra) {
    $m = $mods | Where-Object { $_.key -eq $key }
    $first = if ($key -eq 'GS') { "first_packet=1`r`n" } else { '' }
    [IO.File]::WriteAllText((Join-Path $tree ($m.dir + '\fake.txt')), "ports=$($m.ports)`r`ndelay_ms=300`r`n$first$extra`r`n", [Text.Encoding]::ASCII)
}

function New-Tree {
    if (Test-Path $work) { Remove-Item -Recurse -Force $work }
    foreach ($m in $mods) {
        $d = Join-Path $tree $m.dir
        New-Item -ItemType Directory -Force $d | Out-Null
        Copy-Item (Join-Path $Bin 'fake\fake_server.exe') (Join-Path $d $m.exe)
        Copy-Item (Join-Path $Bin 'fake\rc627fk.dll') $d
        if ($m.center) { Write-Utf16 (Join-Path $d 'config.xml') "<?xml version='1.0' encoding='UTF-16'?>`r`n<config>`r`n`t<center`tip='127.0.0.1' port='$($m.center)' authenKey='1234'/>`r`n</config>`r`n" }
        Set-Fake $m.key ''
    }
    $cs = Join-Path $tree 'CenterServer'
    if ($script:withDb) {
        $text = [IO.File]::ReadAllText($RealCenterConfig, [Text.Encoding]::Unicode)
        $text = $text -replace "port='2080'", "port='32080'" -replace 'tcp:127\.0\.0\.1,14330', 'tcp:127.0.0.1,14431'
    } else {
        $text = "<?xml version='1.0' encoding='UTF-16'?>`r`n<config>`r`n<host name='test' port='32080' authenKey='1234'/>`r`n<slaveNote><globalDb ip='tcp:127.0.0.1,14431' dbName='GlobalAccount' account='x' password='y'/></slaveNote>`r`n</config>`r`n"
    }
    Write-Utf16 (Join-Path $cs 'config.xml') $text
    Write-Utf16 (Join-Path $cs 'info_server.xml') @"
<?xml version='1.0'  encoding='UTF-16'?>
<server>
 <global>
  <messenger><ip>127.0.0.1</ip><port>32183</port></messenger>
  <race><ip>127.0.0.1</ip><port>32184</port></race>
  <auction><ip>127.0.0.1</ip><port>32185</port></auction>
 </global>
 <channels><channel><name>t</name><ip>127.0.0.1</ip><port>32180</port>
  <agent><traffic><port>32181</port></traffic><chat><port>32182</port></chat></agent></channel></channels>
</server>
"@
}

function Write-Ini([string]$watch) {
    $db = if ($script:withDb) { "mode=localdb`r`nlocaldb_instance=$Instance`r`nrelay_port=14431" } else { "mode=tcp`r`ncheck=0" }
    [IO.File]::WriteAllText((Join-Path $work 'rc627server.ini'),
        "[server]`r`nroot=server`r`n[db]`r`n$db`r`n[start]`r`ncenter_timeout=15`r`nready_timeout=20`r`n[watch]`r`n$watch`r`n[billing]`r`nenable=0`r`n", (New-Object Text.UTF8Encoding $false))
}

function Fake-Count { @(Get-CimInstance Win32_Process | Where-Object { $_.ExecutablePath -and $_.ExecutablePath.StartsWith($tree, [StringComparison]::OrdinalIgnoreCase) }).Count }

function Run-Tool([string[]]$toolArgs) {
    $out = & $launcher --config (Join-Path $work 'rc627server.ini') @toolArgs 2>&1 | Out-String
    return @{ code = $LASTEXITCODE; text = $out }
}

function Start-Launcher([string]$name) {
    $out = Join-Path $work "$name.out.txt"
    $p = Start-Process -FilePath $launcher -ArgumentList @('--config', ('"' + (Join-Path $work 'rc627server.ini') + '"')) -PassThru -WindowStyle Hidden -RedirectStandardOutput $out
    $null = $p.Handle   # keeps the exit code readable
    $script:started += $p
    return @{ proc = $p; out = $out }
}

function Read-Out($run) {
    if (-not (Test-Path $run.out)) { return '' }
    # the launcher still has the file open for writing
    $fs = New-Object IO.FileStream ($run.out, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite)
    try { $reader = New-Object IO.StreamReader ($fs, [Text.Encoding]::UTF8); return $reader.ReadToEnd() } finally { $fs.Dispose() }
}

function Wait-Text($run, [string]$pattern, [int]$seconds) {
    for ($i = 0; $i -lt $seconds * 4; $i++) {
        if ((Read-Out $run) -match $pattern) { return $true }
        if ($run.proc.HasExited) { return ((Read-Out $run) -match $pattern) }
        Start-Sleep -Milliseconds 250
    }
    return $false
}

function Wait-Exit($run, [int]$seconds) {
    if (-not $run.proc.WaitForExit($seconds * 1000)) { return $null }
    return $run.proc.ExitCode
}

$script:withDb = $false
if ($RealCenterConfig) {
    $info = (& sqllocaldb info $Instance | Out-String)
    if ($info -match 'np:\\\\\.\\pipe\\') { $script:withDb = $true } else { Write-Host "LocalDB instance $Instance is not running: DB part skipped" }
}
Write-Host "work folder $work, DB part: $($script:withDb)"

try {
    # ---- A. preflight on a complete tree
    Write-Host 'A. --check, complete tree'
    New-Tree; Write-Ini 'on_exit=stop'
    $r = Run-Tool @('--check')
    Check ($r.code -eq 0) "exit code 0 (got $($r.code))"
    Check ($r.text -match '오류 0') 'no errors reported'
    Check ($r.text -match '포트 비어 있음') 'ports reported free'
    if ($script:withDb) { Check ($r.text -match '서버 계정 접속\(중계 포트 \d+ 경유\).*GameDB00') 'DB reached through the relay with the servers'' account' }
    Check ((Fake-Count) -eq 0) '--check started nothing'

    # ---- B. missing native DLL / missing EXE / unpatched EXE are reported and nothing starts
    Write-Host 'B. preflight failures'
    Remove-Item (Join-Path $tree 'Agent\Race\rc627fk.dll')
    Remove-Item (Join-Path $tree 'Agent\Chat\ChatAgent.exe')
    Copy-Item (Join-Path $Bin 'launcher_tests.exe') (Join-Path $tree 'GameServer\GameServer.exe') -Force   # imports no rc627 DLL
    $r = Run-Tool @()
    Check ($r.code -eq 2) "run refuses with exit code 2 (got $($r.code))"
    Check ($r.text -match 'RaceAgent: 패치본 EXE 가 가져오는 rc627fk\.dll 이 EXE 옆에 없습니다') 'missing DLL named'
    Check ($r.text -match 'ChatAgent: 실행 파일이 없습니다') 'missing EXE named'
    Check ($r.text -match 'GameServer: EXE 가 rc627gs\.dll 을 가져오지 않습니다') 'unpatched GameServer named'
    Check ((Fake-Count) -eq 0) 'nothing started'

    # ---- C. start, status, stop
    Write-Host 'C. start / --status / --stop'
    New-Tree; Write-Ini 'on_exit=stop'
    $run = Start-Launcher 'c'
    Check (Wait-Text $run '기동 완료' 40) 'start completed'
    $text = Read-Out $run
    Check ($text -match 'CenterServer 준비됨\(포트 32080,32081\)') 'CenterServer waited for first'
    Check ($text.IndexOf('기동: CenterServer') -lt $text.IndexOf('기동: GameServer') -and $text.IndexOf('기동: GameServer') -lt $text.IndexOf('기동: AuctionAgent') -and $text.IndexOf('기동: RaceAgent') -lt $text.IndexOf('기동: TrafficAgent')) 'start order CS, GS, AA, CA, MA, RA, TA'
    Check ($text -match 'GameServer 첫 패킷 확인') 'GameServer first packet seen'
    Check ((Fake-Count) -eq 7) 'seven processes running'
    $s = Run-Tool @('--status')
    Check ($s.code -eq 0 -and ([regex]::Matches($s.text, '준비됨')).Count -eq 7 -and $s.text -match '런처: 실행 중') '--status: launcher running, 7 ready'
    $again = Run-Tool @()
    Check ($again.code -eq 1 -and $again.text -match '이미 실행 중') 'second launcher refused'
    $cwdOk = (Get-Content (Join-Path $work 'log\children\RaceAgent.stdout.log') -Raw) -match [regex]::Escape((Join-Path $tree 'Agent\Race'))
    Check $cwdOk 'child current directory = its own folder'
    $st = Run-Tool @('--stop')
    Check ($st.code -eq 0) '--stop returned 0'
    Check ((Wait-Exit $run 20) -eq 0) 'launcher exit code 0'
    Check ((Fake-Count) -eq 0) 'no process left'
    Check (-not (Test-Path (Join-Path $work 'stop'))) 'stop file consumed'
    $s = Run-Tool @('--status')
    Check ($s.code -eq 1 -and $s.text -match '런처: 실행 중 아님') '--status after stop'
    Check ((Get-Content (Join-Path $work 'log\rc627_launcher.log') -Raw -Encoding UTF8) -match '기동 완료') 'launcher log written (UTF-8)'

    # ---- D. a server crashes while running, policy stop
    Write-Host 'D. crash while running, on_exit=stop'
    New-Tree; Write-Ini 'on_exit=stop'
    Set-Fake 'RA' "exit_after_ms=8000`r`nexit_code=0xC0000005`r`nlog_line=fake: about to crash"
    $run = Start-Launcher 'd'
    Check (Wait-Text $run '기동 완료' 40) 'start completed'
    Check ((Wait-Exit $run 40) -eq 4) 'launcher exit code 4'
    $text = Read-Out $run
    Check ($text -match '\[종료\] RaceAgent \(PID \d+\): 크래시\(접근 위반\) 0xC0000005') 'crash reported with its code'
    Check ($text -match 'DLL 로그 마지막 줄\(rc627_ra\.log\)|stderr 마지막 줄: fake server: ending as configured') 'last log line reported'
    Check ((Fake-Count) -eq 0) 'all others stopped'

    # ---- E. policy restart: one restart, then stop
    Write-Host 'E. exit while running, on_exit=restart, restart_max=1'
    New-Tree; Write-Ini "on_exit=restart`r`nrestart_max=1`r`nrestart_delay=1"
    Set-Fake 'TA' "exit_after_ms=7000`r`nexit_code=3"
    $run = Start-Launcher 'e'
    $code = Wait-Exit $run 90
    $text = Read-Out $run
    Check ($code -eq 4) "launcher exit code 4 (got $code)"
    Check (([regex]::Matches($text, '기동 완료')).Count -eq 2) 'started twice'
    Check ($text -match '재시작 1/1') 'restart announced'
    Check ((Fake-Count) -eq 0) 'no process left'

    # ---- F. DLL patch failure code at start: no restart even with on_exit=restart
    Write-Host 'F. GameServer ends with 0x627 during start'
    New-Tree; Write-Ini "on_exit=restart`r`nrestart_max=5`r`nrestart_delay=1"
    [IO.File]::WriteAllText((Join-Path $tree 'GameServer\fake.txt'), "delay_ms=0`r`nexit_after_ms=500`r`nexit_code=0x627`r`nlog_line=FATAL expected bytes differ at 0x4D5C10`r`n", [Text.Encoding]::ASCII)
    $run = Start-Launcher 'f'
    $code = Wait-Exit $run 60
    $text = Read-Out $run
    Check ($code -eq 3) "launcher exit code 3 (got $code)"
    Check ($text -match '\[종료\] GameServer .*rc627 DLL 패치 실패.* 0x00000627') 'patch failure named'
    Check ($text -match 'DLL 로그 마지막 줄\(rc627_gs\.log\): .*FATAL expected bytes differ at 0x4D5C10') 'last DLL log line shown'
    Check (([regex]::Matches($text, '== 서버 기동 ==')).Count -eq 1) 'not restarted'
    Check ((Fake-Count) -eq 0) 'no process left'

    # ---- G. CenterServer never listens: the others are not started
    Write-Host 'G. CenterServer does not open its ports'
    New-Tree; Write-Ini 'on_exit=stop'
    [IO.File]::WriteAllText((Join-Path $tree 'CenterServer\fake.txt'), "ports=32080`r`n", [Text.Encoding]::ASCII)
    $run = Start-Launcher 'g'
    $code = Wait-Exit $run 60
    $text = Read-Out $run
    Check ($code -eq 3) "launcher exit code 3 (got $code)"
    Check ($text -match 'CenterServer 가 15초 안에 포트 32080,32081 를 열지 않았습니다') 'timeout reported'
    Check ($text -notmatch '기동: GameServer') 'GameServer not started'
    Check ((Fake-Count) -eq 0) 'no process left'

    # ---- H. the launcher is killed: the job object takes the servers with it
    Write-Host 'H. launcher killed'
    New-Tree; Write-Ini 'on_exit=stop'
    $run = Start-Launcher 'h'
    Check (Wait-Text $run '기동 완료' 40) 'start completed'
    Stop-Process -Id $run.proc.Id -Force
    Start-Sleep -Seconds 2
    Check ((Fake-Count) -eq 0) 'no server left after the launcher was killed'

    # ---- I. a port is taken by someone else
    Write-Host 'I. port conflict'
    New-Tree; Write-Ini 'on_exit=stop'
    $l = New-Object Net.Sockets.TcpListener ([Net.IPAddress]::Loopback, 32184)
    $l.Start()
    $r = Run-Tool @()
    $l.Stop()
    Check ($r.code -eq 2 -and $r.text -match '포트 32184 \(RaceAgent 용\)') 'port conflict reported, nothing started'
    Check ((Fake-Count) -eq 0) 'nothing started'
}
finally {
    foreach ($p in $script:started) { if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue } }
    Get-CimInstance Win32_Process | Where-Object { $_.ExecutablePath -and $_.ExecutablePath.StartsWith($work, [StringComparison]::OrdinalIgnoreCase) } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
    if (-not $Keep -and $script:failed -eq 0) { Start-Sleep -Milliseconds 500; Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue }
}
Write-Host "e2e_fake: $script:checks checks, $script:failed failed"
exit $(if ($script:failed) { 1 } else { 0 })
