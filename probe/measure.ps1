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
function Once($n, $way) {
  $ms = ''
  if ($way -eq 'net') {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $z = "C:\qbprobe\net-$([guid]::NewGuid()).zip"
    $m = Measure-Command { [IO.Compression.ZipFile]::CreateFromDirectory("C:\qbprobe\p$n\Probe.scriv", $z) }
    return [int]$m.TotalMilliseconds
  }
  & $probe once "C:\qbprobe\p$n\Probe.scriv" "C:\qbprobe\p$n\backups" $way 2>&1 | ForEach-Object { if ("$_" -match "^  $way (\d+) ms") { $ms = [int]$Matches[1] }; if ("$_" -match 'SLOW|FAILED') { Say "$_ [$way p$n]" } }
  return $ms
}
function Row($title, $list) {
  Say "######## $title"
  foreach ($n in $list) {
    $way = @('net', 'now', 'trial')[$n % 3]   # 1 now, 2 trial, 3 net ...
    $a = Once $n $way; $b = Once $n $way; $c = Once $n $way
    Say ("  copy {0}, {1}: first {2}, then {3} and {4} ms" -f $n, $way, $a, $b, $c)
  }
}
foreach ($n in 1..9) { Make "C:\qbprobe\p$n" 100 }
foreach ($n in 1..9) { [void](Once $n 'now') }
function ScannerOn {
  Set-MpPreference -DisableRealtimeMonitoring $false -DisableArchiveScanning $false -DisableBehaviorMonitoring $false -DisableIOAVProtection $false -DisableScriptScanning $false -DisableBlockAtFirstSeen $false 2>&1 | ForEach-Object { Say "$_" }
  Start-Sleep 8
}
$ex = (Get-MpPreference).ExclusionPath
if ($ex) { Remove-MpPreference -ExclusionPath $ex 2>&1 | ForEach-Object { Say "$_" } }
ScannerOn
State
Row 'files the scanner has not seen' (1..9)
Set-MpPreference -DisableRealtimeMonitoring $true
Start-Sleep 3
ScannerOn
Row 'after the scanner was switched off and on' (1..3)
Update-MpSignature 2>&1 | ForEach-Object { Say "$_" }
Start-Sleep 5
State
Row 'after an update of its definitions' (1..3)
State
exit 0
