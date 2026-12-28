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
Say "######## files made while the scanner is off"
Make 'C:\qbprobe\cold' 200
Make 'C:\qbprobe\cold3' 100
Say "######## the scanner switched on, as on an ordinary Windows computer"
Set-MpPreference -DisableRealtimeMonitoring $false -DisableArchiveScanning $false -DisableBehaviorMonitoring $false -DisableIOAVProtection $false -DisableScriptScanning $false -DisableBlockAtFirstSeen $false 2>&1 | ForEach-Object { Say "$_" }
$ex = (Get-MpPreference).ExclusionPath
if ($ex) { Remove-MpPreference -ExclusionPath $ex 2>&1 | ForEach-Object { Say "$_" } }
Start-Sleep 8
State
Say "######## 1. files the scanner has not seen yet"
Run 'C:\qbprobe\cold\Probe.quillbinder\Probe.qbx' 'C:\qbprobe\cold' 'cold-200-qbx'
Run 'C:\qbprobe\cold3\Probe.scriv' 'C:\qbprobe\cold3' 'cold-100-scriv'
Say "######## 2. files it knows, today's way and the trial"
Run 'C:\qbprobe\cold\Probe.quillbinder\Probe.qbx' 'C:\qbprobe\cold' 'known-200-qbx'
Run 'C:\qbprobe\cold3\Probe.scriv' 'C:\qbprobe\cold3' 'known-100-scriv'
State
exit 0
