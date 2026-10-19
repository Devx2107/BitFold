; Compile through scripts/build-installer.ps1, which validates the signed runtime.
#if Ver < EncodeVer(7, 0, 0)
  #error Inno Setup 7 or newer is required for long-path installation
#endif
#ifndef PackageDir
  #error PackageDir is required
#endif
#ifndef VCRedist
  #error VCRedist is required
#endif
#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#ifndef MinimumVCRuntime
  #define MinimumVCRuntime "14.51.36231.0"
#endif

[Setup]
AppId={{A3E33E8A-C027-4F61-A348-7FF115F36536}
AppName=BitFold
AppVersion={#AppVersion}
AppPublisher=BitFold
AppComments=Lossless file compression and restoration
DefaultDirName={autopf}\BitFold
DefaultGroupName=BitFold
DisableProgramGroupPage=yes
DisableWelcomePage=no
PrivilegesRequired=admin
PrivilegesRequiredOverridesAllowed=commandline
ArchitecturesAllowed=x64compatible and not arm64
ArchitecturesInstallIn64BitMode=x64compatible
SetupArchitecture=x64
MinVersion=10.0.17763
WizardStyle=modern dynamic
SetupIconFile=..\resources\bitfold.ico
UninstallDisplayIcon={app}\HuffmanTool.exe
OutputBaseFilename=BitFold-Setup-{#AppVersion}-x64
Compression=lzma2
SolidCompression=yes
CloseApplications=yes
RestartApplications=no
AlwaysRestart=no
Uninstallable=yes
VersionInfoVersion={#AppVersion}

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Messages]
WelcomeLabel2=Setup will install BitFold and its required Microsoft runtime. Everything is included; no internet connection or separate downloads are needed.%n%nYour files and existing archives will stay where they are.
FinishedLabel=BitFold is ready. Use the Start menu or desktop shortcut to open it.

[Tasks]
Name: "desktopicon"; Description: "Create a &desktop shortcut"; GroupDescription: "Shortcuts:"

[Files]
; Put the prerequisite first so extracting it does not scan the large app payload.
Source: "{#VCRedist}"; DestDir: "{tmp}"; DestName: "vc_redist.x64.exe"; Flags: dontcopy
Source: "{#PackageDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\BitFold"; Filename: "{app}\HuffmanTool.exe"; WorkingDir: "{app}"; Check: not WizardNoIcons
Name: "{autodesktop}\BitFold"; Filename: "{app}\HuffmanTool.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\HuffmanTool.exe"; WorkingDir: "{app}"; Description: "Launch BitFold"; Flags: nowait postinstall skipifsilent runasoriginaluser; Check: CanLaunchBitFold

[Code]
#include "VCRuntime.iss"

var
  RuntimeRestartRequired: Boolean;

function CanLaunchBitFold: Boolean;
begin
  Result := not RuntimeRestartRequired;
end;

function NeedRestart: Boolean;
begin
  Result := RuntimeRestartRequired;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  ExitCode: Integer;
  Started, RuntimePresent: Boolean;
  RuntimePath, Parameters, PreviousCaption, LogDirectory, LogPath: String;
begin
  Result := '';
  if HasRequiredVCRuntime then begin
    Log('A sufficient x64 Visual C++ runtime is installed; skipping prerequisite.');
    Exit;
  end;

  PreviousCaption := WizardForm.PreparingLabel.Caption;
  WizardForm.PreparingLabel.Caption := 'Installing the required Microsoft runtime...';
  try
    ExtractTemporaryFile('vc_redist.x64.exe');
    RuntimePath := ExpandConstant('{tmp}\vc_redist.x64.exe');
    LogDirectory := ExpandConstant('{localappdata}\BitFold\SetupLogs');
    if not ForceDirectories(LogDirectory) then begin
      Result := 'Setup could not create its runtime log folder: ' + LogDirectory;
      Exit;
    end;
    LogPath := LogDirectory + '\VCRuntime.log';
    Parameters := '/install /quiet /norestart /log "' +
      LogPath + '"';
    if IsAdmin then
      Started := Exec(RuntimePath, Parameters, '', SW_HIDE, ewWaitUntilTerminated, ExitCode)
    else
      Started := ShellExec('runas', RuntimePath, Parameters, '', SW_HIDE,
        ewWaitUntilTerminated, ExitCode);

    if not Started then begin
      Result := 'The required Microsoft runtime could not be started. ' +
        'Allow the administrator prompt, then retry setup. ' + SysErrorMessage(ExitCode);
      Exit;
    end;
    Log(Format('Microsoft runtime installer returned %d.', [ExitCode]));
    RuntimePresent := HasRequiredVCRuntime;
    if not RuntimeExitSucceeded(ExitCode, RuntimePresent) then begin
      NeedsRestart := RuntimeExitNeedsRestart(ExitCode);
      if NeedsRestart then
        Result := 'Windows needs to restart before the Microsoft runtime is ready. ' +
          'Restart Windows, then run BitFold Setup again.'
      else
        Result := Format('The required Microsoft runtime could not be installed (code %d). ' +
          'BitFold has not been installed. See %s and retry.', [ExitCode, LogPath]);
      Exit;
    end;
    RuntimeRestartRequired := RuntimeExitNeedsRestart(ExitCode);
  finally
    WizardForm.PreparingLabel.Caption := PreviousCaption;
  end;
end;
