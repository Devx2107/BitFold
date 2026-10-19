// Shared runtime checks. Numeric comparison handles newer minor/build versions.
const
  MinimumVCRuntime = '{#MinimumVCRuntime}';
  VCRuntimeKey = 'SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64';

function RuntimeVersionIsSufficient(Major, Minor, Build, Revision: Cardinal): Boolean;
var
  InstalledVersion, RequiredVersion: Int64;
begin
  Result := StrToVersion(Format('%d.%d.%d.%d', [Major, Minor, Build, Revision]),
    InstalledVersion) and StrToVersion(MinimumVCRuntime, RequiredVersion);
  if Result then
    Result := ComparePackedVersion(InstalledVersion, RequiredVersion) >= 0;
end;

function RuntimeInRegistry(Root: Integer): Boolean;
var
  Installed, Major, Minor, Build, Revision: Cardinal;
begin
  Result := False;
  if not RegQueryDWordValue(Root, VCRuntimeKey, 'Installed', Installed) then Exit;
  if Installed <> 1 then Exit;
  if not RegQueryDWordValue(Root, VCRuntimeKey, 'Major', Major) then Exit;
  if not RegQueryDWordValue(Root, VCRuntimeKey, 'Minor', Minor) then Exit;
  if not RegQueryDWordValue(Root, VCRuntimeKey, 'Bld', Build) then Exit;
  if not RegQueryDWordValue(Root, VCRuntimeKey, 'Rbld', Revision) then Exit;
  Result := RuntimeVersionIsSufficient(Major, Minor, Build, Revision);
end;

function HasRequiredVCRuntime: Boolean;
begin
  Result := RuntimeInRegistry(HKLM64) or RuntimeInRegistry(HKLM32);
end;

function RuntimeExitSucceeded(ExitCode: Integer; RuntimePresent: Boolean): Boolean;
begin
  // 1638 / 0x80070666 mean another version is installed. Never accept them
  // without confirming that a sufficient x64 runtime is actually registered.
  Result := RuntimePresent and ((ExitCode = 0) or (ExitCode = 3010) or
    (ExitCode = 1641) or (ExitCode = 1638) or (ExitCode = -2147023258));
end;

function RuntimeExitNeedsRestart(ExitCode: Integer): Boolean;
begin
  Result := (ExitCode = 3010) or (ExitCode = 1641);
end;
