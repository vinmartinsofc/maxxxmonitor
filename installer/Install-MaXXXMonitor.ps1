# Installs MaXXXMonitor for the current user (no admin privileges required).
param(
    [switch]$StartWithWindows,
    [switch]$LaunchAfterInstall = $true
)

$ErrorActionPreference = "Stop"

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot = Split-Path -Parent $scriptDir
$sourceExe = Join-Path $repoRoot "build\Release\MaXXXMonitor.exe"

if (-not (Test-Path $sourceExe)) {
    throw "MaXXXMonitor.exe not found at '$sourceExe'. Build the Release target first: cmake --build build --config Release"
}

$installDir = Join-Path $env:LOCALAPPDATA "Programs\MaXXXMonitor"
$targetExe = Join-Path $installDir "MaXXXMonitor.exe"

# Stop any running instance before overwriting the executable.
Get-Process -Name "MaXXXMonitor" -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Milliseconds 300

New-Item -ItemType Directory -Path $installDir -Force | Out-Null
Copy-Item -Path $sourceExe -Destination $targetExe -Force

# Create Start Menu shortcut
$startMenuDir = Join-Path $env:APPDATA "Microsoft\Windows\Start Menu\Programs"
$shortcutPath = Join-Path $startMenuDir "MaXXXMonitor.lnk"
$wsh = New-Object -ComObject WScript.Shell
$shortcut = $wsh.CreateShortcut($shortcutPath)
$shortcut.TargetPath = $targetExe
$shortcut.WorkingDirectory = $installDir
$shortcut.Description = "MaXXXMonitor - Real-time Windows taskbar system monitor"
$shortcut.Save()

if ($StartWithWindows) {
    Set-ItemProperty -Path "HKCU:\Software\Microsoft\Windows\CurrentVersion\Run" -Name "MaXXXMonitor" -Value "`"$targetExe`""
}

Write-Host "Installed MaXXXMonitor to $installDir" -ForegroundColor Green
Write-Host "Start Menu shortcut created at $shortcutPath" -ForegroundColor Green

if ($LaunchAfterInstall) {
    Start-Process -FilePath $targetExe
}
