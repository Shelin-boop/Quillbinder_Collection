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
function Round($label) {
  foreach ($size in @(@('s', 40, 1500, 1), @('m', 200, 1500, 2))) {
    $dir = "C:\qbprobe\$label-$($size[0])"
    & $probe make $dir $size[1] $size[2] $size[3] 2>&1 | ForEach-Object { Say "$_" }
    & $probe run "$dir\Probe.quillbinder\Probe.qbx" "$dir\backups" "$label-$($size[0])-qbx" 2>&1 | ForEach-Object { Say "$_" }
    & $probe run "$dir\Probe.scriv" "$dir\backups" "$label-$($size[0])-scriv" 2>&1 | ForEach-Object { Say "$_" }
    # a plain ZIP of the .scriv folder by Windows' own .NET, for comparison (one pass, no check, no flush)
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    foreach ($n in 1, 2) {
      $z = "$dir\backups\net$n.zip"
      $m = Measure-Command { [IO.Compression.ZipFile]::CreateFromDirectory("$dir\Probe.scriv", $z) }
      Say ("  .NET's plain ZIP of the .scriv alone, {0}: {1:N0} ms, {2:N2} MB" -f $n, $m.TotalMilliseconds, ((Get-Item $z).Length / 1e6))
    }
  }
}
Say "######## as GitHub delivers it"
Round 'off'
Say "######## the scanner switched on, as on an ordinary Windows computer"
Set-MpPreference -DisableRealtimeMonitoring $false -DisableArchiveScanning $false -DisableBehaviorMonitoring $false -DisableIOAVProtection $false -DisableScriptScanning $false -DisableBlockAtFirstSeen $false 2>&1 | ForEach-Object { Say "$_" }
$ex = (Get-MpPreference).ExclusionPath
if ($ex) { Remove-MpPreference -ExclusionPath $ex 2>&1 | ForEach-Object { Say "$_" } }
Start-Sleep 8
State
Round 'on'
State
exit 0
