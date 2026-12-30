# Installs MaXXXMonitor for the current user (no admin privileges required).
param(
    [switch]$StartWithWindows,
    [switch]$InstallPawnIO,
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

$pawnIoDll = Join-Path $env:ProgramFiles "PawnIO\PawnIOLib.dll"
if ($InstallPawnIO -and -not (Test-Path $pawnIoDll)) {
    Write-Host "Installing PawnIO driver via winget (Administrator prompt may appear)..." -ForegroundColor Cyan
    winget install --id namazso.PawnIO --accept-package-agreements --accept-source-agreements
}

$hasPawnIo = Test-Path $pawnIoDll
if ($hasPawnIo) {
    # Set SLDF_RUNAS_USER flag on the Start Menu shortcut so PawnIO MSR access works.
    $bytes = [System.IO.File]::ReadAllBytes($shortcutPath)
    $bytes[0x15] = $bytes[0x15] -bor 0x20
    [System.IO.File]::WriteAllBytes($shortcutPath, $bytes)
}

if ($StartWithWindows) {
    $isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole(
        [Security.Principal.WindowsBuiltInRole]::Administrator)
    if ($hasPawnIo -and $isAdmin) {
        schtasks.exe /Create /TN "MaXXXMonitor" /TR "`"$targetExe`"" /SC ONLOGON /RL HIGHEST /F | Out-Null
        Remove-ItemProperty -Path "HKCU:\Software\Microsoft\Windows\CurrentVersion\Run" -Name "MaXXXMonitor" -ErrorAction SilentlyContinue
        Write-Host "Created elevated logon Scheduled Task 'MaXXXMonitor'" -ForegroundColor Green
    } else {
        Set-ItemProperty -Path "HKCU:\Software\Microsoft\Windows\CurrentVersion\Run" -Name "MaXXXMonitor" -Value "`"$targetExe`""
    }
}

Write-Host "Installed MaXXXMonitor to $installDir" -ForegroundColor Green
Write-Host "Start Menu shortcut created at $shortcutPath" -ForegroundColor Green

if ($LaunchAfterInstall) {
    if ($hasPawnIo) {
        try {
            Start-Process -FilePath $targetExe -Verb RunAs
        } catch {
            Start-Process -FilePath $targetExe
        }
    } else {
        Start-Process -FilePath $targetExe
    }
}
