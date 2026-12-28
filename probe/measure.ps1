# Measuring only: the steps of a backup on this Windows computer, without and with the virus scanner's real-time protection.
$ErrorActionPreference = 'Continue'
New-Item -ItemType Directory -Force probe-results | Out-Null
$probe = "$PWD\build\qb_backup_probe.exe"
if (-not (Test-Path $probe)) { $probe = (Get-ChildItem build -Recurse -Filter qb_backup_probe.exe | Select-Object -First 1).FullName }
$log = "probe-results\result.txt"
function Say($t) { $t | Tee-Object -FilePath $log -Append }
function State {
  $s = Get-MpComputerStatus -ErrorAction SilentlyContinue
  $p = Get-MpPreference -ErrorAction SilentlyContinue
  Say ("scanner: real-time {0}, on access {1}, behavior {2}; archives left out {3}; folders left out: {4}; dev drive perf mode {5}; engine {6}" -f $s.RealTimeProtectionEnabled, $s.OnAccessProtectionEnabled, $s.BehaviorMonitorEnabled, $p.DisableArchiveScanning, ($p.ExclusionPath -join ' '), $p.PerformanceModeStatus, $s.AMEngineVersion)
}
$cpu = Get-CimInstance Win32_Processor | Select-Object -First 1
Say ("computer: {0}, {1} threads, {2}" -f $cpu.Name, $cpu.NumberOfLogicalProcessors, (Get-CimInstance Win32_OperatingSystem).Caption)
State
function Make($dir, $docs) { & $probe make $dir $docs 1500 2 2>&1 | ForEach-Object { Say "$_" } }
function Run($file, $dir, $label) { & $probe run $file "$dir\backups" $label 2>&1 | ForEach-Object { Say "$_" } }
function Many($title) {
  Say "######## $title"
  foreach ($k in @(@('native', "C:\qbprobe\a\Probe.quillbinder\Probe.qbx"), @('scriv', "C:\qbprobe\a\Probe.scriv"))) {
    $all = @{ now = @(); trial = @() }
    foreach ($n in 1..12) { foreach ($way in 'now', 'trial') {
      & $probe once $k[1] "C:\qbprobe\a\backups" $way 2>&1 | ForEach-Object { if ("$_" -match "^  $way (\d+) ms") { $all[$way] += [int]$Matches[1] }; if ("$_" -match 'SLOW|FAILED') { Say "$_ [$($k[0]) $way $n]" } }
    } }
    foreach ($way in 'now', 'trial') { Say ("  {0} {1}: {2} ms" -f $k[0], $way, ($all[$way] -join ' ')) }
  }
}
Make 'C:\qbprobe\a' 100
Many 'scanner off'
Set-MpPreference -DisableRealtimeMonitoring $false -DisableArchiveScanning $false -DisableBehaviorMonitoring $false -DisableIOAVProtection $false -DisableScriptScanning $false -DisableBlockAtFirstSeen $false 2>&1 | ForEach-Object { Say "$_" }
$ex = (Get-MpPreference).ExclusionPath
if ($ex) { Remove-MpPreference -ExclusionPath $ex 2>&1 | ForEach-Object { Say "$_" } }
Start-Sleep 8
State
Many 'scanner on'
State
exit 0
