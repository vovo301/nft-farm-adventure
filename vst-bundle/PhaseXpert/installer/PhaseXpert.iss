; PhaseXpert - instalador (Inno Setup 6.3 ou superior)
; Gerado pelo build.bat. Para compilar manualmente: ISCC.exe installer\PhaseXpert.iss

#define AppName      "PhaseXpert"
#define AppVersion   "1.0.2"
#define AppPublisher "YourCompany"
#define VstBundle    "..\build\PhaseXpert_artefacts\Release\VST3\PhaseXpert.vst3"

[Setup]
; Se voce tem o .iss da versao 0.6, copie o AppId de la para cima deste,
; assim o instalador novo atualiza o antigo em vez de criar outra entrada.
AppId={{6B1E3A52-8F4C-4D2B-9E61-2C7A5D9F0B13}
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
OutputBaseFilename=PhaseXpert-Setup-{#AppVersion}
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
Type: filesandordirs; Name: "{commoncf64}\VST3\PhaseXpert.vst3"

[Files]
Source: "{#VstBundle}\*"; DestDir: "{commoncf64}\VST3\PhaseXpert.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\PhaseXpert.vst3"

[Messages]
brazilianportuguese.FinishedLabel=O PhaseXpert foi instalado em C:\Program Files\Common Files\VST3.%n%nAbra sua DAW e faca um novo scan de plugins VST3.
