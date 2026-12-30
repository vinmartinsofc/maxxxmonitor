; Inno Setup script for MaXXXMonitor (optional GUI wizard installer)
; Compile with Inno Setup (ISCC.exe) after building Release:
;   iscc installer\MaXXXMonitor.iss

[Setup]
AppName=MaXXXMonitor
AppVersion=0.5.0
AppPublisher=vinmartinsofc
DefaultDirName={localappdata}\Programs\MaXXXMonitor
DefaultGroupName=MaXXXMonitor
PrivilegesRequired=lowest
OutputDir=..\build\installer
OutputBaseFilename=MaXXXMonitor-Setup-0.5.0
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

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "MaXXXMonitor"; ValueData: """{app}\MaXXXMonitor.exe"""; Tasks: autostart; Flags: uninsdeletevalue

[Run]
Filename: "{app}\MaXXXMonitor.exe"; Description: "Launch MaXXXMonitor"; Flags: nowait postinstall skipifsilent
