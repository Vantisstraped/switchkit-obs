# Installs SwitchKit for OBS Studio (Windows, OBS 30 or newer).
# Right-click > Run with PowerShell, or: powershell -ExecutionPolicy Bypass -File install.ps1
$ErrorActionPreference = "Stop"
$from = Join-Path $PSScriptRoot "switchkit"
if (-not (Test-Path "$from\bin\64bit\switchkit.dll")) { throw "Put install.ps1 next to the 'switchkit' folder from the zip." }
if (Get-Process obs64 -ErrorAction SilentlyContinue) { Write-Host "Close OBS first, then run this again."; exit 1 }
$dest = "$env:ProgramData\obs-studio\plugins\switchkit"
New-Item -ItemType Directory -Force $dest | Out-Null
Copy-Item -Recurse -Force "$from\*" $dest
Write-Host "SwitchKit installed to $dest"
Write-Host "Open OBS: look for the 'App Audio' panel (Docks menu) and Tools > Coming from Streamlabs?"
