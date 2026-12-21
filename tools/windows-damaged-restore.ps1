# The caller owns a disposable runner project and exposes Get-Controls for its process.
param([string]$ArchiveDir, [string]$Mask, [string]$Project)
$ErrorActionPreference = 'Stop'
function Get-ProjectHashes {
    $files = @(Get-ChildItem -LiteralPath $Project -File -Recurse | Where-Object { $_.Name -eq 'text.md' -or $_.Extension -eq '.qbx' } | Sort-Object FullName)
    if ($files.Count -lt 4) { throw 'Missing source files' }
    foreach ($file in $files) { $file.FullName + (Get-FileHash -LiteralPath $file.FullName).Hash }
}
function Wait-RestoreControl($id) {
    for ($i = 0; $i -lt 20; $i++) {
        Start-Sleep -Milliseconds 400
        $controls = @(Get-Controls | Where-Object { $_.Current.AutomationId.EndsWith($id) })
        if ($controls.Count -eq 1) { return $controls[0] }
    }
    throw "Missing restore control $id"
}
$original = @(Get-ProjectHashes)
$valid = Join-Path $env:RUNNER_TEMP 'Untouched backups'
$damaged = Join-Path $env:RUNNER_TEMP 'Rejected copies'
$files = @(Get-ChildItem -LiteralPath $ArchiveDir -File -Recurse -Filter $Mask)
if (!$files.Count -or !(Test-Path (Join-Path $Project 'settings/lock'))) { throw 'Expected backups and open project' }
Move-Item -LiteralPath $ArchiveDir -Destination $valid
try {
    foreach ($file in $files) {
        $relative = [IO.Path]::GetRelativePath($ArchiveDir, $file.FullName)
        $payload = [IO.File]::ReadAllBytes((Join-Path $valid $relative))
        if ($payload.Length -lt 128) { throw 'Unexpected fixture size' }
        [IO.Directory]::CreateDirectory($file.DirectoryName) | Out-Null
        [IO.File]::WriteAllBytes($file.FullName, $payload[0..($payload.Length-11)])
    }
    foreach ($key in '%f','b','r') {
        [System.Windows.Forms.SendKeys]::SendWait($key)
        Start-Sleep -Milliseconds 600
    }
    $go = Wait-RestoreControl 'restoreBackupGo'
    $go.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
    $failure = Wait-RestoreControl 'restoreFailed'
    $controls = @($failure.FindAll([System.Windows.Automation.TreeScope]::Descendants,[System.Windows.Automation.Condition]::TrueCondition))
    if (!($controls | Where-Object { $_.Current.Name -match '^The backup could not be restored:' })) { throw 'Failure explanation missing' }
    $ok = @($controls | Where-Object { $_.Current.Name -eq 'OK' -and $_.Current.ControlType -eq [System.Windows.Automation.ControlType]::Button })
    if ($ok.Count -ne 1) { throw 'Expected unique failure acknowledgement' }
    $ok[0].GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
    Start-Sleep -Seconds 1
    if (!(Test-Path (Join-Path $Project 'settings/lock')) -or (Compare-Object $original @(Get-ProjectHashes))) { throw 'Failed restore changed original' }
    if (Get-ChildItem -LiteralPath $env:RUNNER_TEMP -Directory -Filter 'Harbor Test (restored *)') { throw 'Partial restore left behind' }
    Write-Host "Verified rejection of damaged $Mask with original index, text and lock preserved"
} finally {
    if (Test-Path $ArchiveDir) { Move-Item -LiteralPath $ArchiveDir -Destination $damaged }
    Move-Item -LiteralPath $valid -Destination $ArchiveDir
}
