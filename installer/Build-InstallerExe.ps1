# Packages build\Release\MaXXXMonitor.exe (or build\MaXXXMonitor.exe) into a standalone
# self-extracting setup executable (build\installer\MaXXXMonitor-Setup-0.6.2.exe) using
# Windows' built-in IExpress tool (no third-party tools required).
$ErrorActionPreference = "Stop"

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot = Split-Path -Parent $scriptDir
$releaseExe = Join-Path $repoRoot "build\Release\MaXXXMonitor.exe"
if (-not (Test-Path $releaseExe)) {
    $fallbackExe = Join-Path $repoRoot "build\MaXXXMonitor.exe"
    if (Test-Path $fallbackExe) {
        $releaseExe = $fallbackExe
    }
}
$installPs1 = Join-Path $scriptDir "Install-MaXXXMonitor.ps1"

if (-not (Test-Path $releaseExe)) {
    throw "MaXXXMonitor.exe not found at '$releaseExe'. Build Release first: cmake --build build --config Release"
}

$outDir = Join-Path $repoRoot "build\installer"
New-Item -ItemType Directory -Path $outDir -Force | Out-Null

$stagingDir = Join-Path $outDir "staging"
if (Test-Path $stagingDir) {
    Remove-Item $stagingDir -Recurse -Force
}
New-Item -ItemType Directory -Path (Join-Path $stagingDir "build\Release") -Force | Out-Null
New-Item -ItemType Directory -Path (Join-Path $stagingDir "installer") -Force | Out-Null

Copy-Item $releaseExe (Join-Path $stagingDir "build\Release\MaXXXMonitor.exe") -Force
Copy-Item $installPs1 (Join-Path $stagingDir "installer\Install-MaXXXMonitor.ps1") -Force

$setupExe = Join-Path $outDir "MaXXXMonitor-Setup-0.6.2.exe"
$sedPath = Join-Path $outDir "MaXXXMonitor.sed"

$sedContent = @"
[Version]
Class=IEXPRESS
SEDVersion=3
[Options]
PackagePurpose=InstallApp
ShowInstallProgramWindow=1
HideExtractAnimation=1
UseLongFileName=1
InsideCompressed=0
CAB_FixedSize=0
CAB_ResvCodeSigning=0
RebootMode=N
InstallPrompt=Install MaXXXMonitor v0.6.2 for the current user?
DisplayLicense=
FinishMessage=MaXXXMonitor v0.6.2 has been installed and launched.
TargetName=$setupExe
FriendlyName=MaXXXMonitor v0.6.2 Setup
AppLaunched=powershell.exe -ExecutionPolicy Bypass -File installer\Install-MaXXXMonitor.ps1
PostInstallCmd=<None>
AdminQuietInstCmd=
UserQuietInstCmd=
SourceFiles=SourceFiles
[Strings]
FILE0="MaXXXMonitor.exe"
FILE1="Install-MaXXXMonitor.ps1"
[SourceFiles]
SourceFiles0=$stagingDir\build\Release
SourceFiles1=$stagingDir\installer
[SourceFiles0]
%FILE0%=
[SourceFiles1]
%FILE1%=
"@

# Note: IExpress flattens extracted files into one temp folder, so use a flat wrapper batch/cmd.
Remove-Item $stagingDir -Recurse -Force
New-Item -ItemType Directory -Path $stagingDir -Force | Out-Null
Copy-Item $releaseExe (Join-Path $stagingDir "MaXXXMonitor.exe") -Force

$flatInstallCmd = @'
@echo off
setlocal
set "TARGET=%LOCALAPPDATA%\Programs\MaXXXMonitor"
taskkill /F /IM MaXXXMonitor.exe >nul 2>&1
if not exist "%TARGET%" mkdir "%TARGET%"
copy /Y "%~dp0MaXXXMonitor.exe" "%TARGET%\MaXXXMonitor.exe" >nul
powershell -NoProfile -ExecutionPolicy Bypass -Command "$s=(New-Object -ComObject WScript.Shell).CreateShortcut('%APPDATA%\Microsoft\Windows\Start Menu\Programs\MaXXXMonitor.lnk');$s.TargetPath='%TARGET%\MaXXXMonitor.exe';$s.WorkingDirectory='%TARGET%';$s.Description='MaXXXMonitor';$s.Save()"
if exist "%ProgramFiles%\PawnIO\PawnIOLib.dll" (
    powershell -NoProfile -ExecutionPolicy Bypass -Command "$p='%APPDATA%\Microsoft\Windows\Start Menu\Programs\MaXXXMonitor.lnk'; $b=[System.IO.File]::ReadAllBytes($p); $b[0x15]=$b[0x15] -bor 0x20; [System.IO.File]::WriteAllBytes($p,$b); Start-Process '%TARGET%\MaXXXMonitor.exe' -Verb RunAs"
) else (
    start "" "%TARGET%\MaXXXMonitor.exe"
)
'@
Set-Content -Path (Join-Path $stagingDir "install.cmd") -Value $flatInstallCmd -Encoding ASCII

$sedContent = @"
[Version]
Class=IEXPRESS
SEDVersion=3
[Options]
PackagePurpose=InstallApp
ShowInstallProgramWindow=0
HideExtractAnimation=1
UseLongFileName=1
InsideCompressed=0
CAB_FixedSize=0
CAB_ResvCodeSigning=0
RebootMode=N
InstallPrompt=Install MaXXXMonitor v0.6.2 for the current user?
DisplayLicense=
FinishMessage=MaXXXMonitor v0.6.2 has been installed and launched.
TargetName=$setupExe
FriendlyName=MaXXXMonitor v0.6.2 Setup
AppLaunched=cmd.exe /c install.cmd
PostInstallCmd=<None>
AdminQuietInstCmd=
UserQuietInstCmd=
SourceFiles=SourceFiles
[Strings]
FILE0="MaXXXMonitor.exe"
FILE1="install.cmd"
[SourceFiles]
SourceFiles0=$stagingDir
[SourceFiles0]
%FILE0%=
%FILE1%=
"@

Set-Content -Path $sedPath -Value $sedContent -Encoding ASCII
$proc = Start-Process -FilePath "iexpress.exe" -ArgumentList "/N", "MaXXXMonitor.sed" -WorkingDirectory $outDir -Wait -PassThru
if ($proc.ExitCode -ne 0) {
    throw "IExpress failed with exit code $($proc.ExitCode)"
}

Write-Host "Standalone installer created: $setupExe" -ForegroundColor Green
