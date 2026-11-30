# Backup way to build the Store package on Windows with Microsoft's own MakeAppx tool.
# Only needed if Partner Center ever rejects the .msix made by build_msix.py.
# Needs the Windows SDK (free): https://developer.microsoft.com/windows/downloads/windows-sdk/
#
#   powershell -ExecutionPolicy Bypass -File build_msix_windows.ps1 `
#     -Name "12345DavidWu.LAHotkey" -Publisher "CN=XXXXXXXX-..." -PublisherDisplayName "David Wu"
param(
  [Parameter(Mandatory)] [string]$Name,
  [Parameter(Mandatory)] [string]$Publisher,
  [Parameter(Mandatory)] [string]$PublisherDisplayName,
  [string]$Version = "2.4.0.0",
  [string]$Exe = "$PSScriptRoot\..\dist\LAHotkey.exe"
)
$ErrorActionPreference = "Stop"

$makeappx = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\makeappx.exe" -ErrorAction SilentlyContinue |
  Sort-Object FullName -Descending | Select-Object -First 1
if (-not $makeappx) { throw "MakeAppx.exe not found. Install the Windows SDK first." }

$layout = Join-Path $env:TEMP "LAHotkey-msix-layout"
Remove-Item $layout -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory "$layout\Assets" | Out-Null
Copy-Item $Exe "$layout\LAHotkey.exe"
Copy-Item "$PSScriptRoot\Assets\*.png" "$layout\Assets\"

function XmlEscape([string]$s) { [System.Security.SecurityElement]::Escape($s) }
$manifest = Get-Content "$PSScriptRoot\AppxManifest.template.xml" -Raw
$manifest = $manifest.Replace("{{IDENTITY_NAME}}", (XmlEscape $Name)).Replace("{{PUBLISHER}}", (XmlEscape $Publisher))
$manifest = $manifest.Replace("{{PUBLISHER_DISPLAY_NAME}}", (XmlEscape $PublisherDisplayName)).Replace("{{VERSION}}", $Version)
[IO.File]::WriteAllText("$layout\AppxManifest.xml", $manifest, (New-Object Text.UTF8Encoding $false))

New-Item -ItemType Directory "$PSScriptRoot\out" -Force | Out-Null
$out = "$PSScriptRoot\out\LAHotkey_${Version}_x64.msix"
& $makeappx.FullName pack /o /d $layout /p $out
if ($LASTEXITCODE -ne 0) { throw "MakeAppx failed." }
Write-Host "Built $out"
