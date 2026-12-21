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
$install = Start-Process $setup -ArgumentList "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /LANG=english /DIR=`"$dir`"" -PassThru -Wait
if ($install.ExitCode) { throw 'Setup failed' }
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
$null = Find-Control 'component notice' { $_.Current.Name -match '^These parts are now part of the program and are switched on: [^\r\n]+\. Help > Add-ons and Updates > Add-on Manager switches each of them off\.$' }
Press-Button 'OK'
Start-Sleep -Seconds 3
if (!(Test-Path (Join-Path $fixture 'settings/lock'))) { throw 'Fixture not open' }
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
@($writer, $recovery) | python -I harness/tools/windows-wizard-check.py
if ($LASTEXITCODE) { throw 'Independent export check failed' }
