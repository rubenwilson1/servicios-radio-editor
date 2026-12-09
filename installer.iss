; Servicios Radio Editor installer (Inno Setup 6, free for commercial use: jrsoftware.org).
; Native, keyboard- and screen-reader-accessible wizard.
[Setup]
AppName=Servicios Radio Editor
AppVersion=0.7.0
AppPublisher=Servicios de Radio
DefaultDirName={autopf}\Servicios Radio Editor
DefaultGroupName=Servicios Radio Editor
OutputDir=installer-output
OutputBaseFilename=ServiciosRadioEditor-Setup
Compression=lzma2
WizardStyle=modern
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
UninstallDisplayName=Servicios Radio Editor

[Languages]
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"

[Files]
Source: "build\Release\servicios_radio_editor.exe"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\Servicios Radio Editor"; Filename: "{app}\servicios_radio_editor.exe"
Name: "{autodesktop}\Servicios Radio Editor"; Filename: "{app}\servicios_radio_editor.exe"
