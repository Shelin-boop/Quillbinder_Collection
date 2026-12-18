# Test runner dependency only. Never copy into the application distribution.
$ErrorActionPreference = 'Stop'
$installer = Join-Path $env:RUNNER_TEMP 'gpg4win-5.1.2.exe'
# GnuPG.Gpg4win 5.1.2, SHA-256 from the corresponding WinGet installer manifest.
$expected = '6BD36865F951C299E559ECB891F22E19B6FA0F4DFEDC596F73D259F8365408EB'
Write-Output 'Downloading Gpg4win'
curl.exe --fail --silent --show-error --location --max-time 150 --retry 1 --proto '=https' --proto-redir '=https' --output $installer https://files.gpg4win.org/gpg4win-5.1.2.exe
if ($LASTEXITCODE -ne 0) { throw 'Download failed' }
if ((Get-FileHash $installer -Algorithm SHA256).Hash -ne $expected) { throw 'Gpg4win hash mismatch' }
Write-Output 'Checking installer signature'
if ((Get-AuthenticodeSignature $installer).Status -ne 'Valid') { throw 'Invalid installer signature' }
Write-Output 'Installing native GnuPG'
# Install only Gpg4win's bundled GnuPG. The desktop bundle can wait
# for interactive shell integration even in silent mode.
$extract = Join-Path $env:RUNNER_TEMP 'native-gnupg'
7z x $installer "-o$extract" '-ir!gnupg*.exe' -y | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'Cannot unpack Gpg4win' }
$candidates = @(Get-ChildItem $extract -File -Recurse -Filter 'gnupg*.exe')
if ($candidates.Count -ne 1) {
    $candidates | ForEach-Object { Write-Output $_.Name }
    throw 'Expected a single embedded GnuPG setup'
}
Write-Output $candidates[0].Name
$process = Start-Process $candidates[0].FullName -ArgumentList '/S' -PassThru
# Wait for the installer itself. Start-Process -Wait also waits on resident agents.
if (-not $process.WaitForExit(180000)) { throw 'Installer did not exit' }
if ($process.ExitCode -ne 0) { throw 'Gpg4win setup failed' }
foreach ($base in @($env:ProgramFiles, ${env:ProgramFiles(x86)})) {
    $bin = Join-Path $base 'GnuPG\bin'
    $gpg = Join-Path $bin 'gpg.exe'
    if (Test-Path $gpg) {
        & $gpg --version | Select-Object -First 1
        if ($LASTEXITCODE -ne 0) { throw 'Native gpg failed' }
        $bin >> $env:GITHUB_PATH
        return
    }
}
throw 'Native GnuPG was not installed in a supported folder'
