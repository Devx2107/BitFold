[CmdletBinding()]
param(
    [string]$PackageDir = 'dist/BitFold',
    [string]$OutputDir = '.',
    [string]$ISCC,
    [string]$VCRedist,
    [string]$PrerequisiteCache = (Join-Path $env:TEMP 'BitFold-installer-cache'),
    [ValidatePattern('^\d+\.\d+\.\d+$')][string]$AppVersion = '1.0.1',
    [version]$MinimumVCRuntime = '14.51.36231.0'
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
if ($MinimumVCRuntime -lt [version]'14.51.36231.0') {
    throw 'MinimumVCRuntime cannot be older than the MSVC toolset used for this release (14.51.36231.0).'
}
function Resolve-ProjectPath([string]$Path) {
    if (-not [IO.Path]::IsPathRooted($Path)) { $Path = Join-Path $projectRoot $Path }
    [IO.Path]::GetFullPath($Path)
}
$PackageDir = (Resolve-Path -LiteralPath (Resolve-ProjectPath $PackageDir)).Path
$OutputDir = Resolve-ProjectPath $OutputDir
if ($OutputDir.Equals($PackageDir, [StringComparison]::OrdinalIgnoreCase) -or
    $OutputDir.StartsWith($PackageDir + '\', [StringComparison]::OrdinalIgnoreCase)) {
    throw 'OutputDir must be outside the portable package.'
}
$outputName = "BitFold-Setup-$AppVersion-x64.exe"
$outputPath = Join-Path $OutputDir $outputName
if (Test-Path -LiteralPath $outputPath) { throw "Installer already exists: $outputPath. Choose a fresh OutputDir." }
foreach ($relative in @('HuffmanTool.exe','bitfold_cli.exe','Qt6Core.dll','Qt6Gui.dll',
    'Qt6Quick.dll','Qt6Qml.dll','Qt6QuickControls2.dll','platforms/qwindows.dll',
    'qml/QtQuick/Controls/FluentWinUI3/qmldir','THIRD_PARTY_NOTICES.md',
    'licenses/LGPL-3.0-only.txt')) {
    if (-not (Test-Path -LiteralPath (Join-Path $PackageDir $relative) -PathType Leaf)) {
        throw "Incomplete portable package; missing $relative. Run scripts/package.ps1 first."
    }
}
foreach ($module in @('qtbase','qtdeclarative')) {
    $sourceFiles = @(Get-ChildItem -LiteralPath (Join-Path $PackageDir 'thirdparty-source') -File -Filter "$module-*-src-*.zip")
    if ($sourceFiles.Count -eq 0) { throw "Missing corresponding $module source archive in the package." }
}
if (Get-ChildItem -LiteralPath $PackageDir -Force -Recurse | Where-Object {
    $_.Attributes -band [IO.FileAttributes]::ReparsePoint
}) { throw 'Package contains links/reparse points. Stage ordinary files before packaging.' }

if (-not $ISCC) {
    $compiler = Get-Command ISCC.exe -ErrorAction SilentlyContinue
    if ($compiler) { $ISCC = $compiler.Source }
    else {
        foreach ($candidate in @("$env:ProgramFiles\Inno Setup 7\ISCC.exe",
            "${env:ProgramFiles(x86)}\Inno Setup 7\ISCC.exe", "$env:LOCALAPPDATA\Programs\Inno Setup 7\ISCC.exe")) {
            if (Test-Path -LiteralPath $candidate -PathType Leaf) { $ISCC = $candidate; break }
        }
    }
}
if (-not $ISCC -or -not (Test-Path -LiteralPath $ISCC -PathType Leaf)) {
    throw 'Install Inno Setup 7+ and pass -ISCC with the path to ISCC.exe.'
}
$ISCC = (Resolve-Path -LiteralPath $ISCC).Path
# The script's preprocessor checks the compiler version. ISCC.exe itself does
# not carry a useful Windows FileVersion resource.

if (-not $VCRedist) {
    $PrerequisiteCache = Resolve-ProjectPath $PrerequisiteCache
    New-Item -ItemType Directory -Path $PrerequisiteCache -Force | Out-Null
    $VCRedist = Join-Path $PrerequisiteCache 'vc_redist.x64.exe'
    if (-not (Test-Path -LiteralPath $VCRedist)) {
        Write-Output 'Downloading the official Microsoft x64 Visual C++ Redistributable...'
        $downloadPath = Join-Path $PrerequisiteCache ([guid]::NewGuid().ToString('N') + '.download')
        try {
            Invoke-WebRequest -Uri 'https://aka.ms/vc14/vc_redist.x64.exe' -OutFile $downloadPath
            Move-Item -LiteralPath $downloadPath -Destination $VCRedist
        } finally {
            if (Test-Path -LiteralPath $downloadPath) { Remove-Item -LiteralPath $downloadPath }
        }
    }
}
$VCRedist = (Resolve-Path -LiteralPath (Resolve-ProjectPath $VCRedist)).Path
$signature = Get-AuthenticodeSignature -LiteralPath $VCRedist
if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Subject -notmatch '(?:^|,\s*)O=Microsoft Corporation(?:,|$)') {
    throw 'VCRedist must have a valid Microsoft Corporation Authenticode signature.'
}
$runtimeInfo = (Get-Item -LiteralPath $VCRedist).VersionInfo
$runtimeVersion = [version]("{0}.{1}.{2}.{3}" -f $runtimeInfo.FileMajorPart,
    $runtimeInfo.FileMinorPart, $runtimeInfo.FileBuildPart, $runtimeInfo.FilePrivatePart)
if ($runtimeVersion -lt $MinimumVCRuntime) {
    throw "The bundled runtime ($runtimeVersion) is older than required ($MinimumVCRuntime). Refresh the cached installer."
}
if ($runtimeInfo.OriginalFilename -ne 'vc_redist.x64.exe') { throw 'VCRedist must be the x64 Redistributable, not x86/ARM64.' }

New-Item -ItemType Directory -Path $OutputDir -Force | Out-Null
& $ISCC '/Qp' ('/O' + $OutputDir) ('/DPackageDir=' + $PackageDir) ('/DVCRedist=' + $VCRedist) `
    ('/DAppVersion=' + $AppVersion) ('/DMinimumVCRuntime=' + $MinimumVCRuntime.ToString()) `
    (Join-Path $projectRoot 'installer/BitFold.iss')
if ($LASTEXITCODE -ne 0) { throw "Installer compilation failed (exit $LASTEXITCODE)." }
$hash = (Get-FileHash -LiteralPath $outputPath -Algorithm SHA256).Hash
"$hash  $outputName" | Set-Content -LiteralPath ($outputPath + '.sha256') -Encoding ascii
[pscustomobject]@{
    Installer = $outputPath
    Bytes = (Get-Item -LiteralPath $outputPath).Length
    SHA256 = $hash
    BundledRuntime = $runtimeVersion.ToString()
    MinimumRuntime = $MinimumVCRuntime.ToString()
    RuntimeSHA256 = (Get-FileHash -LiteralPath $VCRedist -Algorithm SHA256).Hash
    Compiler = $ISCC
} | Format-List
