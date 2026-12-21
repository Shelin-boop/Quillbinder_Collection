$ErrorActionPreference = 'Stop'
$setup = (Get-Item installer/*.exe).FullName
$digest = '9fbb8b3c4e82b17a55d8c7b65cf68a84455c601fb55af83bcddc116896e89869'
if ((Get-FileHash $setup).Hash -ne $digest) { throw 'Installer mismatch' }
foreach ($flag in 'QB_NO_DIALOGS','QB_SKIP_FIRST_START','QB_NO_UPDATE_CHECK','QB_DATA_DIR','QB_LANGUAGE') {
    if (Test-Path "Env:$flag") { throw 'Unexpected startup override' }
}
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
$desktop = [System.Windows.Automation.AutomationElement]::RootElement
$dir = Join-Path $env:RUNNER_TEMP 'First Start Ä'
$backup = Join-Path $env:RUNNER_TEMP 'Backup Ä'
$fixture = Join-Path $env:RUNNER_TEMP 'Harbor Test.quillbinder'
$state = Join-Path $dir 'data/updates-state.json'
$lock = Join-Path $fixture 'settings/lock'
Copy-Item -LiteralPath 'tests/interop/Harbor Test.quillbinder' -Destination $fixture -Recurse
$install = Start-Process $setup -ArgumentList "/VERYSILENT /LANG=english /NORESTART /DIR=`"$dir`"" -PassThru -Wait
if ($install.ExitCode -or (Test-Path $state)) { throw 'Expected clean install' }
function Get-Controls {
    foreach ($win in $desktop.FindAll([System.Windows.Automation.TreeScope]::Children, $filter)) {
        $win.FindAll([System.Windows.Automation.TreeScope]::Descendants,[System.Windows.Automation.Condition]::TrueCondition)
    }
}
function Confirm-OptOut {
    $saved = Get-Content -LiteralPath $state -Raw | ConvertFrom-Json
    if ($saved.enabled -isnot [bool] -or $saved.enabled -or $saved.noteShown -ne $true -or $saved.lastCheck -or $saved.feedDate) { throw 'Update preference or recorded check unexpected' }
}
function Press-OK($controls) {
    $buttons = @($controls | Where-Object { $_.Current.Name -eq 'OK' -and $_.Current.IsEnabled -and $_.Current.ControlType -eq [System.Windows.Automation.ControlType]::Button })
    if ($buttons.Count -ne 1) { throw 'Expected unique OK' }
    $buttons[0].GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
}
foreach ($attempt in 1,2) {
    $proc = Start-Process (Join-Path $dir 'quillbinder.exe') -WorkingDirectory $dir -ArgumentList ('"{0}"' -f $fixture) -PassThru
    $filter = [System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::ProcessIdProperty,[int]$proc.Id)
    $deadline = [DateTime]::UtcNow.AddSeconds(55)
    $answered = $false
    while (!(Test-Path $lock)) {
        Start-Sleep -Milliseconds 800
        if ($proc.HasExited -or [DateTime]::UtcNow -gt $deadline) { throw "Project startup failed on launch $attempt, answered $answered" }
        $items = @(Get-Controls)
        if ($items | Where-Object { $_.Current.Name -match '^These parts are now part of the program and are switched on: [^\r\n]+\. Help > Add-ons and Updates > Add-on Manager switches each of them off\.$' }) {
            Press-OK $items
            Write-Host 'Confirmed bundled components'
            continue
        }
        $updates = @($items | Where-Object { $_.Current.AutomationId.EndsWith('firstUpdates') })
        if (!$updates.Count) { continue }
        if ($attempt -ne 1 -or $answered -or $updates.Count -ne 1) { throw 'Repeated first start' }
        $note = @($items | Where-Object { $_.Current.AutomationId.EndsWith('firstUpdatesNote') })
        if ($note.Count -ne 1 -or $note[0].Current.Name -notmatch 'GitHub.*internet address') { throw 'Privacy disclosure missing' }
        $toggle = $updates[0].GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern)
        if ($toggle.Current.ToggleState -eq 'On') { $toggle.Toggle() }
        if ($toggle.Current.ToggleState -ne 'Off') { throw 'Cannot disable automatic checks' }
        $entry = @($items | Where-Object { $_.Current.AutomationId.EndsWith('firstBackupFolder') })
        if ($entry.Count -ne 1) { throw 'No backup field' }
        $entry[0].GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern).SetValue($backup)
        $language = @($items | Where-Object { $_.Current.AutomationId.EndsWith('firstLanguage') })
        if ($language.Count -ne 1) { throw 'Missing language control' }
        if (!(New-Object -ComObject WScript.Shell).AppActivate($proc.Id)) { throw 'First start window not active' }
        $combo = $language[0]
        $patterns = @($combo.GetSupportedPatterns() | ForEach-Object { $_.ProgrammaticName })
        Write-Host "Selector patterns $patterns"
        $combo.GetCurrentPattern([System.Windows.Automation.ExpandCollapsePattern]::Pattern).Expand()
        Start-Sleep -Milliseconds 600
        $options = @(Get-Controls | Where-Object { $_.Current.Name -eq 'Deutsch' })
        Write-Host "German choices $($options.Count)"
        [System.Windows.Forms.SendKeys]::SendWait('{END}{ENTER}')
        Start-Sleep -Milliseconds 500
        Press-OK $items
        $answered = $true
        Write-Host 'Confirmed privacy disclosure, opted out and selected backup destination'
    }
    if ($attempt -eq 1 -and !$answered) { throw 'First start skipped' }
    Start-Sleep -Seconds 8
    Confirm-OptOut
    $menus = @(Get-Controls | Where-Object { $_.Current.ControlType -eq [System.Windows.Automation.ControlType]::MenuItem } | ForEach-Object { $_.Current.Name.Replace('&','') })
    $expected = if ($attempt -eq 1) { 'File','Edit' } else { 'Datei','Bearbeiten' }
    foreach ($label in $expected) {
        if ($menus -cnotcontains $label) { throw "Missing menu $label on launch $attempt, menu count $($menus.Count)" }
    }
    Write-Host "Verified menus $expected"
    $proc.Refresh()
    if (!$proc.CloseMainWindow() -or !$proc.WaitForExit(30000) -or $proc.ExitCode -or (Test-Path $lock)) { throw 'Unclean close' }
    Confirm-OptOut
    $ini = Join-Path $dir 'data/settings/Quillbinder/Quillbinder.ini'
    $de = Select-String -LiteralPath $ini -Pattern '^language=de$' -Quiet
    if (!$de) { throw 'German preference not saved' }
    Write-Host 'German preference saved'
    Write-Host "Verified launch $attempt with no recorded update check and clean shutdown"
}
if (!(Get-ChildItem -LiteralPath $backup -Filter '*.zip' -Recurse)) { throw 'No automatic backup' }
$env:QB_FIXTURE_BACKUPS = $backup
@'
import os
from pathlib import Path
from zipfile import ZipFile
source = Path('tests/interop/Harbor Test.quillbinder/content')
expected = {p.parent.name: p.read_bytes() for p in source.rglob('text.md')}
archives = list(Path(os.environ['QB_FIXTURE_BACKUPS']).rglob('*.zip'))
if len(expected) != 3 or not archives:
    raise ValueError('Missing test documents or backups')
for path in archives:
    with ZipFile(path) as archive:
        docs = [n for n in archive.namelist() if n.endswith('/text.md')]
        if archive.testzip() or len(docs) != 3 or {Path(n).parent.name: archive.read(n) for n in docs} != expected:
            raise ValueError('Automatic backup differs from original documents')
print(f'Verified {len(archives)} automatic backups with all three original documents')
'@ | python -I -
if ($LASTEXITCODE) { throw 'Backup verification failed' }
# Keep the original intact but unavailable at its remembered path.
$restored = Join-Path $env:RUNNER_TEMP 'Recovered Ä'
$latest = Get-ChildItem -LiteralPath $backup -Filter '*.zip' -Recurse | Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 1
Expand-Archive -LiteralPath $latest.FullName -DestinationPath $restored
$indexes = @(Get-ChildItem -LiteralPath $restored -Filter '*.qbx' -File -Recurse | Where-Object { $_.Directory.Name -eq 'Harbor Test.quillbinder' })
if ($indexes.Count -ne 1) { throw 'Expected one recovered project index' }
$copy = $indexes[0].DirectoryName
$copyLock = Join-Path $copy 'settings/lock'
if (Test-Path $copyLock) { throw 'Backup includes a stale project lock' }
Move-Item -LiteralPath $fixture -Destination (Join-Path $env:RUNNER_TEMP 'Withheld original.quillbinder')
$proc = Start-Process (Join-Path $dir 'quillbinder.exe') -WorkingDirectory $dir -ArgumentList ('--no-restore "{0}"' -f $indexes[0].FullName) -PassThru
$deadline = [DateTime]::UtcNow.AddSeconds(35)
while (!(Test-Path $copyLock)) {
    if ($proc.HasExited -or [DateTime]::UtcNow -gt $deadline) { throw 'Recovered project failed to open' }
    Start-Sleep -Milliseconds 500
}
Start-Sleep -Seconds 8
$proc.Refresh()
if (!$proc.CloseMainWindow() -or !$proc.WaitForExit(30000) -or $proc.ExitCode -or (Test-Path $copyLock)) { throw 'Recovered project close failed' }
Confirm-OptOut
if (Test-Path $fixture) { throw 'Original path was recreated' }
$docs = @(Get-ChildItem -LiteralPath (Join-Path $copy 'content') -Recurse -Filter text.md)
if ($docs.Count -ne 3) { throw 'Unexpected restored document count' }
foreach ($doc in $docs) {
    $source = Join-Path 'tests/interop/Harbor Test.quillbinder/content' "$($doc.Directory.Name)/text.md"
    if ((Get-FileHash -LiteralPath $doc.FullName).Hash -ne (Get-FileHash -LiteralPath $source).Hash) { throw 'Restored text changed' }
}
Write-Host 'Verified independent ZIP extraction and installed reopening without original path'

# Distinguish the current text from the backed-up revision before using File > Back Up.
# Retire the extracted copy first so its backup ID can follow the original back.
Move-Item -LiteralPath $restored -Destination (Join-Path $env:RUNNER_TEMP "Retired extraction")
Move-Item -LiteralPath (Join-Path $env:RUNNER_TEMP 'Withheld original.quillbinder') -Destination $fixture
$originalDocs = @(Get-ChildItem -LiteralPath (Join-Path $fixture 'content') -Recurse -Filter text.md)
$edited = $originalDocs[0].FullName
[IO.File]::AppendAllText($edited, "`nNewer disposable revision`n")
function Get-Hashes($files) {
    $files | Sort-Object FullName | ForEach-Object { (Get-FileHash -LiteralPath $_.FullName).Hash }
}
$before = @(Get-Hashes $originalDocs)
$env:QB_LANGUAGE = 'en'
$proc = Start-Process (Join-Path $dir 'quillbinder.exe') -WorkingDirectory $dir -ArgumentList ('--no-restore "{0}"' -f $fixture) -PassThru
$filter = [System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::ProcessIdProperty,[int]$proc.Id)
$deadline = [DateTime]::UtcNow.AddSeconds(30)
while (!(Test-Path $lock)) {
    if ($proc.HasExited -or [DateTime]::UtcNow -gt $deadline) { throw 'Edited original did not open' }
    Start-Sleep -Milliseconds 500
}
Start-Sleep -Seconds 2
if (!(New-Object -ComObject WScript.Shell).AppActivate($proc.Id)) { throw 'Window focus failed' }
& "$PSScriptRoot/windows-damaged-restore.ps1" $backup '*.zip' $fixture
foreach ($key in '%f','b','r') {
    [System.Windows.Forms.SendKeys]::SendWait($key)
    Start-Sleep -Milliseconds 600
    $visible = @(Get-Controls)
    foreach ($hint in 'File','Datei','Back Up','Restore From Backup…','Restore and Open','Open Restored Project') {
        if ($visible | Where-Object { $_.Current.Name.Replace('&','') -eq $hint }) { Write-Host "Visible after $key $hint" }
    }
    $visible | Group-Object { $_.Current.ClassName } | Where-Object { $_.Name -in 'QDialog','QMenu','QMessageBox','QTreeWidget' } | ForEach-Object { Write-Host "Visible widget $($_.Name)" }
}
function Invoke-RestoreButton($name) {
    for ($i = 0; $i -lt 15; $i++) {
        $controls = @(Get-Controls)
        $buttons = @($controls | Where-Object { ($_.Current.Name.Replace('&','') -eq $name -or ($name -eq 'Restore and Open' -and $_.Current.AutomationId.EndsWith('restoreBackupGo'))) -and $_.Current.IsEnabled -and $_.Current.ControlType -eq [System.Windows.Automation.ControlType]::Button })
        if ($buttons.Count -eq 1) {
            if ($name -eq 'Open Restored Project' -and !($controls | Where-Object { $_.Current.Name -match '^The backup was restored into:' })) { throw 'Full restore confirmation missing' }
            $buttons[0].GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
            Write-Host "Verified $name"
            return
        }
        Start-Sleep -Milliseconds 500
    }
    throw "Missing restore action $name"
}
Invoke-RestoreButton 'Restore and Open'
Invoke-RestoreButton 'Open Restored Project'
$deadline = [DateTime]::UtcNow.AddSeconds(30)
do {
    Start-Sleep -Milliseconds 500
    $folders = @(Get-ChildItem -LiteralPath $env:RUNNER_TEMP -Directory -Filter 'Harbor Test (restored *)')
    if ($proc.HasExited -or [DateTime]::UtcNow -gt $deadline) { throw "Restore transition failed, folders $($folders.Count)" }
} until ($folders.Count -eq 1 -and !(Test-Path $lock) -and (Test-Path (Join-Path $folders[0].FullName 'Harbor Test.quillbinder/settings/lock')))
$restoredRoot = Join-Path $folders[0].FullName 'Harbor Test.quillbinder'
Start-Sleep -Seconds 2
$proc.Refresh()
if (!$proc.CloseMainWindow() -or !$proc.WaitForExit(30000) -or $proc.ExitCode -or (Test-Path (Join-Path $restoredRoot 'settings/lock'))) { throw 'Restored shutdown failed' }
if (Compare-Object $before @(Get-Hashes $originalDocs) -SyncWindow 0) { throw 'Restore overwrote current text' }
$recoveredDocs = @(Get-ChildItem -LiteralPath (Join-Path $restoredRoot 'content') -Recurse -Filter text.md)
if ($recoveredDocs.Count -ne 3) { throw 'Incomplete in-app restore' }
foreach ($doc in $recoveredDocs) {
    $source = Join-Path 'tests/interop/Harbor Test.quillbinder/content' "$($doc.Directory.Name)/text.md"
    if ((Get-FileHash -LiteralPath $doc.FullName).Hash -ne (Get-FileHash -LiteralPath $source).Hash) { throw 'In-app restore changed archived text' }
}
Write-Host 'Verified in-app restore preserved newer original and opened all three backed-up documents separately'
