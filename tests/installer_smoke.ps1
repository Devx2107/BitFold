[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$Installer,
    [Parameter(Mandatory=$true)][string]$WorkDir,
    [Parameter(Mandatory=$true)][string]$Python,
    [string]$PackageDir = 'dist/BitFold',
    [switch]$AllowExistingAllUsersInstallation
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$Installer = (Resolve-Path -LiteralPath $Installer).Path
if (-not [IO.Path]::IsPathRooted($PackageDir)) { $PackageDir = Join-Path $projectRoot $PackageDir }
$PackageDir = (Resolve-Path -LiteralPath $PackageDir).Path
$WorkDir = [IO.Path]::GetFullPath($WorkDir)
$testRoot = Join-Path $WorkDir ('installer-smoke-' + [guid]::NewGuid().ToString('N'))
$installDir = Join-Path $testRoot 'BitFold'
$uninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{A3E33E8A-C027-4F61-A348-7FF115F36536}_is1'
$runtimeKey = 'HKLM:\SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64'

function Require([bool]$Condition, [string]$Message) {
    if (-not $Condition) { throw $Message }
    Write-Output "PASS: $Message"
}
function Run-Setup([string]$Executable, [string[]]$SetupArguments) {
    $process = Start-Process -FilePath $Executable -ArgumentList $SetupArguments -WindowStyle Hidden -Wait -PassThru
    if ($process.ExitCode -ne 0) { throw "Setup/uninstall failed with exit $($process.ExitCode). Logs: $testRoot" }
}
function Require-PackageFiles {
    foreach ($file in Get-ChildItem -LiteralPath $PackageDir -File -Force -Recurse) {
        $relative = $file.FullName.Substring($PackageDir.Length + 1)
        $installedFile = Join-Path $installDir $relative
        if (-not (Test-Path -LiteralPath $installedFile -PathType Leaf)) { throw "Missing installed file: $relative" }
        if ((Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash -ne
            (Get-FileHash -LiteralPath $installedFile -Algorithm SHA256).Hash) {
            throw "Installed file differs from the package: $relative"
        }
    }
    Write-Output 'PASS: every installed package file matches its source SHA-256.'
}

# /CURRENTUSER has a separate installation identity from an all-users install.
# Opting in still requires preserving every existing machine file/registry value.
$machineInstallations = @()
function Get-MachineInstallationState($Installation) {
    $base = [Microsoft.Win32.RegistryKey]::OpenBaseKey([Microsoft.Win32.RegistryHive]::LocalMachine, $Installation.View)
    try {
        $key = $base.OpenSubKey($uninstallKey)
        if (-not $key) { throw 'Existing machine registration disappeared.' }
        try {
            $values = foreach ($name in ($key.GetValueNames() | Sort-Object)) {
                [pscustomobject]@{ Name=$name; Kind=$key.GetValueKind($name).ToString(); Value=$key.GetValue($name) }
            }
        } finally { $key.Dispose() }
    } finally { $base.Dispose() }
    $files = foreach ($file in (Get-ChildItem -LiteralPath $Installation.Path -File -Recurse -Force | Sort-Object FullName)) {
        [pscustomobject]@{ Path=$file.FullName; Hash=(Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash }
    }
    $commonShortcuts = foreach ($folder in @('CommonPrograms','CommonDesktopDirectory')) {
        $shortcut = Join-Path ([Environment]::GetFolderPath($folder)) 'BitFold.lnk'
        [pscustomobject]@{ Path=$shortcut; Hash=if(Test-Path -LiteralPath $shortcut){(Get-FileHash -LiteralPath $shortcut).Hash}else{''} }
    }
    ConvertTo-Json -Depth 5 -Compress ([ordered]@{ Registry=@($values); Files=@($files); Shortcuts=@($commonShortcuts) })
}

# Never modify an existing current-user installation or replace a user's shortcut.
foreach ($hive in @('HKCU','HKLM')) {
    foreach ($view in @('Registry64','Registry32')) {
        $registryHive = if ($hive -eq 'HKCU') { [Microsoft.Win32.RegistryHive]::CurrentUser } else { [Microsoft.Win32.RegistryHive]::LocalMachine }
        $baseKey = [Microsoft.Win32.RegistryKey]::OpenBaseKey($registryHive, $view)
        try {
            $existing = $baseKey.OpenSubKey($uninstallKey)
            if ($existing) {
                try {
                    if ($hive -ne 'HKLM' -or -not $AllowExistingAllUsersInstallation) {
                        throw 'An installed BitFold already exists. Run this test in a disposable VM/user profile.'
                    }
                    $location = $existing.GetValue('InstallLocation')
                    if (-not $location -or -not (Test-Path -LiteralPath $location -PathType Container)) {
                        throw 'Cannot snapshot the existing all-users installation.'
                    }
                    $installation = [pscustomobject]@{View=$view; Path=(Resolve-Path -LiteralPath $location).Path; State=''}
                    $installation.State = Get-MachineInstallationState $installation
                    $machineInstallations += $installation
                } finally { $existing.Dispose() }
            }
        } finally { $baseKey.Dispose() }
    }
}
$runtimeBefore = Get-ItemProperty -LiteralPath $runtimeKey
$runtimeVersion = [version]("{0}.{1}.{2}.{3}" -f $runtimeBefore.Major, $runtimeBefore.Minor, $runtimeBefore.Bld, $runtimeBefore.Rbld)
Require ($runtimeBefore.Installed -eq 1 -and $runtimeVersion -ge [version]'14.51.36231.0') 'test host already has a sufficient shared runtime.'
$shortcuts = @((Join-Path ([Environment]::GetFolderPath('Programs')) 'BitFold.lnk'),
    (Join-Path ([Environment]::GetFolderPath('DesktopDirectory')) 'BitFold.lnk'))
foreach ($shortcut in $shortcuts) { Require (-not (Test-Path -LiteralPath $shortcut)) "no existing shortcut will be replaced: $shortcut" }
foreach ($installation in $machineInstallations) {
    if ($installDir.StartsWith($installation.Path.TrimEnd('\') + '\', [StringComparison]::OrdinalIgnoreCase) -or
        $installDir.Equals($installation.Path.TrimEnd('\'), [StringComparison]::OrdinalIgnoreCase)) {
        throw 'Test directory overlaps the existing installation.'
    }
}
New-Item -ItemType Directory -Path $testRoot | Out-Null
$installed = $false
$uninstalled = $false
try {
    $installArguments = @('/CURRENTUSER','/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART',
        '/SP-','/TASKS="desktopicon"', ('/DIR="' + $installDir + '"'))
    Run-Setup $Installer ($installArguments + ('/LOG="' + (Join-Path $testRoot 'install.log') + '"'))
    $installed = $true
    Require-PackageFiles
    $registration = Get-ItemProperty -LiteralPath ('HKCU:\' + $uninstallKey)
    Require ($registration.DisplayName -like 'BitFold*') 'Windows uninstall entry exists.'
    Require ([IO.Path]::GetFullPath($registration.InstallLocation).TrimEnd('\') -eq $installDir) 'Windows uninstall entry points to the isolated test installation.'
    $shell = New-Object -ComObject WScript.Shell
    foreach ($shortcut in $shortcuts) {
        Require (Test-Path -LiteralPath $shortcut) "shortcut created: $shortcut"
        Require ($shell.CreateShortcut($shortcut).TargetPath -eq (Join-Path $installDir 'HuffmanTool.exe')) 'shortcut targets the installed app.'
    }
    & $Python -B (Join-Path $projectRoot 'tests/package_smoke.py') $installDir
    if ($LASTEXITCODE -ne 0) { throw 'Installed app startup / CLI round-trip failed.' }
    $sentinel = Join-Path $installDir 'user-notes.txt'
    'User files must survive upgrades and uninstall.' | Set-Content -LiteralPath $sentinel -Encoding utf8
    $archive = Join-Path $installDir 'user-notes.txt.huf'
    & (Join-Path $installDir 'bitfold_cli.exe') compress $sentinel $archive
    if ($LASTEXITCODE -ne 0) { throw 'Unable to create user archive for uninstall coverage.' }
    $archiveHash = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash
    Run-Setup $Installer ($installArguments + ('/LOG="' + (Join-Path $testRoot 'reinstall.log') + '"'))
    Require-PackageFiles
    Require ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -eq $archiveHash) 'reinstall preserves user archives.'
    $uninstaller = Join-Path $installDir 'unins000.exe'
    Require (Test-Path -LiteralPath $uninstaller -PathType Leaf) 'uninstaller was installed.'
    Run-Setup $uninstaller @('/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART',('/LOG="' + (Join-Path $testRoot 'uninstall.log') + '"'))
    $uninstalled = $true
    Require (-not (Test-Path -LiteralPath (Join-Path $installDir 'HuffmanTool.exe'))) 'uninstall removes the installed application.'
    Require (-not (Test-Path -LiteralPath ('HKCU:\' + $uninstallKey))) 'uninstall removes the Windows app entry.'
    foreach ($shortcut in $shortcuts) { Require (-not (Test-Path -LiteralPath $shortcut)) "uninstall removes its shortcut: $shortcut" }
    Require (Test-Path -LiteralPath $sentinel) 'uninstall preserves user notes.'
    Require ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -eq $archiveHash) 'uninstall preserves user archives.'
    $runtimeAfter = Get-ItemProperty -LiteralPath $runtimeKey
    Require ($runtimeAfter.Installed -eq $runtimeBefore.Installed -and $runtimeAfter.Version -eq $runtimeBefore.Version) 'shared Microsoft runtime is unchanged.'
    Write-Output "PASS: installer, reinstall, shortcuts, app startup, CLI restore, and uninstall. Logs: $testRoot"
} finally {
    if ($installed -and -not $uninstalled -and (Test-Path -LiteralPath (Join-Path $installDir 'unins000.exe'))) {
        # Only invoke the uninstaller from the fresh, owned test directory.
        Run-Setup (Join-Path $installDir 'unins000.exe') @('/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART')
    }
    foreach ($installation in $machineInstallations) {
        Require ((Get-MachineInstallationState $installation) -ceq $installation.State) 'existing all-users files, registration, and shortcuts are unchanged.'
    }
}
