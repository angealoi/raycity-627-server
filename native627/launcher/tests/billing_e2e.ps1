# The billing window of the real rc627server.exe (--billing-only) against the real database, with billing_fake_client.exe
# in place of the game client. Nothing is written to the database as long as the account already had its daily cash
# today (RAY_GetCashBalance then only reads); the script refuses to run otherwise.
# The window gets a private title (RC627_BILLING_TEST_TITLE), so a real client that is running or started meanwhile
# does not see it. Servers and clients are not touched.
#   billing_e2e.ps1 -Launcher <rc627server.exe> -Ini <an existing rc627server.ini> -Bin <build\bin-launcher> [-Login testuserkr]
param(
    [Parameter(Mandatory = $true)][string]$Launcher,
    [Parameter(Mandatory = $true)][string]$Ini,
    [Parameter(Mandatory = $true)][string]$Bin,
    [string]$Login = 'testuserkr'
)
$ErrorActionPreference = 'Stop'
$failed = 0
function Check([bool]$ok, [string]$what) { if ($ok) { Write-Host "ok   $what" } else { Write-Host "FAIL $what"; $script:failed++ } }

$work = Join-Path $env:TEMP ("rc627-billing-e2e-" + $PID)
New-Item -ItemType Directory -Force $work | Out-Null
# a copy of the ini with an absolute server root and its own log folder / stop file
$iniDir = Split-Path -Parent (Resolve-Path $Ini)
$text = [IO.File]::ReadAllText((Resolve-Path $Ini), [Text.Encoding]::UTF8)
$root = ([regex]::Match($text, '(?m)^\s*root\s*=\s*(.+?)\s*$')).Groups[1].Value
$rootAbs = [IO.Path]::GetFullPath((Join-Path $iniDir $root))
$text = [regex]::Replace($text, '(?m)^\s*root\s*=.*$', "root=$rootAbs")
$text = [regex]::Replace($text, '(?m)^\s*dir\s*=.*$', "dir=$work\log")
$text = [regex]::Replace($text, '(?m)^\s*stop_file\s*=.*$', "stop_file=$work\stop")
$testIni = Join-Path $work 'rc627server.ini'
[IO.File]::WriteAllText($testIni, $text, (New-Object Text.UTF8Encoding $false))

$q = & $Launcher --config $testIni --billing-query $Login --dry-run 2>&1 | Out-String
Write-Host $q.Trim()
$m = [regex]::Match($q, 'AccountID (\d+), RAY_GetCashBalance \D+(\d+) \(\D+(\d+)\)')
if (-not $m.Success) { Write-Host 'FAIL --billing-query did not answer'; exit 1 }
$account = $m.Groups[1].Value; $balance = $m.Groups[2].Value
if ($m.Groups[3].Value -ne '0') { Write-Host "SKIP: $Login has not had today's daily cash yet; a real balance read would write. Not run."; exit 2 }

$title = "rc627-billing-e2e-$PID"
$env:RC627_BILLING_TEST_TITLE = $title
$out = Join-Path $work 'billing.out.txt'
$p = Start-Process -FilePath $Launcher -ArgumentList @('--config', ('"' + $testIni + '"'), '--billing-only') -PassThru -WindowStyle Hidden -RedirectStandardOutput $out
$null = $p.Handle
$env:RC627_BILLING_TEST_TITLE = $null
try {
    $log = Join-Path $work 'log\rc627_billing.log'
    $ready = $false
    for ($i = 0; $i -lt 60 -and -not $ready; $i++) { Start-Sleep -Milliseconds 250; $ready = (Test-Path $log) -and ((Get-Content $log -Raw -Encoding UTF8) -match 'window ready') }
    Check $ready 'rc627server --billing-only made the window (log line "window ready")'
    # the fake client is started the way the real one is: "<exe> <login>|0|0|... 0"
    $client = Join-Path $Bin 'billing_fake_client.exe'
    $cout = & $client $title none $balance $balance $balance 0 0 2800 "$Login|0|0|0|0|0|0|00000000000000000000000000000000" 0 2>&1 | Out-String
    $code = $LASTEXITCODE
    Write-Host $cout.Trim()
    Check ($code -eq 0) "fake client: every check passed (exit $code)"
    $lines = Get-Content $log -Raw -Encoding UTF8
    Check ($lines -match "account=$account pid=\d+ by command-line login=`"$Login`"") "log: account $account found from the command line"
    Check ($lines -match "reply kind=BALANCE .* account=$account balance=$balance granted=0 text=`"CASH=$balance`" .* delivered") 'log: balance answer delivered'
    Check ($lines -match "reply kind=BUY .* text=`"RESULT=1\|RETMSG=OK\|CASH=$balance`" .* delivered") 'log: purchase answer delivered'
    Check ($lines -match 'kind=REFUSED .* \(refused, no answer\)') 'log: other requests refused'
    [IO.File]::WriteAllText("$work\stop.billing", '')
    $exited = $p.WaitForExit(10000)
    Check $exited '--billing-only ends when <stop_file>.billing appears'
    if ($exited) { Check ($p.ExitCode -eq 0) "exit code 0 (got $($p.ExitCode))" }
    Write-Host '---- rc627_billing.log'
    Write-Host (Get-Content $log -Raw -Encoding UTF8).Trim()
} finally {
    if (-not $p.HasExited) { $p.Kill() }
}
Write-Host "billing_e2e: $failed failed (work folder $work)"
exit $failed
