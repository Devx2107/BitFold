; Compile with ISCC /O<external-test-folder>, then run silently. No registry writes.
#define MinimumVCRuntime "14.51.36231.0"
[Setup]
AppName=BitFold installer runtime checks
AppVersion=1.0
CreateAppDir=no
Uninstallable=no
PrivilegesRequired=lowest
OutputBaseFilename=installer-runtime-tests
WizardStyle=modern

[Code]
#include "..\installer\VCRuntime.iss"

procedure Require(Condition: Boolean; const Message: String);
begin
  if not Condition then RaiseException(Message);
  Log('PASS: ' + Message);
end;

function InitializeSetup: Boolean;
begin
  Require(RuntimeVersionIsSufficient(14, 51, 36231, 0), 'exact minimum accepted');
  Require(RuntimeVersionIsSufficient(14, 51, 36247, 0), 'newer build accepted');
  Require(RuntimeVersionIsSufficient(14, 52, 1, 0), 'newer minor accepted numerically');
  Require(not RuntimeVersionIsSufficient(14, 51, 36230, 65535), 'older build rejected');
  Require(not RuntimeVersionIsSufficient(14, 50, 65535, 65535), 'older minor rejected');
  Require(not RuntimeVersionIsSufficient(13, 99, 65535, 65535), 'older major rejected');
  Require(RuntimeExitSucceeded(0, True), 'success requires registered runtime');
  Require(not RuntimeExitSucceeded(0, False), 'false success rejected');
  Require(RuntimeExitSucceeded(3010, True), 'successful reboot request accepted');
  Require(not RuntimeExitSucceeded(3010, False), 'unready runtime after reboot request rejected');
  Require(RuntimeExitSucceeded(1638, True), 'already installed accepted after detection');
  Require(not RuntimeExitSucceeded(1638, False), 'unverified already installed rejected');
  Require(RuntimeExitSucceeded(-2147023258, True), 'HRESULT already installed accepted after detection');
  Require(not RuntimeExitSucceeded(-2147023258, False), 'unverified HRESULT rejected');
  Require(not RuntimeExitSucceeded(1603, True), 'fatal MSI error rejected');
  Require(not RuntimeExitSucceeded(1223, False), 'cancelled prerequisite rejected');
  Require(RuntimeExitNeedsRestart(3010), 'reboot-required exit detected');
  Require(RuntimeExitNeedsRestart(1641), 'reboot-initiated exit detected');
  Require(not RuntimeExitNeedsRestart(0), 'normal success does not request reboot');
  Log('PASS: all 19 runtime policy checks.');
  Result := True;
end;
