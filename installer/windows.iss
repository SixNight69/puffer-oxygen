; Inno Setup script: PufferOxygen VST3 installer for Windows (Ableton Live, FL Studio, Cubase, ...)
#define AppVer "1.1.0"

[Setup]
AppId={{3D8F7B20-6C1E-4A9B-B5F2-0FF5E0A1B001}
AppName=PufferOxygen
AppVersion={#AppVer}
AppPublisher=RiotAudio
DefaultDirName={autopf}\RiotAudio\PufferOxygen
DisableDirPage=yes
DisableProgramGroupPage=yes
OutputDir=..\dist
OutputBaseFilename=PufferOxygen-{#AppVer}-win-setup
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
Compression=lzma2
SolidCompression=yes
WizardStyle=modern

[Files]
Source: "..\build-win\PufferOxygen_artefacts\Release\VST3\PufferOxygen.vst3\*"; DestDir: "{commoncf64}\VST3\PufferOxygen.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\PufferOxygen.vst3"
