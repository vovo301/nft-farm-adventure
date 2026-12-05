; ShapeXpert - instalador (Inno Setup 6.3 ou superior)
; Gerado pelo build.bat. Para compilar manualmente: ISCC.exe installer\ShapeXpert.iss

#define AppName      "ShapeXpert"
#define AppVersion   "1.0.0"
#define AppPublisher "YourCompany"
#define VstBundle    "..\build\ShapeXpert_artefacts\Release\VST3\ShapeXpert.vst3"

[Setup]
AppId={{3F8A1C64-7B2E-4E95-A1D3-8C5F2B7E9A41}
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
OutputBaseFilename=ShapeXpert-Setup-{#AppVersion}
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
Type: filesandordirs; Name: "{commoncf64}\VST3\ShapeXpert.vst3"

[Files]
Source: "{#VstBundle}\*"; DestDir: "{commoncf64}\VST3\ShapeXpert.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\ShapeXpert.vst3"

[Messages]
brazilianportuguese.FinishedLabel=O ShapeXpert foi instalado em C:\Program Files\Common Files\VST3.%n%nAbra sua DAW e faca um novo scan de plugins VST3.
