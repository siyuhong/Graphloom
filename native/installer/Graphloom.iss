#ifndef ProductVersion
  ; native/scripts/package.ps1 passes the version it reads from CMakeLists.txt.
  #error Pass /DProductVersion=x.y.z
#endif
; RuntimeInstaller carries the architecture-agnostic online bootstrapper. The offline
; pair carries standalone installers for one or both architectures. At least one is required.
#ifndef RuntimeInstaller
#ifndef RuntimeInstallerX86
#ifndef RuntimeInstallerX64
  #error Pass /DRuntimeInstaller=<WebView2 bootstrapper> or /DRuntimeInstallerX86 and /DRuntimeInstallerX64.
#endif
#endif
#endif

[Setup]
; Keep AppId and the installation directory stable for upgrades from Mermaid Office.
AppId={{7C3B5C56-254A-4DA4-8344-8C5C93657558}
AppName=Graphloom
AppVersion={#ProductVersion}
AppPublisher=Graphloom contributors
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
OutputBaseFilename=GraphloomSetup-{#ProductVersion}
UninstallDisplayName=Graphloom
; Use the same artwork as the Graphloom ribbon button (assets/icon-*.png).
SetupIconFile=Graphloom.ico
UninstallDisplayIcon={app}\Graphloom.ico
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
; Probes are per-bitness so a machine with only one WebView2 runtime is detected.
Source: "..\artifacts\x86\MermaidRuntimeProbe.exe"; DestName: "RuntimeProbe32.exe"; Flags: dontcopy
Source: "..\artifacts\x64\MermaidRuntimeProbe.exe"; DestName: "RuntimeProbe64.exe"; Flags: dontcopy
#ifdef RuntimeInstaller
Source: "{#RuntimeInstaller}"; DestName: "WebView2Setup.exe"; Flags: dontcopy
#endif
#ifdef RuntimeInstallerX86
Source: "{#RuntimeInstallerX86}"; DestName: "WebView2SetupX86.exe"; Flags: dontcopy
#endif
#ifdef RuntimeInstallerX64
Source: "{#RuntimeInstallerX64}"; DestName: "WebView2SetupX64.exe"; Flags: dontcopy
#endif
Source: "..\..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "Graphloom.ico"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\THIRD-PARTY-NOTICES.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\.cache\webview2\LICENSE.txt"; DestDir: "{app}\licenses"; DestName: "WebView2-SDK.txt"; Flags: ignoreversion

[Code]
const
#ifdef RuntimeInstaller
  BootstrapperName = 'WebView2Setup.exe';
#else
  BootstrapperName = '';
#endif
#ifdef RuntimeInstallerX86
  RuntimeX86Name = 'WebView2SetupX86.exe';
#else
  RuntimeX86Name = '';
#endif
#ifdef RuntimeInstallerX64
  RuntimeX64Name = 'WebView2SetupX64.exe';
#else
  RuntimeX64Name = '';
#endif

function OfficeIsRunning: Boolean;
begin
  Result := (FindWindowByClassName('OpusApp') <> 0) or
    (FindWindowByClassName('XLMAIN') <> 0) or
    (FindWindowByClassName('PPTFrameClass') <> 0);
end;

{ 0 when unknown, otherwise the bitness of the installed Office. }
function OfficeBitness: Integer;
var
  Platform, InstallRoot: String;
begin
  Result := 0;
  if not IsWin64 then begin
    Result := 32;
    Exit;
  end;
  if RegQueryStringValue(HKLM64, 'SOFTWARE\Microsoft\Office\ClickToRun\Configuration', 'Platform', Platform) or
     RegQueryStringValue(HKLM32, 'SOFTWARE\Microsoft\Office\ClickToRun\Configuration', 'Platform', Platform) then begin
    if CompareText(Platform, 'x64') = 0 then
      Result := 64
    else if CompareText(Platform, 'x86') = 0 then
      Result := 32;
    if Result <> 0 then Exit;
  end;
  if RegQueryStringValue(HKLM64, 'SOFTWARE\Microsoft\Office\16.0\Common\InstallRoot', 'Path', InstallRoot) or
     RegQueryStringValue(HKLM64, 'SOFTWARE\Microsoft\Office\15.0\Common\InstallRoot', 'Path', InstallRoot) or
     RegQueryStringValue(HKLM64, 'SOFTWARE\Microsoft\Office\14.0\Common\InstallRoot', 'Path', InstallRoot) then
    Result := 64
  else if RegQueryStringValue(HKLM32, 'SOFTWARE\Microsoft\Office\16.0\Common\InstallRoot', 'Path', InstallRoot) or
     RegQueryStringValue(HKLM32, 'SOFTWARE\Microsoft\Office\15.0\Common\InstallRoot', 'Path', InstallRoot) or
     RegQueryStringValue(HKLM32, 'SOFTWARE\Microsoft\Office\14.0\Common\InstallRoot', 'Path', InstallRoot) then
    Result := 32;
end;

{ Runs the probe of the given bitness; the runtime is architecture-specific. }
function RuntimePresent(Bitness: Integer): Boolean;
var
  ExitCode: Integer;
  Probe: String;
begin
  Result := False;
  if Bitness = 64 then begin
    if not IsWin64 then Exit;
    Probe := 'RuntimeProbe64.exe';
  end else
    Probe := 'RuntimeProbe32.exe';
  if not FileExists(ExpandConstant('{tmp}\') + Probe) then ExtractTemporaryFile(Probe);
  if not Exec(ExpandConstant('{tmp}\') + Probe, '', '', SW_HIDE, ewWaitUntilTerminated, ExitCode) then Exit;
  Result := ExitCode = 0;
end;

{ The installer may return before the runtime is registered, so poll briefly. }
function WaitForRuntime(Bitness: Integer): Boolean;
var
  Attempt: Integer;
begin
  for Attempt := 1 to 15 do begin
    if RuntimePresent(Bitness) then begin
      Result := True;
      Exit;
    end;
    Sleep(1000);
  end;
  Result := False;
end;

function InstallRuntime(Bitness: Integer; var NeedsRestart: Boolean): String;
var
  ExitCode: Integer;
  Setup, DeviceArch: String;
begin
  Result := '';
  if IsWin64 then begin
    Setup := RuntimeX64Name;
    DeviceArch := '64-bit (x64)';
  end else begin
    Setup := RuntimeX86Name;
    DeviceArch := '32-bit (x86)';
  end;
  if Setup = '' then Setup := BootstrapperName;
  if Setup = '' then begin
    Result := 'This package does not include the ' + DeviceArch + ' WebView2 Runtime. ' +
      'Install that runtime manually, then run setup again.';
    Exit;
  end;
  ExtractTemporaryFile(Setup);
  if not Exec(ExpandConstant('{tmp}\') + Setup, '/silent /install', '',
      SW_HIDE, ewWaitUntilTerminated, ExitCode) then begin
    Result := 'Could not start the Microsoft WebView2 installer.';
    Exit;
  end;
  if ExitCode = 3010 then begin
    NeedsRestart := True;
    Result := 'Microsoft WebView2 Runtime requires a Windows restart. Restart Windows, then run this installer again.';
    Exit;
  end;
  if WaitForRuntime(Bitness) then Exit;
  Result := 'Microsoft WebView2 Runtime is still unavailable after running the installer (exit code ' +
    IntToStr(ExitCode) + '). Install the ' + DeviceArch + ' runtime manually, then run setup again.';
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Bitness, KnownBitness: Integer;
begin
  Result := '';
  if OfficeIsRunning then begin
    Result := 'Save your documents and close Word, Excel and PowerPoint, then try again.';
    Exit;
  end;
  KnownBitness := OfficeBitness;
  Bitness := KnownBitness;
  if Bitness = 0 then begin
    if IsWin64 then
      Bitness := 64
    else
      Bitness := 32;
  end;
  if RuntimePresent(Bitness) then Exit;
  Result := InstallRuntime(Bitness, NeedsRestart);
end;

function InitializeUninstall: Boolean;
begin
  Result := not OfficeIsRunning;
  if not Result then MsgBox('Save your documents and close Word, Excel and PowerPoint before uninstalling.', mbInformation, MB_OK);
end;
