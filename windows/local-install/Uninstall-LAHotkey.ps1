# Removes the locally installed LAHotkey, its shortcuts and its signing certificate.
# Your saved passwords and settings (in %APPDATA%\LAHotkey) are kept unless you add -DeleteData.
param([switch]$DeleteData)
$ErrorActionPreference = 'Continue'
$FriendlyName = 'LAHotkey local signing (David Wu, M.D.)'
$InstallDir = Join-Path $env:LOCALAPPDATA 'Programs\LAHotkey'

Get-Process LAHotkey -ErrorAction SilentlyContinue |
    Where-Object { $_.Path -and $_.Path -like "$InstallDir*" } | Stop-Process -Force

Remove-Item (Join-Path ([Environment]::GetFolderPath('Programs')) 'LAHotkey.lnk') -ErrorAction SilentlyContinue
Remove-Item (Join-Path ([Environment]::GetFolderPath('Desktop')) 'LAHotkey.lnk') -ErrorAction SilentlyContinue
Remove-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run' -Name 'LAHotkey' -ErrorAction SilentlyContinue

# Remove the certificates the installer trusted (Windows asks you to confirm removing them from Root).
$list = Join-Path $InstallDir 'certificates.txt'
$thumbs = @(if (Test-Path $list) { Get-Content $list | Where-Object { $_ } })
foreach ($store in 'My', 'TrustedPublisher', 'Root') {
    Get-ChildItem "Cert:\CurrentUser\$store" | Where-Object {
        $thumbs -contains $_.Thumbprint -or $_.FriendlyName -eq $FriendlyName
    } | ForEach-Object { Remove-Item $_.PSPath -DeleteKey -ErrorAction SilentlyContinue }
}

if ($DeleteData) { Remove-Item (Join-Path $env:APPDATA 'LAHotkey') -Recurse -Force -ErrorAction SilentlyContinue }

# The script may be running from the install folder: delete the folder after it exits.
Start-Process cmd.exe -WindowStyle Hidden -ArgumentList "/c timeout /t 2 >nul & rmdir /s /q `"$InstallDir`""
Write-Host 'LAHotkey has been removed.' -ForegroundColor Green
