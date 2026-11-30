; Milly Windows-Installer im Milly-Design (Inno Setup 6)
; Aufruf normalerweise ueber werkzeuge\installer_bauen.ps1

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif

#ifndef QuellOrdner
  #define QuellOrdner "..\..\ergebnisse\Milly_Koop"
#endif

#ifndef AusgabeOrdner
  #define AusgabeOrdner "..\..\ergebnisse"
#endif

#ifndef AusgabeName
  #define AusgabeName "Milly_Setup"
#endif

[Setup]
AppId={{8D6B5F4A-7C91-4B3D-9A1F-6E4C2D9F1A8B}
AppName=Milly
AppVersion={#AppVersion}
AppVerName=Milly ({#AppVersion})
AppPublisher=Ammar Nashar (SecretLUL)
AppPublisherURL=https://milly.ammarnashar.dev
AppSupportURL=https://github.com/SecretLUL/milly
AppUpdatesURL=https://github.com/SecretLUL/milly/releases
DefaultDirName={autopf}\Milly
DefaultGroupName=Milly
DisableProgramGroupPage=yes
DisableWelcomePage=no
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#AusgabeOrdner}
OutputBaseFilename={#AusgabeName}
SetupIconFile=milly.ico
UninstallDisplayIcon={app}\Milly.exe
UninstallDisplayName=Milly
Compression=lzma2/ultra64
SolidCompression=yes

; Milly Dark-Look
WizardStyle=modern dark includetitlebar
WizardBackColor=#0C1014
WizardImageFile=wizard_seite.bmp,wizard_seite_200.bmp
WizardSmallImageFile=wizard_kopf.bmp,wizard_kopf_200.bmp
WizardImageStretch=yes

[Languages]
Name: "german"; MessagesFile: "compiler:Languages\German.isl"

[Messages]
german.BeveledLabel=Milly · Open Source (GPL-3.0) · Auto-Update

[Tasks]
Name: "desktopicon"; Description: "Desktop-Verknüpfung erstellen"; GroupDescription: "Zusätzliche Verknüpfungen:"
Name: "startmenuicon"; Description: "Startmenü-Verknüpfung erstellen"; GroupDescription: "Zusätzliche Verknüpfungen:"

[Files]
Source: "{#QuellOrdner}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\Milly"; Filename: "{app}\Milly.exe"; IconFilename: "{app}\Milly.exe"; Tasks: startmenuicon
Name: "{autodesktop}\Milly"; Filename: "{app}\Milly.exe"; IconFilename: "{app}\Milly.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\Milly.exe"; Description: "Milly jetzt starten"; Flags: nowait postinstall skipifsilent
