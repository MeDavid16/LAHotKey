# Installs LAHotkey for the current Windows user, signed as "David Wu, M.D." so Windows
# shows your name instead of "Unknown publisher".
#
# What it does:
#   1. Creates a code-signing certificate named "David Wu, M.D." (only on this PC).
#   2. Tells this PC to trust that certificate. Windows asks you to confirm this ONCE.
#   3. Signs LAHotkey.exe with it, then deletes the signing key (so nothing else can ever be signed with it).
#   4. Copies LAHotkey to %LOCALAPPDATA%\Programs\LAHotkey, removes the "downloaded from the internet"
#      mark, and adds Start menu (and optional desktop) shortcuts.
# No administrator rights needed.
param(
    [string]$Exe = (Join-Path $PSScriptRoot 'LAHotkey.exe'),
    [switch]$NoDesktopShortcut,
    [switch]$KeepSigningKey   # keep the key to sign future updates without a new trust prompt
)
$ErrorActionPreference = 'Stop'
$FriendlyName = 'LAHotkey local signing (David Wu, M.D.)'
$InstallDir = Join-Path $env:LOCALAPPDATA 'Programs\LAHotkey'
$Target = Join-Path $InstallDir 'LAHotkey.exe'

function Say($msg) { Write-Host "  $msg" }
Write-Host "`nInstalling LAHotkey...`n" -ForegroundColor Cyan

if (-not (Test-Path $Exe)) { throw "LAHotkey.exe was not found next to this script ($Exe)." }

# Close a running copy from the install folder so the file can be replaced.
Get-Process LAHotkey -ErrorAction SilentlyContinue |
    Where-Object { $_.Path -and $_.Path -ieq $Target } |
    ForEach-Object { Say 'Closing the running copy of LAHotkey...'; $_.CloseMainWindow() | Out-Null; Start-Sleep 1; if (-not $_.HasExited) { $_.Kill() } }

# 1. Certificate (reuse a kept one if present)
$cert = Get-ChildItem Cert:\CurrentUser\My -CodeSigningCert -ErrorAction SilentlyContinue |
    Where-Object { $_.FriendlyName -eq $FriendlyName -and $_.HasPrivateKey -and $_.NotAfter -gt (Get-Date) } |
    Select-Object -First 1
if (-not $cert) {
    Say 'Creating your signing certificate "David Wu, M.D."...'
    $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject 'CN="David Wu, M.D.", O="David Wu, M.D."' `
        -FriendlyName $FriendlyName -CertStoreLocation Cert:\CurrentUser\My `
        -KeyAlgorithm RSA -KeyLength 3072 -HashAlgorithm SHA256 -KeyExportPolicy NonExportable `
        -NotAfter (Get-Date).AddYears(10)
}

# 2. Trust it on this PC (Root asks for confirmation once; TrustedPublisher does not)
$cer = Join-Path $env:TEMP 'LAHotkey-signing.cer'
Export-Certificate -Cert $cert -FilePath $cer | Out-Null
foreach ($store in 'Root', 'TrustedPublisher') {
    if (-not (Get-ChildItem "Cert:\CurrentUser\$store" | Where-Object Thumbprint -eq $cert.Thumbprint)) {
        if ($store -eq 'Root') {
            Say 'Windows will now ask you to confirm the certificate. Click YES.'
        }
        Import-Certificate -FilePath $cer -CertStoreLocation "Cert:\CurrentUser\$store" | Out-Null
    }
}
Remove-Item $cer -ErrorAction SilentlyContinue

# 3. Copy, unblock and sign
New-Item -ItemType Directory -Force -Path $InstallDir | Out-Null
Copy-Item $Exe $Target -Force
Unblock-File $Target
Say 'Signing LAHotkey.exe as "David Wu, M.D."...'
$sig = $null
try {
    $sig = Set-AuthenticodeSignature -FilePath $Target -Certificate $cert -HashAlgorithm SHA256 `
        -TimestampServer 'http://timestamp.digicert.com'
} catch { $sig = $null }
if (-not $sig -or $sig.Status -ne 'Valid') {
    # No internet for the timestamp server: sign without a timestamp (still valid for 10 years).
    $sig = Set-AuthenticodeSignature -FilePath $Target -Certificate $cert -HashAlgorithm SHA256
}
if ($sig.Status -ne 'Valid') { throw "Signing failed: $($sig.StatusMessage)" }

if (-not $KeepSigningKey) {
    # The public certificate stays trusted; the private key is deleted so it can't sign anything else.
    Remove-Item "Cert:\CurrentUser\My\$($cert.Thumbprint)" -DeleteKey -ErrorAction SilentlyContinue
}

# 4. Shortcuts
$shell = New-Object -ComObject WScript.Shell
$links = @(Join-Path ([Environment]::GetFolderPath('Programs')) 'LAHotkey.lnk')
if (-not $NoDesktopShortcut) { $links += Join-Path ([Environment]::GetFolderPath('Desktop')) 'LAHotkey.lnk' }
foreach ($l in $links) {
    $s = $shell.CreateShortcut($l)
    $s.TargetPath = $Target
    $s.WorkingDirectory = $InstallDir
    $s.Description = 'Press a hotkey to automatically enter your password.'
    $s.Save()
}
Copy-Item (Join-Path $PSScriptRoot 'Uninstall-LAHotkey.ps1') $InstallDir -Force -ErrorAction SilentlyContinue
# Remember every certificate this installer trusted, so the uninstaller removes exactly those.
Add-Content (Join-Path $InstallDir 'certificates.txt') $cert.Thumbprint

Write-Host "`nDone. LAHotkey is installed and signed by David Wu, M.D." -ForegroundColor Green
Say "Folder: $InstallDir"
Say 'Open it from the Start menu or the desktop shortcut.'
Start-Process $Target
