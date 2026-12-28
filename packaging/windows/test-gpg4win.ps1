# Test runner dependency only. Never copy into the application distribution.
$ErrorActionPreference = 'Stop'
$installer = Join-Path $env:RUNNER_TEMP 'gpg4win-5.1.2.exe'
# GnuPG.Gpg4win 5.1.2, SHA-256 from the corresponding WinGet installer manifest.
$expected = '6BD36865F951C299E559ECB891F22E19B6FA0F4DFEDC596F73D259F8365408EB'
# (a connection that is cut off is tried again: it ended a whole run in its fourth minute)
Write-Output 'Downloading Gpg4win'
curl.exe --fail --silent --show-error --location --max-time 150 --retry 4 --retry-delay 10 --retry-all-errors --proto '=https' --proto-redir '=https' --output $installer https://files.gpg4win.org/gpg4win-5.1.2.exe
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
# Extract the signed bundle's runtime in the ephemeral job. Neither
# installer needs to modify the runner or integrate with the desktop.
$runtime = Join-Path $env:RUNNER_TEMP 'native-gnupg-runtime'
7z x $candidates[0].FullName "-o$runtime" -y | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'Cannot extract GnuPG' }
$programs = @(Get-ChildItem $runtime -File -Recurse -Filter 'gpg.exe')
if ($programs.Count -ne 1) { throw 'Expected one native gpg.exe' }
$bin = $programs[0].DirectoryName
$version = & $programs[0].FullName --version
if ($LASTEXITCODE -ne 0 -or $version[0] -notmatch 'GnuPG') { throw 'Native gpg failed' }
Write-Output $version[0]
foreach ($tool in @('gpg-agent.exe','gpgconf.exe')) {
    if (-not (Test-Path (Join-Path $bin $tool))) { throw "Missing $tool" }
}
"QB_NATIVE_GPG=$bin" >> $env:GITHUB_ENV
$bin >> $env:GITHUB_PATH
