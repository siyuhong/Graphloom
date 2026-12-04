#ifndef RuntimeInstaller
  #error Pass /DRuntimeInstaller=path-to-Microsoft-WebView2-installer.exe
#endif
#define ProductVersion "0.1.0"

[Setup]
AppId={{7C3B5C56-254A-4DA4-8344-8C5C93657558}
AppName=Mermaid for Office
AppVersion={#ProductVersion}
AppPublisher=Mermaid for Office contributors
DefaultDirName={localappdata}\Programs\MermaidOffice
PrivilegesRequired=lowest
ArchitecturesAllowed=x86 x64
MinVersion=10.0.19045
DisableProgramGroupPage=yes
DisableDirPage=yes
WizardStyle=modern
Compression=lzma2
SolidCompression=yes
OutputDir=..\artifacts\installer
OutputBaseFilename=MermaidOfficeSetup-{#ProductVersion}
UninstallDisplayName=Mermaid for Office
CloseApplications=no
RestartApplications=no
LicenseFile=..\..\LICENSE

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
#if FileExists(AddBackslash(CompilerPath) + "Languages\ChineseSimplified.isl")
Name: "chinesesimp"; MessagesFile: "compiler:Languages\ChineseSimplified.isl"
#endif

[Files]
; Both registry views use the same ProgID. Office resolves the matching native DLL.
Source: "..\artifacts\x86\MermaidOfficeAddin.dll"; DestDir: "{app}\x86"; Flags: ignoreversion regserver 32bit
Source: "..\artifacts\x64\MermaidOfficeAddin.dll"; DestDir: "{app}\x64"; Flags: ignoreversion regserver 64bit; Check: IsWin64
Source: "..\artifacts\web\*"; DestDir: "{app}\web"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\artifacts\x86\MermaidRuntimeProbe.exe"; Flags: dontcopy
Source: "{#RuntimeInstaller}"; DestName: "WebView2Setup.exe"; Flags: dontcopy
Source: "..\..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\THIRD-PARTY-NOTICES.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\.cache\webview2\LICENSE.txt"; DestDir: "{app}\licenses"; DestName: "WebView2-SDK.txt"; Flags: ignoreversion

[Code]
function OfficeIsRunning: Boolean;
begin
  Result := (FindWindowByClassName('OpusApp') <> 0) or
    (FindWindowByClassName('XLMAIN') <> 0) or
    (FindWindowByClassName('PPTFrameClass') <> 0);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  ExitCode: Integer;
  Probe: String;
begin
  Result := '';
  if OfficeIsRunning then begin
    Result := 'Save your documents and close Word, Excel and PowerPoint, then try again.';
    Exit;
  end;
  ExtractTemporaryFile('MermaidRuntimeProbe.exe');
  Probe := ExpandConstant('{tmp}\MermaidRuntimeProbe.exe');
  if Exec(Probe, '', '', SW_HIDE, ewWaitUntilTerminated, ExitCode) and (ExitCode = 0) then Exit;
  ExtractTemporaryFile('WebView2Setup.exe');
  if not Exec(ExpandConstant('{tmp}\WebView2Setup.exe'), '/silent /install', '',
      SW_HIDE, ewWaitUntilTerminated, ExitCode) then begin
    Result := 'Could not start the Microsoft WebView2 installer. Try the offline Mermaid installer.';
    Exit;
  end;
  if ExitCode = 3010 then NeedsRestart := True;
  if not (Exec(Probe, '', '', SW_HIDE, ewWaitUntilTerminated, ExitCode) and (ExitCode = 0)) then
    Result := 'Microsoft WebView2 Runtime is still unavailable. Check your network or use the offline installer.';
end;

function InitializeUninstall: Boolean;
begin
  Result := not OfficeIsRunning;
  if not Result then MsgBox('Save your documents and close Word, Excel and PowerPoint before uninstalling.', mbInformation, MB_OK);
end;
