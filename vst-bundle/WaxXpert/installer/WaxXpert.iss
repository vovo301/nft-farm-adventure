; WaxXpert - instalador (Inno Setup 6.3 ou superior)
; Gerado pelo build.bat. Para compilar manualmente: ISCC.exe installer\WaxXpert.iss

#define AppName      "WaxXpert"
#define AppVersion   "1.5.0"
#define AppPublisher "YourCompany"
#define VstBundle    "..\build\WaxXpert_artefacts\Release\VST3\WaxXpert.vst3"

[Setup]
AppId={{5E1A9C3D-7B24-4F86-A0D1-93C2E6B84F17}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppPublisher}
DefaultDirName={commoncf64}\VST3
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyPage=no
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir=..\dist
OutputBaseFilename=WaxXpert-Setup-{#AppVersion}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName={#AppName} {#AppVersion} (VST3)
CloseApplications=yes

[Languages]
Name: "brazilianportuguese"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[InstallDelete]
; remove restos da versao anterior antes de copiar a nova
Type: filesandordirs; Name: "{commoncf64}\VST3\WaxXpert.vst3"

[Files]
Source: "{#VstBundle}\*"; DestDir: "{commoncf64}\VST3\WaxXpert.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\WaxXpert.vst3"

[Messages]
brazilianportuguese.FinishedLabel=O WaxXpert foi instalado em C:\Program Files\Common Files\VST3.%n%nAbra sua DAW e faca um novo scan de plugins VST3.
