; Milly Windows Installer in Milly Dark Design (Inno Setup 6)
; Typically invoked via tools\installer_build.ps1

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif

#ifndef SourceDir
  #define SourceDir "..\..\output\Milly_Coop"
#endif

#ifndef OutputDir
  #define OutputDir "..\..\output"
#endif

#ifndef OutputName
  #define OutputName "Milly_Setup"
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
OutputDir={#OutputDir}
OutputBaseFilename={#OutputName}
SetupIconFile=milly.ico
UninstallDisplayIcon={app}\Milly.exe
UninstallDisplayName=Milly
Compression=lzma2/ultra64
SolidCompression=yes

; Milly dark theme
WizardStyle=modern dark includetitlebar
WizardBackColor=#0C1014
WizardImageFile=wizard_side.bmp,wizard_side_200.bmp
WizardSmallImageFile=wizard_header.bmp,wizard_header_200.bmp
WizardImageStretch=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "german"; MessagesFile: "compiler:Languages\German.isl"

[Messages]
english.BeveledLabel=Milly · Open Source (GPL-3.0) · Auto-Update
german.BeveledLabel=Milly · Open Source (GPL-3.0) · Auto-Update

[CustomMessages]
english.AdditionalShortcuts=Additional shortcuts:
english.CreateDesktopShortcut=Create a desktop shortcut
english.CreateStartMenuShortcut=Create a Start Menu shortcut
english.LaunchMillyNow=Launch Milly now
german.AdditionalShortcuts=Zusätzliche Verknüpfungen:
german.CreateDesktopShortcut=Desktop-Verknüpfung erstellen
german.CreateStartMenuShortcut=Startmenü-Verknüpfung erstellen
german.LaunchMillyNow=Milly jetzt starten

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopShortcut}"; GroupDescription: "{cm:AdditionalShortcuts}"
Name: "startmenuicon"; Description: "{cm:CreateStartMenuShortcut}"; GroupDescription: "{cm:AdditionalShortcuts}"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "wizard_page_tasks_100.png"; Flags: dontcopy
Source: "wizard_page_tasks_125.png"; Flags: dontcopy
Source: "wizard_page_tasks_150.png"; Flags: dontcopy
Source: "wizard_page_tasks_200.png"; Flags: dontcopy
Source: "wizard_page_ready_100.png"; Flags: dontcopy
Source: "wizard_page_ready_125.png"; Flags: dontcopy
Source: "wizard_page_ready_150.png"; Flags: dontcopy
Source: "wizard_page_ready_200.png"; Flags: dontcopy

[Icons]
Name: "{autoprograms}\Milly"; Filename: "{app}\Milly.exe"; IconFilename: "{app}\Milly.exe"; Tasks: startmenuicon
Name: "{autodesktop}\Milly"; Filename: "{app}\Milly.exe"; IconFilename: "{app}\Milly.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\Milly.exe"; Description: "{cm:LaunchMillyNow}"; Flags: nowait postinstall skipifsilent

[Code]
function PickBannerVariant(const BaseName: String; TargetWidth: Integer): String;
begin
  if TargetWidth <= 540 then
    Result := BaseName + '_100.png'
  else if TargetWidth <= 680 then
    Result := BaseName + '_125.png'
  else if TargetWidth <= 840 then
    Result := BaseName + '_150.png'
  else
    Result := BaseName + '_200.png';
end;

procedure AddPageBanner(ParentPage: TNewNotebookPage; AboveControl: TControl; const BaseName: String);
var
  FileName: String;
  Banner: TBitmapImage;
  BannerWidth: Integer;
  BannerHeight: Integer;
  BannerTop: Integer;
  MinControlHeight: Integer;
  MaxBannerHeight: Integer;
begin
  BannerWidth := AboveControl.Width;
  FileName := PickBannerVariant(BaseName, BannerWidth);
  ExtractTemporaryFile(FileName);

  Banner := TBitmapImage.Create(WizardForm);
  Banner.PngImage.LoadFromFile(ExpandConstant('{tmp}\' + FileName));

  { Lock exact PNG aspect ratio so ScaleX/ScaleY differences can never stretch the banner }
  BannerHeight := MulDiv(BannerWidth, Banner.PngImage.Height, Banner.PngImage.Width);

  MinControlHeight := ScaleY(84);
  MaxBannerHeight := ParentPage.ClientHeight - AboveControl.Top - MinControlHeight - ScaleY(16);
  if BannerHeight > MaxBannerHeight then
  begin
    BannerHeight := MaxBannerHeight;
    BannerWidth := MulDiv(BannerHeight, Banner.PngImage.Width, Banner.PngImage.Height);
  end;

  if BannerHeight < ScaleY(60) then
  begin
    Banner.Free;
    Exit;
  end;

  BannerTop := ParentPage.ClientHeight - BannerHeight - ScaleY(6);
  AboveControl.Height := BannerTop - AboveControl.Top - ScaleY(10);

  Banner.Parent := ParentPage;
  Banner.Left := AboveControl.Left + ((AboveControl.Width - BannerWidth) div 2);
  Banner.Top := BannerTop;
  Banner.Width := BannerWidth;
  Banner.Height := BannerHeight;
  Banner.Stretch := True;
  Banner.AutoSize := False;
  Banner.Anchors := [akLeft, akRight, akBottom];
end;

procedure InitializeWizard();
begin
  AddPageBanner(WizardForm.SelectTasksPage, WizardForm.TasksList, 'wizard_page_tasks');
  AddPageBanner(WizardForm.ReadyPage, WizardForm.ReadyMemo, 'wizard_page_ready');
end;
