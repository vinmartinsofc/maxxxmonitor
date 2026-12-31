; Inno Setup script for MaXXXMonitor (optional GUI wizard installer)
; Compile with Inno Setup (ISCC.exe) after building Release:
;   iscc installer\MaXXXMonitor.iss

[Setup]
AppName=MaXXXMonitor
AppVersion=0.6.2
AppPublisher=vinmartinsofc
DefaultDirName={localappdata}\Programs\MaXXXMonitor
DefaultGroupName=MaXXXMonitor
PrivilegesRequired=lowest
OutputDir=..\build\installer
OutputBaseFilename=MaXXXMonitor-Setup-0.6.2
SetupIconFile=..\resources\maxxxmonitor.ico
UninstallDisplayIcon={app}\MaXXXMonitor.exe
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Files]
Source: "..\build\Release\MaXXXMonitor.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\MaXXXMonitor"; Filename: "{app}\MaXXXMonitor.exe"
Name: "{group}\Uninstall MaXXXMonitor"; Filename: "{uninstallexe}"

[Tasks]
Name: "autostart"; Description: "Start MaXXXMonitor automatically with Windows"; GroupDescription: "Additional options:"
Name: "pawnio"; Description: "Install PawnIO driver for real CPU temperature (requires Administrator)"; GroupDescription: "Additional options:"; Check: not FileExists(ExpandConstant('{commonpf}\PawnIO\PawnIOLib.dll'))

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "MaXXXMonitor"; ValueData: """{app}\MaXXXMonitor.exe"""; Tasks: autostart; Flags: uninsdeletevalue

[Run]
Filename: "powershell.exe"; Parameters: "-NoProfile -ExecutionPolicy Bypass -Command ""winget install --id namazso.PawnIO --accept-package-agreements --accept-source-agreements"""; Tasks: pawnio; Flags: runhidden waituntilterminated skipifsilent
Filename: "{app}\MaXXXMonitor.exe"; Description: "Launch MaXXXMonitor"; Flags: nowait postinstall skipifsilent
