; Quillbinder Translation Server for Windows: its setup program (Windows 0.110.0). Inno Setup 6.3 or later.
;
; The server is a program that goes on working in the background, so it is installed as Windows' programs are, for this user alone and
; without the administrator's rights: into the user's own folder for programs, with an entry in the Start menu and under "Apps", where it
; can be uninstalled. One thing needs a permission: the rule of Windows Firewall that lets the writer's devices in. The setup offers it
; as a box; Windows asks (the server's own window has a button for it, too: step 2).
; An update is the same setup again: it ends the running server first.
;
; Built by packaging/windows/win-translation-server.sh:
;   ISCC /DAppVer=0.110.0 /DAppLabel=beta /DSourceDir=<program folder> /DOutDir=<dir> /DOutName=<file name without .exe>
;        /DIconFile=<quillbinder-translation-server.ico> quillbinder-translation-server-setup.iss

#ifndef AppVer
  #define AppVer "0.0.0"
#endif
#ifndef AppLabel
  #define AppLabel ""
#endif
#ifndef SourceDir
  #define SourceDir "Quillbinder Translation Server"
#endif
#ifndef OutDir
  #define OutDir "."
#endif
#ifndef OutName
  #define OutName "Quillbinder-Translation-Server-setup"
#endif
#if AppLabel == ""
  #define AppShown AppVer
#else
  #define AppShown AppVer + " " + AppLabel
#endif
#define ExeName "quillbinder-translation-server.exe"

[Setup]
AppId=Quillbinder.TranslationServer
AppName=Quillbinder Translation Server
AppVersion={#AppShown}
AppVerName=Quillbinder Translation Server {#AppShown}
AppPublisher=The Quillbinder project
AppPublisherURL=https://github.com/Shelin-boop/Quillbinder_Collection
VersionInfoVersion={#AppVer}.0
VersionInfoDescription=Quillbinder Translation Server {#AppShown} setup
PrivilegesRequired=lowest
DefaultDirName={userpf}\Quillbinder Translation Server
; (short: Windows' usual folder; the models, which are large, are elsewhere)
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableWelcomePage=yes
DisableReadyPage=yes
UninstallDisplayIcon={app}\{#ExeName}
UninstallDisplayName=Quillbinder Translation Server
; (the server is ended by the code below, and only this one)
CloseApplications=no
RestartApplications=no
ShowLanguageDialog=auto
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
; Windows 10 1903 or newer: the UTF-8 code page of the program's manifest, as Quillbinder
MinVersion=10.0.18362
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes
OutputDir={#OutDir}
OutputBaseFilename={#OutName}
#ifdef IconFile
SetupIconFile={#IconFile}
#endif
SetupLogging=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "german"; MessagesFile: "compiler:Languages\German.isl"

[CustomMessages]
english.FirewallGroup=Your devices reach this computer through the home network:
german.FirewallGroup=Ihre Geräte erreichen diesen Computer über das Heimnetz:
english.Firewall=Let them in through Windows Firewall (Windows asks for your permission)
german.Firewall=Sie durch die Windows-Firewall lassen (Windows fragt um Erlaubnis)
english.FirewallNow=Waiting for your answer to Windows' question about the firewall...
german.FirewallNow=Wartet auf Ihre Antwort auf die Frage von Windows zur Firewall ...
english.DesktopIcon=An icon on the desktop
german.DesktopIcon=Ein Symbol auf dem Desktop
english.OtherGroup=Also:
german.OtherGroup=Außerdem:
english.StartNow=Start the server now (three short steps set it up)
german.StartNow=Den Server jetzt starten (drei kurze Schritte richten ihn ein)
english.StillRunning=The server is still running and could not be ended. Press Quit in its window, then start this setup again.
german.StillRunning=Der Server läuft noch und konnte nicht beendet werden. Drücken Sie in seinem Fenster auf Beenden und starten Sie dieses Setup dann noch einmal.
english.RemoveData=Also delete the translation models and the list of your paired devices?%n%nNo keeps them for a later installation.
german.RemoveData=Auch die Übersetzungsmodelle und die Liste Ihrer gekoppelten Geräte löschen?%n%nMit Nein bleiben sie für eine spätere Installation erhalten.

[Tasks]
Name: "firewall"; Description: "{cm:Firewall}"; GroupDescription: "{cm:FirewallGroup}"
Name: "desktopicon"; Description: "{cm:DesktopIcon}"; GroupDescription: "{cm:OtherGroup}"; Flags: unchecked

[InstallDelete]
; what an older version had is replaced whole; settings, devices and models are elsewhere (%LOCALAPPDATA%\quillbinder-translation-server)
Type: filesandordirs; Name: "{app}\engine"
Type: filesandordirs; Name: "{app}\licenses"
Type: filesandordirs; Name: "{app}\platforms"
Type: filesandordirs; Name: "{app}\imageformats"
Type: filesandordirs; Name: "{app}\styles"
Type: filesandordirs; Name: "{app}\tls"
Type: filesandordirs; Name: "{app}\iconengines"
Type: filesandordirs; Name: "{app}\generic"
Type: filesandordirs; Name: "{app}\networkinformation"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{userprograms}\Quillbinder Translation Server"; Filename: "{app}\{#ExeName}"
Name: "{userdesktop}\Quillbinder Translation Server"; Filename: "{app}\{#ExeName}"; Tasks: desktopicon

[Run]
; before the first start: Windows asks nothing then, because the rule is there
Filename: "{app}\{#ExeName}"; Parameters: "--open-firewall"; StatusMsg: "{cm:FirewallNow}"; Flags: waituntilterminated; Tasks: firewall
Filename: "{app}\{#ExeName}"; Description: "{cm:StartNow}"; Flags: nowait postinstall skipifsilent

[Code]
const
  RuleName = 'Quillbinder Translation Server';

// The server itself ends the running one and comes back when its process is gone
function ServerEnded: Boolean;
var
  Code: Integer;
begin
  Result := (not FileExists(ExpandConstant('{app}\{#ExeName}')))
    or (Exec(ExpandConstant('{app}\{#ExeName}'), '--quit', '', SW_SHOWNORMAL, ewWaitUntilTerminated, Code) and (Code = 0));
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := '';
  if not ServerEnded then
    Result := CustomMessage('StillRunning');
end;

function HasFirewallRule: Boolean;
var
  Code: Integer;
begin
  Result := Exec(ExpandConstant('{sys}\netsh.exe'), 'advfirewall firewall show rule name="' + RuleName + '"', '', SW_HIDE,
    ewWaitUntilTerminated, Code) and (Code = 0);
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Code: Integer;
begin
  if CurUninstallStep <> usUninstall then
    Exit;
  if not ServerEnded then
  begin
    SuppressibleMsgBox(CustomMessage('StillRunning'), mbError, MB_OK, IDOK);
    Abort;
  end;
  // (without the pages the answer is No: nothing of the writer's is deleted unasked)
  if SuppressibleMsgBox(CustomMessage('RemoveData'), mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDNO) = IDYES then
    Exec(ExpandConstant('{app}\{#ExeName}'), '--remove-settings', '', SW_SHOWNORMAL, ewWaitUntilTerminated, Code);
  RegDeleteValue(HKEY_CURRENT_USER, 'Software\Microsoft\Windows\CurrentVersion\Run', RuleName);
  RegDeleteValue(HKEY_CURRENT_USER, 'Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run', RuleName);
  if HasFirewallRule then
    Exec(ExpandConstant('{app}\{#ExeName}'), '--close-firewall', '', SW_SHOWNORMAL, ewWaitUntilTerminated, Code);
end;
