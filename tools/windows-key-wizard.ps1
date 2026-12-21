$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
Add-Type -AssemblyName System.Windows.Forms
$env:QB_SKIP_FIRST_START = '1'
$env:QB_NO_UPDATE_CHECK = '1'
$env:QT_QPA_PLATFORM = 'windows'
$env:QB_NO_DIALOGS = '1'
$dir = Join-Path $env:RUNNER_TEMP 'Wizard Test'
$keys = New-Item -ItemType Directory (Join-Path $env:RUNNER_TEMP 'Disposable Keys')
$fixture = Join-Path $env:RUNNER_TEMP 'Harbor Test.quillbinder'
Copy-Item -LiteralPath 'tests/interop/Harbor Test.quillbinder' -Destination $fixture -Recurse
$setup = (Get-Item installer/*.exe).FullName
if ((Get-FileHash $setup).Hash -ne '9fbb8b3c4e82b17a55d8c7b65cf68a84455c601fb55af83bcddc116896e89869') { throw 'Setup mismatch' }
$previous = Join-Path $env:RUNNER_TEMP 'previous.exe'
$install = Start-Process $previous -ArgumentList "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /LANG=english /DIR=`"$dir`"" -PassThru -Wait
if ($install.ExitCode) { throw 'Setup failed' }
$backup = New-Item -ItemType Directory (Join-Path $env:RUNNER_TEMP 'Wizard Backups')
function Confirm-Version($version) {
    $log = Join-Path $env:RUNNER_TEMP "version-$version.txt"
    $v = Start-Process (Join-Path $dir 'quillbinder.exe') -WorkingDirectory $dir -ArgumentList '--version' -RedirectStandardOutput $log -PassThru -Wait
    if ($v.ExitCode -or (Get-Content $log -Raw).Trim() -ne "Quillbinder $version") { throw "Expected $version" }
    Write-Host "Verified installed $version"
}
Confirm-Version '0.108.0'
$settings = New-Item -ItemType Directory -Force (Join-Path $dir 'data/settings/Quillbinder')
@('[backup]','onOpen=false','onClose=false',('dir=' + $backup.FullName.Replace('\','/'))) | Set-Content (Join-Path $settings.FullName 'Quillbinder.ini')
$proc = Start-Process (Join-Path $dir 'quillbinder.exe') -WorkingDirectory $dir -ArgumentList ('"{0}"' -f $fixture) -PassThru
$desktop = [System.Windows.Automation.AutomationElement]::RootElement
$filter = [System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::ProcessIdProperty, [int]$proc.Id)
function Get-Controls {
    foreach ($win in $desktop.FindAll([System.Windows.Automation.TreeScope]::Children, $filter)) {
        $win.FindAll([System.Windows.Automation.TreeScope]::Descendants, [System.Windows.Automation.Condition]::TrueCondition)
    }
}
function Find-Control($label, $match) {
    for ($i=0; $i -lt 15; $i++) {
        Start-Sleep -Milliseconds 400
        $all = @(Get-Controls)
        $found = @($all | Where-Object $match)
        if ($found.Count -eq 1) {
            Write-Output "Found $label" | Out-Host
            return $found[0]
        }
    }
    $all | Group-Object { $_.Current.ClassName } | Where-Object { $_.Name -match '^(qb::)?(QWizard|QDialog|QMessageBox|OptionsDialog|EncryptionPage|KeyWizard|QLineEdit|QListWidget|QPushButton)$' } | ForEach-Object { Write-Host "$($_.Name) $($_.Count)" }
    throw "Expected one $label, found $($found.Count)"
}
function Press-Button($name) {
    $b = Find-Control $name { $_.Current.ControlType -eq [System.Windows.Automation.ControlType]::Button -and ($_.Current.Name -replace '[&.>… ]','') -eq $name -and $_.Current.IsEnabled }
    $b.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
}
function Wizard-Field($id) {
    Find-Control $id { $_.Current.AutomationId.EndsWith($id) }
}
function Set-Field($id,$text) {
    $field = Wizard-Field $id
    try { $field.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern).SetValue($text) }
    catch { throw "Cannot set $id" }
}
$deadline = [DateTime]::UtcNow.AddSeconds(45)
while (!(Test-Path (Join-Path $fixture 'settings/lock'))) {
    if ($proc.HasExited -or [DateTime]::UtcNow -gt $deadline) { throw "Initial project failed, exited $($proc.HasExited), code $($proc.ExitCode)" }
    Start-Sleep -Milliseconds 750
    if (@(Get-Controls | Where-Object { $_.Current.Name -match '^These parts are now part of the program and are switched on: [^\r\n]+\. Help > Add-ons and Updates > Add-on Manager switches each of them off\.$' }).Count -eq 1) { Press-Button 'OK' }
}
Start-Sleep -Seconds 3
$proc.Refresh()
if (!(New-Object -ComObject WScript.Shell).AppActivate($proc.Id)) { throw 'No focus' }
[System.Windows.Forms.SendKeys]::SendWait('^,')
$page = Find-Control 'Encryption page' { $_.Current.Name -eq 'Encryption' }
$list = [System.Windows.Automation.TreeWalker]::ControlViewWalker.GetParent($page)
$list.SetFocus()
[System.Windows.Forms.SendKeys]::SendWait("{HOME}{RIGHT 8}")
Press-Button 'CreateKeys'
$writer = (Wizard-Field 'wizWords').Current.Name
Press-Button 'Next'
Set-Field 'wizFolder' $keys.FullName
Press-Button 'MakeKeys'
$recovery = (Wizard-Field 'wizRecoveryWords').Current.Name
$words = @($recovery.Trim() -split '\s+')
if ($words.Count -ne 6) { throw 'Unexpected recovery format' }
(Wizard-Field 'wizWritten').GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern).Toggle()
Press-Button 'Next'
foreach ($n in 1,2) {
    $prompt = (Wizard-Field "wizWord${n}Label").Current.Name
    if ($prompt -notmatch '^Word ([1-6]):') { throw 'Unexpected challenge' }
    Set-Field "wizWord$n" $words[[int]$Matches[1]-1]
}
Press-Button 'Next'
$null = Wizard-Field 'wizCopyFolder'
Press-Button 'Finish'
foreach ($file in 'my-key-secret.asc','recovery-key-secret.asc','my-key-public.asc','recovery-key-public.asc','README.txt') {
    if (@(Get-ChildItem $keys.FullName -Recurse -File -Filter $file).Count -ne 1) { throw "Expected $file" }
}
Write-Output 'Wizard exported both key pairs and README'
(Wizard-Field 'encProject').GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern).Toggle()
Press-Button 'OK'
$deadline = [DateTime]::UtcNow.AddSeconds(45)
while (!(Test-Path (Join-Path $fixture 'encryption.json')) -or !(Test-Path (Join-Path $fixture 'settings/lock'))) {
    if ([DateTime]::UtcNow -gt $deadline) { throw 'Wizard project conversion timeout' }
    Start-Sleep -Milliseconds 500
}
Start-Sleep -Seconds 2
$state = Get-Content -Raw (Join-Path $fixture 'encryption.json') | ConvertFrom-Json
if (!$state.encryptedProject -or $state.converting) { throw 'Incomplete RC9 encryption' }
[System.Windows.Forms.SendKeys]::SendWait('^+b')
$deadline = [DateTime]::UtcNow.AddSeconds(25)
while (!(Get-ChildItem $backup.FullName -Recurse -Filter '*.zip.gpg')) {
    if ([DateTime]::UtcNow -gt $deadline) { throw 'Wizard encrypted backup timeout' }
    Start-Sleep -Milliseconds 500
}
$proc.Refresh()
if (!$proc.CloseMainWindow() -or !$proc.WaitForExit(30000) -or $proc.ExitCode -ne 0 -or (Test-Path (Join-Path $fixture 'settings/lock'))) { throw 'Wizard application shutdown failed' }
@($writer, $recovery) | python -I harness/tools/windows-wizard-check.py
if ($LASTEXITCODE) { throw 'Independent export check failed' }

function Get-PreservedFiles {
    foreach ($root in @((Join-Path $dir 'data'), $fixture, $keys.FullName, $backup.FullName)) {
        $items = @(Get-ChildItem -LiteralPath $root -File -Recurse -Force | Sort-Object FullName)
        if (!$items.Count) { throw 'Empty preservation source' }
        foreach ($item in $items) { $item.FullName + ' ' + (Get-FileHash -LiteralPath $item.FullName).Hash }
    }
}
$before = @(Get-PreservedFiles)
$upgrade = Start-Process $setup -ArgumentList "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /LANG=english /DIR=`"$dir`"" -PassThru -Wait
if ($upgrade.ExitCode -or (Compare-Object $before @(Get-PreservedFiles) -CaseSensitive)) { throw 'Upgrade changed protected files or failed' }
Write-Host "Upgrade preserved $($before.Count) data, project, key and backup files"
Confirm-Version '0.109.0'
$env:QB_NO_DIALOGS = $null
$proc = Start-Process (Join-Path $dir 'quillbinder.exe') -WorkingDirectory $dir -ArgumentList ('--no-restore "{0}"' -f $fixture) -PassThru
$filter = [System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::ProcessIdProperty, [int]$proc.Id)
$deadline = [DateTime]::UtcNow.AddSeconds(45)
while (!(Test-Path (Join-Path $fixture 'settings/lock'))) {
    if ($proc.HasExited -or [DateTime]::UtcNow -gt $deadline) { throw 'Upgrade reopen failure' }
    Start-Sleep -Milliseconds 750
    if (@(Get-Controls | Where-Object { $_.Current.Name -match '^These parts are now part of the program and are switched on: [^\r\n]+\. Help > Add-ons and Updates > Add-on Manager switches each of them off\.$' }).Count -eq 1) { Press-Button 'OK' }
}
Start-Sleep -Seconds 3
if (!(New-Object -ComObject WScript.Shell).AppActivate($proc.Id)) { throw 'Upgrade window focus failed' }
$sourceLock = Join-Path $fixture 'settings/lock'
$prior = @(Get-ChildItem $backup.FullName -File -Recurse -Filter '*.zip.gpg')
[System.Windows.Forms.SendKeys]::SendWait('^+b')
$deadline = [DateTime]::UtcNow.AddSeconds(30)
while (@(Get-ChildItem $backup.FullName -File -Recurse -Filter '*.zip.gpg').Count -le $prior.Count) {
    if ($proc.HasExited -or [DateTime]::UtcNow -gt $deadline) { throw 'No new encrypted backup after upgrade' }
    Start-Sleep -Milliseconds 500
}
Write-Host 'Verified new encrypted backup after upgrade'
Start-Sleep -Seconds 2
& "$PSScriptRoot/windows-damaged-restore.ps1" $backup.FullName '*.zip.gpg' $fixture
foreach ($key in '%f','b','r') {
    [System.Windows.Forms.SendKeys]::SendWait($key)
    Start-Sleep -Milliseconds 600
}
Press-Button 'RestoreandOpen'
$null = Find-Control 'successful encrypted restore' { $_.Current.Name -match '^The backup was restored into:' }
Press-Button 'OpenRestoredProject'
$deadline = [DateTime]::UtcNow.AddSeconds(30)
do {
    Start-Sleep -Milliseconds 500
    $folders = @(Get-ChildItem -LiteralPath $env:RUNNER_TEMP -Directory -Filter 'Harbor Test (restored *)')
    if ($proc.HasExited -or [DateTime]::UtcNow -gt $deadline) { throw "Encrypted restore transition failed, folders $($folders.Count)" }
} until ($folders.Count -eq 1 -and !(Test-Path $sourceLock) -and (Test-Path (Join-Path $folders[0].FullName 'Harbor Test.quillbinder/settings/lock')))
$restored = Join-Path $folders[0].FullName 'Harbor Test.quillbinder'
$marker = Get-Content -Raw (Join-Path $restored 'encryption.json') | ConvertFrom-Json
if (!$marker.encryptedProject -or $marker.converting -or $marker.writerKey -ne $state.writerKey -or $marker.recoveryKey -ne $state.recoveryKey) { throw 'Restored project encryption state mismatch' }
Start-Sleep -Seconds 2
$env:QB_VERIFY_RESTORED = $restored
$proc.Refresh()
if (!$proc.CloseMainWindow() -or !$proc.WaitForExit(30000) -or $proc.ExitCode -ne 0 -or (Test-Path (Join-Path $fixture 'settings/lock'))) { throw 'Upgraded shutdown failed' }
@($writer, $recovery) | python -I harness/tools/windows-wizard-check.py
if ($LASTEXITCODE) { throw 'Post-upgrade recovery failed' }
if (Test-Path (Join-Path $restored 'settings/lock')) { throw 'Stale restored lock' }
Write-Host 'Verified separate encrypted restore and clean shutdown'
