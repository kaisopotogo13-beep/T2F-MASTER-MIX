; Installateur Windows de T2F Master Mix (Inno Setup)
#define AppName "T2F Master Mix"
#define AppVersion "1.7.0"
#define BuildDir "..\build\T2FMasterMix_artefacts\Release"

[Setup]
AppId={{6F2C1B7A-3D4E-4F1A-9B8C-2F1A5E7D9C01}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=T2F Master Mix
DefaultDirName={autopf}\T2F Audio\T2F Master Mix
DefaultGroupName=T2F Master Mix
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=..\
OutputBaseFilename=T2F-Master-Mix-Installer-Windows
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
SetupIconFile=
UninstallDisplayName={#AppName}
LicenseFile=..\LICENSE

[Languages]
Name: "french"; MessagesFile: "compiler:Languages\French.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Types]
Name: "full"; Description: "Installation complète (recommandé)"
Name: "custom"; Description: "Installation personnalisée"; Flags: iscustom

[Components]
Name: "vst3"; Description: "Plugin VST3 (FL Studio, Ableton, Cubase, Reaper, Studio One...)"; Types: full custom; Flags: fixed
Name: "app"; Description: "Application autonome (sans logiciel de musique)"; Types: full

[Files]
; le plugin VST3 va dans le dossier standard que tous les logiciels scannent
Source: "{#BuildDir}\VST3\T2F Master Mix.vst3\*"; DestDir: "{commoncf64}\VST3\T2F Master Mix.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#BuildDir}\Standalone\T2F Master Mix.exe"; DestDir: "{app}"; Components: app; Flags: ignoreversion

[Icons]
Name: "{group}\T2F Master Mix"; Filename: "{app}\T2F Master Mix.exe"; Components: app
Name: "{autodesktop}\T2F Master Mix"; Filename: "{app}\T2F Master Mix.exe"; Components: app; Tasks: desktopicon
Name: "{group}\Désinstaller T2F Master Mix"; Filename: "{uninstallexe}"

[Tasks]
Name: "desktopicon"; Description: "Créer un raccourci sur le Bureau (application autonome)"; Components: app

[Messages]
french.FinishedLabel=T2F Master Mix est installé.%n%nDans FL Studio : menu OPTIONS > Manage plugins > bouton "Find more plugins", puis coche T2F Master Mix. Il apparaît ensuite dans la liste des effets.

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\T2F Master Mix.vst3"
