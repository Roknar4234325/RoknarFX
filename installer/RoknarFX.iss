[Setup]
AppId={{8D4F6E2A-9B3C-4E1A-A5D2-7C8F1E3B9A01}
AppName=RoknarFX
AppVersion=0.1.1
AppVerName=RoknarFX 0.1.1
AppPublisher=RoknarFXAudio
DefaultDirName={autopf}\RoknarFX
DefaultGroupName=RoknarFX
DisableProgramGroupPage=yes
InfoBeforeFile=..\KURULUM_VE_VB_CABLE.txt
SetupIconFile=..\assets\roknarfx.ico
OutputDir=..\dist
OutputBaseFilename=RoknarFX-Setup-v0.1.1
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=lowest

[Languages]
Name: "turkish"; MessagesFile: "compiler:Languages\Turkish.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "..\build\RoknarFX_artefacts\Release\RoknarFX.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\KURULUM_VE_VB_CABLE.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\RoknarFX"; Filename: "{app}\RoknarFX.exe"
Name: "{group}\VB-Cable Kurulum Rehberi"; Filename: "{app}\KURULUM_VE_VB_CABLE.txt"
Name: "{autodesktop}\RoknarFX"; Filename: "{app}\RoknarFX.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\RoknarFX.exe"; Description: "{cm:LaunchProgram,RoknarFX}"; Flags: nowait postinstall skipifsilent
Filename: "{app}\KURULUM_VE_VB_CABLE.txt"; Description: "VB-Cable Kurulum Rehberini Ac"; Flags: nowait postinstall skipifsilent shellexec unchecked
