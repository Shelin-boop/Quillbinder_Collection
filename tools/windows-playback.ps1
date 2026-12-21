# Run as a standard user in a disposable Windows profile with working speakers.
param([switch]$HostedSmoke)
$ErrorActionPreference = 'Stop'
if ($HostedSmoke -and $env:GITHUB_ACTIONS -ne 'true') { throw 'Smoke mode is CI only' }
foreach ($line in Get-Content -LiteralPath (Join-Path $PSScriptRoot 'SHA256SUMS')) {
    if ($line -notmatch '^([a-f0-9]{64})  \./(.+)$') { throw 'Malformed manifest' }
    $expected = $Matches[1]
    $path = Join-Path $PSScriptRoot $Matches[2]
    if ((Get-FileHash -LiteralPath $path).Hash -ne $expected) { throw 'Kit digest mismatch' }
}
$work = Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work | Out-Null
$start = New-Object System.Diagnostics.ProcessStartInfo
$start.FileName = Join-Path $PSScriptRoot 'qb_m11_tests.exe'
$start.WorkingDirectory = $work
$start.Arguments = 'shots'
$start.UseShellExecute = $false
$start.RedirectStandardOutput = $true
$start.RedirectStandardError = $true
$vars = $start.EnvironmentVariables
$vars['PATH'] = "$PSScriptRoot;$env:SystemRoot\System32;$env:SystemRoot"
$vars['QT_QPA_PLATFORM'] = 'windows'
$vars['QT_PLUGIN_PATH'] = $PSScriptRoot
$vars['QB_DATA_DIR'] = Join-Path $work 'data'
$vars['QB_M11_MEDIA'] = Join-Path $PSScriptRoot 'media'
$vars['QB_TEST_ADDONS_DIR'] = Join-Path $PSScriptRoot 'addons'
$vars['QB_NO_UPDATE_CHECK'] = '1'
$vars.Remove('QB_TEST_KEEP')
$proc = [Diagnostics.Process]::Start($start)
$out = $proc.StandardOutput.ReadToEndAsync()
$err = $proc.StandardError.ReadToEndAsync()
if (!$proc.WaitForExit(900000)) { $proc.Kill(); throw 'Playback suite timed out' }
$log = $out.Result
$null = $err.Result
$pass = [regex]::Matches($log,'(?m)^(?:\[.*?\] )?PASS  ').Count
$skip = [regex]::Matches($log,'(?m)^(?:\[.*?\] )?SKIP  ').Count
$revision = Get-Content (Join-Path $PSScriptRoot 'revision.txt')
Write-Output "Playback revision $revision exit $($proc.ExitCode) passes $pass skips $skip"
if ($proc.ExitCode -ne 0 -or $pass -lt 1 -or $log -match 'FAIL  ' -or $log -notmatch '(?m)^0 failure\(s\)\s*$' -or $log -notmatch 'PASS  two ways of decoding listed') { throw 'Playback validation failed' }
if ($HostedSmoke) { Write-Output 'Hosted packaging check only. Physical playback pending.'; return }
if ($skip -or $log -match 'no sound output') { throw 'Incomplete device run. Check audio output and repeat.' }
Write-Output 'Automated playback assertions passed. Complete the listening checks in DEVICE_CHECKS.md.'
