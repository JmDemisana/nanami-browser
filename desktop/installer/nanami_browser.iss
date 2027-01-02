; Nanami Browser Windows Installer & Uninstaller (Inno Setup 6)
; Installs per-user into %LOCALAPPDATA%\Programs\NanamiBrowser so no UAC prompt is required
; and the built-in in-place updater can update binaries seamlessly without elevation.

#ifndef MyAppVersion
  #define MyAppVersion "25.0.0"
#endif
#ifndef MyNumericVersion
  #define MyNumericVersion "25.0.0.0"
#endif
#ifndef MyBuildLabel
  #define MyBuildLabel "Release 25"
#endif
#ifndef MyDistDir
  #define MyDistDir "..\..\dist\NanamiBrowser"
#endif
#ifndef MyOutputDir
  #define MyOutputDir "..\.."
#endif

[Setup]
AppId={{7B6F8C91-5E2A-4D4B-A193-8F3C2E61A9D4}
AppName=Nanami Browser
AppVersion={#MyAppVersion}
AppVerName=Nanami Browser ({#MyBuildLabel})
AppPublisher=Maru-Senpai
AppPublisherURL=https://github.com/JmDemisana/nanami-browser
AppSupportURL=https://github.com/JmDemisana/nanami-browser/releases
AppUpdatesURL=https://github.com/JmDemisana/nanami-browser/releases
DefaultDirName={localappdata}\Programs\NanamiBrowser
DefaultGroupName=Nanami Browser
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#MyOutputDir}
OutputBaseFilename=NanamiBrowser-x64-setup
SetupIconFile=..\resources\app.ico
UninstallDisplayIcon={app}\NanamiBrowser.exe
UninstallDisplayName=Nanami Browser
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
CloseApplicationsFilter=*.exe,*.dll
RestartApplications=no
ChangesAssociations=yes
VersionInfoVersion={#MyNumericVersion}
VersionInfoProductName=Nanami Browser
VersionInfoDescription=Nanami Browser Setup ({#MyBuildLabel})

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "{#MyDistDir}\NanamiBrowser.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#MyDistDir}\nanami_core.dll"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\Nanami Browser"; Filename: "{app}\NanamiBrowser.exe"
Name: "{autodesktop}\Nanami Browser"; Filename: "{app}\NanamiBrowser.exe"; Tasks: desktopicon

[Registry]
; App Paths registration
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\App Paths\NanamiBrowser.exe"; ValueType: string; ValueName: ""; ValueData: "{app}\NanamiBrowser.exe"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\App Paths\NanamiBrowser.exe"; ValueType: string; ValueName: "Path"; ValueData: "{app}"; Flags: uninsdeletekey

; Default Browser / URL & HTML ProgIDs (matches desktop/src/default_browser.cpp)
Root: HKCU; Subkey: "Software\Classes\NanamiBrowserURL"; ValueType: string; ValueName: ""; ValueData: "Nanami Browser URL"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\NanamiBrowserURL"; ValueType: string; ValueName: "URL Protocol"; ValueData: ""; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\NanamiBrowserURL\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\NanamiBrowser.exe,0"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\NanamiBrowserURL\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\NanamiBrowser.exe"" ""%1"""; Flags: uninsdeletekey

Root: HKCU; Subkey: "Software\Classes\NanamiBrowserHTML"; ValueType: string; ValueName: ""; ValueData: "Nanami Browser HTML Document"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\NanamiBrowserHTML\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\NanamiBrowser.exe,0"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\NanamiBrowserHTML\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\NanamiBrowser.exe"" ""%1"""; Flags: uninsdeletekey

Root: HKCU; Subkey: "Software\Classes\NanamiBrowserPDF"; ValueType: string; ValueName: ""; ValueData: "Nanami Browser PDF Document"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\NanamiBrowserPDF\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\NanamiBrowser.exe,0"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\NanamiBrowserPDF\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\NanamiBrowser.exe"" ""%1"""; Flags: uninsdeletekey

Root: HKCU; Subkey: "Software\NanamiBrowser"; Flags: uninsdeletekeyifempty
Root: HKCU; Subkey: "Software\NanamiBrowser\Capabilities"; ValueType: string; ValueName: "ApplicationName"; ValueData: "Nanami Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\NanamiBrowser\Capabilities"; ValueType: string; ValueName: "ApplicationDescription"; ValueData: "Minimal, ultra light personal browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\NanamiBrowser\Capabilities"; ValueType: string; ValueName: "ApplicationIcon"; ValueData: "{app}\NanamiBrowser.exe,0"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\NanamiBrowser\Capabilities\URLAssociations"; ValueType: string; ValueName: "http"; ValueData: "NanamiBrowserURL"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\NanamiBrowser\Capabilities\URLAssociations"; ValueType: string; ValueName: "https"; ValueData: "NanamiBrowserURL"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\NanamiBrowser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".htm"; ValueData: "NanamiBrowserHTML"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\NanamiBrowser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".html"; ValueData: "NanamiBrowserHTML"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\NanamiBrowser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".shtml"; ValueData: "NanamiBrowserHTML"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\NanamiBrowser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".xhtml"; ValueData: "NanamiBrowserHTML"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\NanamiBrowser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mht"; ValueData: "NanamiBrowserHTML"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\NanamiBrowser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mhtml"; ValueData: "NanamiBrowserHTML"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\NanamiBrowser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".svg"; ValueData: "NanamiBrowserHTML"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\NanamiBrowser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".pdf"; ValueData: "NanamiBrowserPDF"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\RegisteredApplications"; ValueType: string; ValueName: "Nanami Browser"; ValueData: "Software\NanamiBrowser\Capabilities"; Flags: uninsdeletevalue

; OpenWithProgids (use uninsdeletevalue on shared extension keys!)
Root: HKCU; Subkey: "Software\Classes\.htm\OpenWithProgids"; ValueType: string; ValueName: "NanamiBrowserHTML"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.html\OpenWithProgids"; ValueType: string; ValueName: "NanamiBrowserHTML"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.shtml\OpenWithProgids"; ValueType: string; ValueName: "NanamiBrowserHTML"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.xhtml\OpenWithProgids"; ValueType: string; ValueName: "NanamiBrowserHTML"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.mht\OpenWithProgids"; ValueType: string; ValueName: "NanamiBrowserHTML"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.mhtml\OpenWithProgids"; ValueType: string; ValueName: "NanamiBrowserHTML"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.svg\OpenWithProgids"; ValueType: string; ValueName: "NanamiBrowserHTML"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.pdf\OpenWithProgids"; ValueType: string; ValueName: "NanamiBrowserPDF"; ValueData: ""; Flags: uninsdeletevalue

; Windows 10 StartMenuInternet discovery hook
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\NanamiBrowser"; ValueType: string; ValueName: ""; ValueData: "Nanami Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\NanamiBrowser\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\NanamiBrowser.exe,0"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\NanamiBrowser\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\NanamiBrowser.exe"""; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\NanamiBrowser\Capabilities"; ValueType: string; ValueName: "ApplicationName"; ValueData: "Nanami Browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\NanamiBrowser\Capabilities"; ValueType: string; ValueName: "ApplicationDescription"; ValueData: "Minimal, ultra light personal browser"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\NanamiBrowser\Capabilities"; ValueType: string; ValueName: "ApplicationIcon"; ValueData: "{app}\NanamiBrowser.exe,0"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\NanamiBrowser\Capabilities\URLAssociations"; ValueType: string; ValueName: "http"; ValueData: "NanamiBrowserURL"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\NanamiBrowser\Capabilities\URLAssociations"; ValueType: string; ValueName: "https"; ValueData: "NanamiBrowserURL"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\NanamiBrowser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".htm"; ValueData: "NanamiBrowserHTML"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\NanamiBrowser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".html"; ValueData: "NanamiBrowserHTML"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\NanamiBrowser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".shtml"; ValueData: "NanamiBrowserHTML"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\NanamiBrowser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".xhtml"; ValueData: "NanamiBrowserHTML"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\NanamiBrowser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mht"; ValueData: "NanamiBrowserHTML"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\NanamiBrowser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mhtml"; ValueData: "NanamiBrowserHTML"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\NanamiBrowser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".svg"; ValueData: "NanamiBrowserHTML"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Clients\StartMenuInternet\NanamiBrowser\Capabilities\FileAssociations"; ValueType: string; ValueName: ".pdf"; ValueData: "NanamiBrowserPDF"; Flags: uninsdeletekey

[UninstallDelete]
; Clean up any in-place updater backup files left alongside the binaries
Type: files; Name: "{app}\NanamiBrowser.exe.old.*"
Type: files; Name: "{app}\nanami_core.dll.old.*"
Type: dirifempty; Name: "{app}"

[Run]
Filename: "{app}\NanamiBrowser.exe"; Description: "{cm:LaunchProgram,Nanami Browser}"; Flags: nowait postinstall skipifsilent

[Code]
procedure CloseRunningNanamiProcesses();
var
  ResultCode: Integer;
  Hwnd: HWND;
begin
  Hwnd := FindWindowByClassName('NanamiSpotlightDaemonWindow');
  if Hwnd <> 0 then PostMessage(Hwnd, $0010, 0, 0);
  Hwnd := FindWindowByClassName('NanamiDownloadDaemonWindow');
  if Hwnd <> 0 then PostMessage(Hwnd, $0010, 0, 0);
  Hwnd := FindWindowByClassName('NanamiBrowserWindow');
  if Hwnd <> 0 then PostMessage(Hwnd, $0010, 0, 0);
  Sleep(450);
  Exec('taskkill.exe', '/IM NanamiBrowser.exe /F /T', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  Sleep(250);
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  DataDir: string;
  Res: Integer;
begin
  if CurUninstallStep = usUninstall then
  begin
    { Stop running browser windows and background daemons before removing binaries }
    CloseRunningNanamiProcesses();
    { Clean up optional Global Spotlight startup entry if enabled }
    RegDeleteValue(HKEY_CURRENT_USER, 'Software\Microsoft\Windows\CurrentVersion\Run', 'NanamiSpotlight');
  end
  else if CurUninstallStep = usPostUninstall then
  begin
    if not UninstallSilent then
    begin
      DataDir := ExpandConstant('{localappdata}\NanamiBrowser');
      if DirExists(DataDir) then
      begin
        Res := MsgBox(
          'Do you also want to delete your Nanami Browser profile data (history, passwords, settings, and extensions)?',
          mbConfirmation,
          MB_YESNO or MB_DEFBUTTON2
        );
        if Res = IDYES then
        begin
          DelTree(DataDir, True, True, True);
        end;
      end;
    end;
  end;
end;
