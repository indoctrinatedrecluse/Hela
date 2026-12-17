; ---------------------------------------------------------------------------
; Hela — Norse-mythos themed installer (Inno Setup 6)
;
; Per-user (no elevation) install that writes a Control Panel uninstall entry,
; optional desktop / Start Menu shortcuts (with the embedded Hela icon), optional
; best-effort Start / taskbar pinning, and a post-install launch prompt. When run
; by the in-app auto-updater with /SILENT /DIR="...", UsePreviousAppDir plus the
; fixed AppId let it discern and update the existing install folder in place.
; ---------------------------------------------------------------------------

#ifndef MyAppVersion
  #define MyAppVersion "0.2.0"
#endif
#define MyAppName "Hela"
#define MyAppPublisher "Abhishek Mitra (indoctrinatedrecluse)"
#define MyAppURL "https://github.com/indoctrinatedrecluse/Hela"
#define MyAppExeName "hela.exe"
#define BuildDir "..\build\windows-ninja"

[Setup]
; Fixed AppId — shared verbatim with src/core/version.hpp installerAppId() so the
; auto-updater finds the Uninstall key "<AppId>_is1" and reuses this install folder.
AppId={{D4E1A9C7-3B5F-4E8A-9C2D-7F1B6A0E5D33}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion} — Ruler of Helheim
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
AppUpdatesURL={#MyAppURL}/releases
DefaultDirName={autopf}\Hela
DefaultGroupName=Hela
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
OutputDir=..\dist
OutputBaseFilename=hela-{#MyAppVersion}-setup
SetupIconFile=..\assets\hela.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
UninstallDisplayName={#MyAppName}
WizardStyle=modern
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
Compression=lzma2/max
SolidCompression=yes
CloseApplications=yes
RestartApplications=no
UsePreviousAppDir=yes
ShowLanguageDialog=no

#if FileExists("wizard-side.bmp")
WizardImageFile=wizard-side.bmp
#endif
#if FileExists("wizard-small.bmp")
WizardSmallImageFile=wizard-small.bmp
#endif

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
; Shortcuts are offered checked; pinning is offered unchecked (Windows 10/11 blocks
; programmatic pinning for many targets, so it is best-effort).
Name: "desktopicon"; Description: "Create a &desktop shortcut"; GroupDescription: "Shortcuts:"; Flags: checkedonce
Name: "startmenuicon"; Description: "Create a &Start Menu entry"; GroupDescription: "Shortcuts:"; Flags: checkedonce
Name: "pinstartmenu"; Description: "Pin Hela to the &Start menu"; GroupDescription: "Pinning (best-effort):"
Name: "pintaskbar"; Description: "Pin Hela to the &taskbar"; GroupDescription: "Pinning (best-effort):"

[Files]
Source: "{#BuildDir}\hela.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\continuity_engine.dll"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\CHANGELOG.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
; App-canvas backdrop assets (Cinematic video loop + Gilded still). Installed under
; {app}\assets\backgrounds so the default relative config paths resolve at runtime.
Source: "..\assets\backgrounds\helheim-loop.mp4"; DestDir: "{app}\assets\backgrounds"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\assets\backgrounds\helheim-still.png"; DestDir: "{app}\assets\backgrounds"; Flags: ignoreversion skipifsourcedoesntexist

[Icons]
Name: "{autodesktop}\Hela"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\{#MyAppExeName}"; IconIndex: 0; Comment: "Hela — Norse-mythos native editor"; Tasks: desktopicon
Name: "{autoprograms}\Hela"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\{#MyAppExeName}"; IconIndex: 0; Tasks: startmenuicon
Name: "{autoprograms}\Uninstall Hela"; Filename: "{uninstallexe}"; Tasks: startmenuicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "Launch Hela — Ruler of Helheim"; Flags: nowait postinstall skipifsilent

[Messages]
WelcomeLabel2=Welcome to the [name/ver] installation rite.%n%nHela, ruler of Helheim, guards the roots of Yggdrasil so your work survives Ragnarök.%n%nIt is recommended that you close all other applications before continuing.
FinishedHeadingLabel=The Rite Is Complete
FinishedLabelNoIcons=[name/ver] has been bound to your realm.
FinishedLabel=[name/ver] has been bound to your realm. Hela now awaits your command.

[UninstallDelete]
Type: filesandordirs; Name: "{app}\.hela"

[Code]
// Deep-obsidian tint for the wizard header so the installer matches the editor.
procedure InitializeWizard();
begin
  WizardForm.MainPanel.Color := $0A131E; // BGR: near-black midnight blue
  WizardForm.MainPanel.BevelOuter := bvNone;
  WizardForm.Bevel.Visible := False;
end;

// Best-effort shell verb invocation ("Pin to Start" / "Pin to Taskbar"). Modern
// Windows localizes and often removes these verbs, so failures are swallowed.
procedure InvokeShellVerb(const TargetPath, VerbMatch: string);
var
  ShellApp, Folder, Item, Verbs: Variant;
  I: Integer;
  RawName: string;
begin
  if not FileExists(TargetPath) then
    Exit;
  try
    ShellApp := CreateOleObject('Shell.Application');
    Folder := ShellApp.NameSpace(ExtractFileDir(TargetPath));
    if VarIsClear(Folder) then
      Exit;
    Item := Folder.ParseName(ExtractFileName(TargetPath));
    if VarIsClear(Item) then
      Exit;
    Verbs := Item.Verbs;
    for I := 0 to Verbs.Count - 1 do
    begin
      RawName := Verbs.Item(I).Name;
      // Verb labels may carry a leading '&' accelerator (e.g. "&Pin to Start");
      // a case-insensitive substring match tolerates it without string rewriting
      // (Inno's Pascal does not expose StringReplace).
      if Pos(Uppercase(VerbMatch), Uppercase(RawName)) > 0 then
      begin
        Verbs.Item(I).DoIt;
        Break;
      end;
    end;
  except
    // Pinning is optional and OS-restricted; never fail the install over it.
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  PinTarget: string;
begin
  if CurStep = ssPostInstall then
  begin
    if IsTaskSelected('pinstartmenu') or IsTaskSelected('pintaskbar') then
    begin
      PinTarget := ExpandConstant('{autodesktop}\Hela.lnk');
      if not FileExists(PinTarget) then
        PinTarget := ExpandConstant('{commondesktop}\Hela.lnk');
      if not FileExists(PinTarget) then
        PinTarget := ExpandConstant('{app}\{#MyAppExeName}');
      if IsTaskSelected('pintaskbar') then
        InvokeShellVerb(PinTarget, 'Pin to Taskbar');
      if IsTaskSelected('pinstartmenu') then
        InvokeShellVerb(PinTarget, 'Pin to Start');
    end;
  end;
end;
