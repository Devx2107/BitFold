# Build, test, and package

## Prerequisites

- Windows x64, Visual Studio's Desktop development with C++ workload, and a Windows SDK.
- CMake 3.22+ available in the developer shell.
- Qt 6.8+ for **MSVC 2022 x64**, including Quick, Quick Controls, and Quick Dialogs.
- Python 3 for the optional independent corpus and package checks; no extra Python packages.

Use matching compiler/Qt architectures. Do not combine MinGW Qt binaries with MSVC.
This checkout was verified with MSVC 19.51 from VS Build Tools 2026 and Qt 6.8.3's
MSVC 2022 binary kit. The VS2022 commands below are the supplied portable preset;
they are not a claim that the VS2022 compiler was verified on this machine.

## Desktop build

From a Visual Studio 2022 Developer PowerShell at the repository root:

```powershell
cmake --preset vs2022 -DCMAKE_PREFIX_PATH="C:/Qt/6.8.3/msvc2022_64"
cmake --build --preset release
ctest --test-dir build -C Release --output-on-failure
```

Executables are `build/Release/HuffmanTool.exe` and `build/Release/bitfold_cli.exe`.
The GUI needs the Qt kit's runtime path when launched directly from the build
directory. Use Qt Creator's configured kit, or package it as described below.

On the current development machine, the ignored `CMakeUserPresets.json` already
defines the installed VS2026 compiler and local Qt path:

```powershell
cmake --preset local
cmake --build --preset local-release
ctest --preset local-release
```

Build folders are generated and may be removed when no build/test process is using
them. Re-run configure before building after cleanup. Keep local paths in the
ignored user preset rather than editing the shared presets.

## Engine and CLI without Qt

```powershell
cmake --preset core-vs2022
cmake --build --preset core-release
ctest --preset core-release
build-core/Release/bitfold_cli.exe compress "input.txt" "input.txt.huf"
build-core/Release/bitfold_cli.exe decompress "input.txt.huf" "restored.txt"
```

The CLI accepts Unicode paths and Ctrl+C. Exit codes: 0 success, 1 failure,
2 invalid arguments, 130 cancellation. Existing outputs are never replaced.

## Additional checks

```powershell
python tests/corpus_test.py build/Release/bitfold_cli.exe
ctest --test-dir build -C Release -R '^(gui_tests|quick_tests)$' --output-on-failure
python tests/package_smoke.py dist/BitFold
```

For 500 MiB controller coverage, set `BITFOLD_LARGE_TEST=1`; see [TESTING.md](TESTING.md).
Core tests require normal filesystem access, including hard-link creation. The
GUI tests need the matching Qt Test module. CMake adds the kit's runtime paths to
the test processes without changing the global PATH.

## Package a release

Use a matching Qt kit and corresponding **Qt Base and Qt Declarative** source
archives. The script preserves notices and stages the sources required by the
documented distribution process:

```powershell
./scripts/package.ps1 `
  -QtRoot C:/Qt/6.8.3/msvc2022_64 `
  -QtSourceArchive C:/Downloads/qtbase-everywhere-src-6.8.3.zip `
  -QtDeclarativeSourceArchive C:/Downloads/qtdeclarative-everywhere-src-6.8.3.zip `
  -Destination dist/BitFold-next
python tests/package_smoke.py dist/BitFold-next
```

The destination must be fresh; packaging never deletes or overwrites a previous
folder. After verification and closing running copies, retain the approved package
as `dist/BitFold` and remove obsolete generated distributions. Keep the whole folder
together, including Qt runtime files, licenses, source archives, and notices.

`-BuildDir` accepts either a multi-configuration build with `Release/` binaries or
a single-configuration Ninja build whose CMake cache specifies `Release`.

Read [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md) and the clean-machine
acceptance checklist in [TESTING.md](TESTING.md) before redistributing.

## Build the offline Windows installer

Install [Inno Setup 7 or newer](https://jrsoftware.org/isdl.php) on the build PC.
First stage and check the portable package above. Then run:

```powershell
./scripts/build-installer.ps1 `
  -ISCC 'C:/Program Files/Inno Setup 7/ISCC.exe' `
  -OutputDir 'C:/Build/BitFold-installer'
```

The builder downloads the official Microsoft x64 Redistributable into a temporary
cache if `-VCRedist` is omitted. For an offline build, pass `-VCRedist` with an
existing official `vc_redist.x64.exe`. The builder verifies its Microsoft signature,
x64 identity, and version before embedding it. Its default minimum runtime,
14.51.36231.0, corresponds to this release's MSVC toolset. When rebuilding with a
newer toolset, update `-MinimumVCRuntime` to match it and supply a runtime at least
that recent. End users do not need Inno Setup, Qt, Python, or developer tools.

Build output is `BitFold-Setup-1.0.1-x64.exe` plus a `.sha256` checksum. Existing
installer files are never overwritten. Keep build/test staging outside the repo;
after verification, copy the EXE and checksum to the repository root. Only the EXE
is needed for installation. The builder defaults to the repository root when
`-OutputDir` is omitted. Retain the portable folder under `dist/BitFold`.

See [INSTALLING.md](INSTALLING.md) for setup behavior and test commands below.
