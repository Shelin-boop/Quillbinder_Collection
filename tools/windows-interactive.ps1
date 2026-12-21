$ErrorActionPreference = 'Stop'
$setup = (Get-Item installer/*.exe).FullName
$digest = '9fbb8b3c4e82b17a55d8c7b65cf68a84455c601fb55af83bcddc116896e89869'
if ((Get-FileHash $setup).Hash -ne $digest) { throw 'Installer mismatch' }
$name = 'Quillbinder-0.109.0-full-rc10-windows-x64-setup.exe'
New-Item -ItemType Directory dist | Out-Null
Copy-Item $setup "dist/$name"
python tools/update-feed.py --windows-full-only --dist dist --out preview.json --tag test --repo test/fixture --system windows-x64
if ($LASTEXITCODE) { throw 'Offline feed failed' }
$program = (Get-Content preview.json -Raw | ConvertFrom-Json).systems.'windows-x64'.program
$file = $program.setupFull
if ($file.name -cne $name -or $file.sha256 -ne $digest -or $file.size -ne (Get-Item $setup).Length -or $program.setup -or $program.update -or $program.runtime -ne 'win64-qt6.12-msvc-r2') { throw 'Invalid full setup feed' }
Write-Host "Verified unsigned local feed $($file.size) bytes"
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
Add-Type -AssemblyName System.Windows.Forms
$desktop = [System.Windows.Automation.AutomationElement]::RootElement
$env:QB_NO_UPDATE_CHECK = '1'
$env:QB_NO_DIALOGS = '1'
function Wait-Page($hint,$button) {
    $deadline = [DateTime]::UtcNow.AddSeconds(35)
    do {
        Start-Sleep -Milliseconds 500
        $windows = @($desktop.FindAll([System.Windows.Automation.TreeScope]::Children,[System.Windows.Automation.Condition]::TrueCondition) | Where-Object { $_.Current.ClassName -eq 'TWizardForm' -and $_.Current.Name -match 'Quillbinder' })
        if ($windows.Count -ne 1) { continue }
        $controls = $windows[0].FindAll([System.Windows.Automation.TreeScope]::Descendants,[System.Windows.Automation.Condition]::TrueCondition)
        $names = @($controls | ForEach-Object { $_.Current.Name -replace '&','' })
        $buttons = @($controls | Where-Object { ($_.Current.Name -replace '[&> ]','') -eq $button -and $_.Current.IsEnabled })
        if (($names -match $hint) -and $buttons.Count -eq 1) {
            Write-Host "Verified $lang $button page"
            if (!(New-Object -ComObject WScript.Shell).AppActivate($windows[0].Current.ProcessId)) { throw "Focus failed" }
            [System.Windows.Forms.SendKeys]::SendWait("{ENTER}")
            return
        }
    } until ([DateTime]::UtcNow -gt $deadline)
    throw "Expected $lang $button page, windows $($windows.Count), controls $($controls.Count), text $([bool]($names -match $hint)), buttons $($buttons.Count)"
}
foreach ($lang in 'english','german') {
    $dir = Join-Path $env:RUNNER_TEMP "Visible Ä $lang"
    $proc = Start-Process $setup -ArgumentList "/LANG=$lang /DIR=`"$dir`" /NORESTART" -PassThru
    if ($lang -eq 'english') {
        Wait-Page 'This unpacks' 'Next'
        Wait-Page 'Quillbinder will be unpacked' 'Install'
        Wait-Page 'Quillbinder was unpacked' 'Finish'
    } else {
        Wait-Page 'Dies entpackt' 'Weiter'
        Wait-Page 'Quillbinder wird in den folgenden Ordner' 'Installieren'
        Wait-Page 'Quillbinder wurde entpackt' 'Fertigstellen'
    }
    if (!$proc.WaitForExit(30000) -or $proc.ExitCode -or !(Test-Path (Join-Path $dir 'quillbinder.exe'))) { throw 'Interactive installation failed' }
}
