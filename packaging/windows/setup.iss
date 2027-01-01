; packaging\windows\package.ps1 runs this.
[Setup]
AppId={{4C0B7A53-6E0B-4B53-9D0E-0B3C5E6B1F27}
AppName=Dictation
AppVersion={#Version}
AppPublisher=Dictation
SourceDir=..\..
OutputDir=dist
OutputBaseFilename=Dictation-windows-x64-setup
SetupIconFile=app\icon.ico
UninstallDisplayIcon={app}\Dictation.exe
DefaultDirName={autopf}\Dictation
DisableProgramGroupPage=yes
; Installs for the current user, so Windows doesn't ask for an administrator.
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
CloseApplications=yes
WizardStyle=modern

[Files]
Source: "{#Program}"; DestDir: "{app}"; DestName: "Dictation.exe"; Flags: ignoreversion
; What does the steps when somebody calls the agent, and the pointer it shows.
Source: "dist\agent\*.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "dist\runtime\*"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "app\assets\*"; DestDir: "{app}\assets"; Flags: ignoreversion recursesubdirs skipifsourcedoesntexist

[Icons]
Name: "{autoprograms}\Dictation"; Filename: "{app}\Dictation.exe"

[Run]
Filename: "{app}\Dictation.exe"; Description: "Open Dictation"; Flags: nowait postinstall skipifsilent
