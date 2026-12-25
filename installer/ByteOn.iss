; ByteOn – System Monitor Inno Setup 6 Script
; Optional reproducible script for Inno Setup users (native ByteOnSetup.exe is also built via CMake).

[Setup]
AppId={{8D624912-3A55-4B21-9A74-B82E001C1001}
AppName=ByteOn – System Monitor
AppVersion=1.0.2
AppPublisher=ByteOn
DefaultDirName={localappdata}\Programs\ByteOn
DefaultGroupName=ByteOn System Monitor
PrivilegesRequired=lowest
OutputDir=..\dist
OutputBaseFilename=ByteOn-1.0.2-win64-innosetup
SetupIconFile=..\branding\ico\byteon-installer.ico
UninstallDisplayIcon={app}\ByteOn.exe
Compression=lzma2/max
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
LicenseFile=..\LICENSE

[Tasks]
Name: "startup"; Description: "Start ByteOn automatically with Windows"; Flags: unchecked
Name: "startup_minimized"; Description: "Start minimized to tray when launched at Windows startup"; Flags: checked

[Files]
Source: "..\dist\ByteOn-x64\ByteOn.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\dist\ByteOn-x64\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\dist\ByteOn-x64\THIRD_PARTY_NOTICES.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\dist\ByteOn-x64\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\dist\ByteOn-x64\branding\*"; DestDir: "{app}\branding"; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{group}\ByteOn System Monitor"; Filename: "{app}\ByteOn.exe"

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "ByteOnSystemMonitor"; ValueData: """{app}\ByteOn.exe"" --minimized"; Flags: uninsdeletevalue; Tasks: startup and startup_minimized
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "ByteOnSystemMonitor"; ValueData: """{app}\ByteOn.exe"""; Flags: uninsdeletevalue; Tasks: startup and not startup_minimized

[Run]
Filename: "{app}\ByteOn.exe"; Description: "Launch ByteOn – System Monitor"; Flags: nowait postinstall skipifsilent
