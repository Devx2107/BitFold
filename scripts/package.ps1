param(
    [Parameter(Mandatory=$true)][string]$QtRoot,
    [Parameter(Mandatory=$true)][string]$QtSourceArchive,
    [Parameter(Mandatory=$true)][string]$QtDeclarativeSourceArchive,
    [string]$BuildDir = 'build',
    [string]$Destination = 'dist/BitFold'
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
if (-not [IO.Path]::IsPathRooted($BuildDir)) { $BuildDir = Join-Path $projectRoot $BuildDir }
if (-not [IO.Path]::IsPathRooted($Destination)) { $Destination = Join-Path $projectRoot $Destination }
if (Test-Path -LiteralPath $Destination) { throw 'Choose a fresh packaging directory; existing packages are never deleted.' }
$binaryDir = Join-Path $BuildDir 'Release'
if (-not (Test-Path -LiteralPath (Join-Path $binaryDir 'HuffmanTool.exe'))) {
    $cache = Join-Path $BuildDir 'CMakeCache.txt'
    if (-not (Test-Path -LiteralPath $cache) -or
        -not (Select-String -LiteralPath $cache -Pattern '^CMAKE_BUILD_TYPE:STRING=Release$' -Quiet)) {
        throw 'Use a Release build: a Release/ subfolder or a single-configuration Release build.'
    }
    $binaryDir = $BuildDir
}
$exe = Join-Path $binaryDir 'HuffmanTool.exe'
$deploy = Join-Path $QtRoot 'bin/windeployqt.exe'
if (-not (Test-Path -LiteralPath $exe)) { throw 'Build the Release GUI first.' }
if (-not (Test-Path -LiteralPath $deploy)) { throw 'QtRoot must point to the matching MSVC x64 Qt kit.' }
if (-not (Test-Path -LiteralPath $QtSourceArchive)) { throw 'Provide the corresponding Qt source archive.' }
if (-not (Test-Path -LiteralPath $QtDeclarativeSourceArchive)) { throw 'Provide the corresponding Qt Declarative source archive for the Quick/QML modules.' }
New-Item -ItemType Directory -Path $Destination | Out-Null
Copy-Item -LiteralPath $exe -Destination $Destination
$originalPath = $env:PATH
try {
    # qmlimportscanner is a child process; resolve its DLLs from this exact kit.
    $env:PATH = "$(Join-Path $QtRoot 'bin');$originalPath"
    & $deploy --release --no-translations --no-opengl-sw --no-compiler-runtime --qmldir (Join-Path $projectRoot 'gui/qml') (Join-Path $Destination 'HuffmanTool.exe')
    if ($LASTEXITCODE -ne 0) { throw 'windeployqt failed; this package is incomplete.' }
} finally {
    $env:PATH = $originalPath
}
Copy-Item -LiteralPath (Join-Path $binaryDir 'bitfold_cli.exe') -Destination $Destination
Copy-Item -LiteralPath (Join-Path $projectRoot 'README.md') -Destination $Destination
Copy-Item -LiteralPath (Join-Path $projectRoot 'THIRD_PARTY_NOTICES.md') -Destination $Destination
Copy-Item -LiteralPath (Join-Path $projectRoot 'docs') -Destination $Destination -Recurse
Copy-Item -LiteralPath (Join-Path $projectRoot 'licenses') -Destination $Destination -Recurse
$sourceDestination = Join-Path $Destination 'thirdparty-source'
New-Item -ItemType Directory -Path $sourceDestination | Out-Null
Copy-Item -LiteralPath $QtSourceArchive -Destination $sourceDestination
Copy-Item -LiteralPath $QtDeclarativeSourceArchive -Destination $sourceDestination
if (Test-Path -LiteralPath (Join-Path $QtRoot 'sbom')) {
    Copy-Item -LiteralPath (Join-Path $QtRoot 'sbom') -Destination (Join-Path $Destination 'qt-sbom') -Recurse
}
@'
BitFold 1.0.1 — Windows x64

Start HuffmanTool.exe. Keep every file and subfolder in this package together.
If Microsoft runtime DLLs are missing, install the official supported x64 Visual
C++ Redistributable: https://aka.ms/vc14/vc_redist.x64.exe
Use a runtime at least as new as the compiler used for this build.

For users who should not install dependencies separately, use the single-file
BitFold-Setup installer. It includes the runtime and creates app shortcuts.
See docs/INSTALLING.md.

This package intentionally does not copy runtime DLLs from Windows system folders.
Qt DLLs are dynamically linked and may be replaced with compatible builds.
See THIRD_PARTY_NOTICES.md, licenses/, and docs/TESTING.md before redistribution.
'@ | Set-Content -LiteralPath (Join-Path $Destination 'START_HERE.txt') -Encoding utf8
Write-Output "Package staged at $Destination. Clean-PC acceptance remains a separate test."
