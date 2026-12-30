# Uninstalls MaXXXMonitor for the current user.
$ErrorActionPreference = "Stop"

Get-Process -Name "MaXXXMonitor" -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Milliseconds 300

$installDir = Join-Path $env:LOCALAPPDATA "Programs\MaXXXMonitor"
if (Test-Path $installDir) {
    Remove-Item -Path $installDir -Recurse -Force
    Write-Host "Removed $installDir" -ForegroundColor Yellow
}

$shortcutPath = Join-Path $env:APPDATA "Microsoft\Windows\Start Menu\Programs\MaXXXMonitor.lnk"
if (Test-Path $shortcutPath) {
    Remove-Item -Path $shortcutPath -Force
    Write-Host "Removed Start Menu shortcut" -ForegroundColor Yellow
}

schtasks.exe /Delete /TN "MaXXXMonitor" /F 2>$null | Out-Null
Remove-ItemProperty -Path "HKCU:\Software\Microsoft\Windows\CurrentVersion\Run" -Name "MaXXXMonitor" -ErrorAction SilentlyContinue
Write-Host "MaXXXMonitor uninstalled." -ForegroundColor Green
