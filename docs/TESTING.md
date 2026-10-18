# Verification

This page describes the current Qt Quick interface and retained test evidence.
Historical UI iterations and duplicate screenshots have been removed from the
working tree. [evidence/README.md](evidence/README.md) explains the remaining files.

## Environment

- Windows 11 x64.
- Visual Studio Build Tools 2026, MSVC 19.51, and Windows SDK.
- Qt 6.8.3, official dynamically linked `msvc2022_64` kit.
- CMake 4.3.1 and Python 3.12 for the independent corpus checks.

The requested VS2022 preset is provided, but VS2022 itself was not the compiler
used in these runs. This machine's ignored `CMakeUserPresets.json` supplies the
`local` configure and `local-release` / `local-debug` build presets.

## Results

| Check | Result and scope |
|---|---|
| Latest Release build | Passed |
| Controller suite | 28 QtTest entries passed; optional 500 MiB scenario skipped in the latest UI run |
| Actual compiled QML suite | 7 entries passed, zero failures/skips |
| Corpus / independent decoder | 8 files passed byte equality, independent decoding, and SHA-256 |
| Native packaged startup / CLI restore | Passed with Qt/QML environment variables and development PATH removed |
| Rendered layout inspection | Light/dark, 1180 x 780, and 800 x 600 inspected; native empty-window rendering also inspected |
| Latest core run in sandbox | 37 groups passed; final native-filesystem group could not finish because hard-link creation was denied |
| Earlier unrestricted core baseline | 38 groups passed; retained as historical evidence, not a replacement for the blocked latest run |
| Clean PC / VM without developer tools | Not performed |

The restoration-naming fix reran the controller/QML suites and package smoke
check. Core, corpus, and 500 MiB results retain the earlier evidence; the engine
and HUF1 format did not change.

New controller regressions cover restoring beside an existing PDF, missing
originals, repeated compression/restoration, duplicate names in a batch, multiple
dots, uppercase extensions, Unicode names, extensionless files, dotfiles, and
legacy `.huf.1` archives. The QML regression loads an archive through the picker
handler, verifies its `.pdf` output name in the inspector, clicks Start, and
compares restored bytes while checking the original remains intact.

The QML suite covers file-picker acceptance and batch drops, duplicate filtering,
special-character filenames, output edits across selection changes, mouse/keyboard
Start activation, text-field shortcuts, queue keyboard navigation/removal,
splitter dragging and persisted width, animation frame changes/pause behavior,
and Cancel through the actual button. Picker/drop events are driven through Qt;
this is not automation of clicking Windows Explorer's native picker.

The offscreen platform emits a known missing-font-directory warning; tests load
the host's Segoe UI font. The latest suite emitted no QML engine binding warnings.

## Responsiveness measurements

The final animated-QML test used a 64 MiB file with all byte values repeated.
Cancellation finished in **263 ms**, including the scheduled 250 ms delay before
clicking Cancel. A 20 ms timer observed 12 callbacks with a maximum **29 ms** gap,
including screenshot rendering. No final output was published.

A prior controller-only 500 MiB acceptance run passed compression, restore, byte
verification, and cancellation. For its highly compressible all-`A` fixture:
compression took 9,388 ms; total through restore/verification was 15,804 ms; the
maximum 20 ms timer gap was 56 ms; sampled peak working set was 14,274,560 bytes.
Cancellation took 215 ms, including a scheduled 150 ms delay.

These are local observations. The controller-only measurement does not benchmark
native rendering. Native frame rate, energy use, other DPI settings, and a
1,000-row interactive queue have not been benchmarked.

## Reproduce

Build and test commands are in [BUILDING.md](BUILDING.md). To include the optional
large-file controller scenario:

```powershell
$env:BITFOLD_LARGE_TEST = '1'
ctest --test-dir build -C Release -R '^gui_tests$' --output-on-failure
Remove-Item Env:BITFOLD_LARGE_TEST
```

Tests write logs into their CMake build directory. In a restricted sandbox,
`TEMP` and `TMP` must point to a writable temporary directory. Hard-link coverage
requires an environment that permits creating hard links; do not report the full
core suite as passing when that check is blocked.

## Deployment acceptance

The retained package is **`dist/BitFold`**. Local deployment still reports absent
optional translations and DXC compiler DLLs; local native rendering and startup
passed. Before claiming clean-PC readiness, test the complete folder on a clean
Windows 11 x64 machine/VM, installing a supported x64 Visual C++ Redistributable
at least as new as the build compiler if needed.

Verify double-click launch, text/PNG/PDF restoration, Unicode paths, cancellation,
corrupt-input rejection, repeated batches, drag/drop, and closing during work.
Record OS/runtime versions and results.

## Screenshots

The native empty-window and processing screenshots are from the actual app. The
completed-details screenshot uses seeded presentation values to inspect layout;
its displayed sizes are not measured compression results. See the evidence index.
