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
| Controller suite | 36 QtTest entries passed; opt-in 500 MiB scenario skipped in this regular run (earlier acceptance run retained) |
| Actual compiled QML suite | 11 entries passed, zero failures/skips |
| QML interaction suite | 11 entries passed, including full divider travel, collapse, double-click/Home reset, and resizing at 1180/800 pixels |
| Corpus / independent decoder | 8 files passed byte equality, independent decoding, and SHA-256 |
| Native packaged startup / CLI restore | Passed with Qt/QML environment variables and development PATH removed |
| Layout coverage | Latest QML bounds checks at 1180 x 780 and 800 x 600; retained earlier light/dark and native visual inspections |
| Latest core run in sandbox | 38 groups passed; final native-filesystem group could not finish because hard-link creation was denied |
| Current unrestricted core run | All 39 groups passed, including hard links, source locking, and publication races |
| Installer runtime policy | 19 checks passed: numeric versions, success/failure/cancellation, already-installed results, and restart handling |
| Installer build guards | 7 rejection checks passed, including unsigned/wrong-architecture prerequisites and output overwrite protection |
| Native installer / reinstall / uninstall | Passed in an isolated per-user installation, including long paths, both shortcuts, all package file hashes, native startup, CLI restore, and preservation of user archives |
| Clean PC / VM without developer tools | Not performed |

The 1.0.1 divider release was verified on 2026-10-21. Its Release build and
all four CTest suites passed with native filesystem permissions. The divider
reaches both workspace edges at wide and compact window sizes; either panel can
collapse while its handle remains reachable. Double-click and Home restore the
default width. Tests also cover preserving collapsed panels when resizing and
restoring the saved split when reopening the window.

The six-bug fix was verified on 2026-10-19. Its regular controller run skips
the opt-in 500 MiB case; that case was subsequently run on its own and passed.
The HUF1 format and compression algorithm did not change. Platform validation now
rejects unusable/overlength output names before creating a temporary file.

New controller regressions cover restoring beside an existing PDF, missing
originals, repeated compression/restoration, duplicate names in a batch, multiple
dots, uppercase extensions, Unicode names, extensionless files, dotfiles, and
legacy `.huf.1` archives. The QML regression loads an archive through the picker
handler, verifies its `.pdf` output name in the inspector, clicks Start, and
compares restored bytes while checking the original remains intact. Added checks
cover transactional preparation cancellation/close, automatic name shortening,
surrogate boundaries, invalid explicit paths remaining editable, retrying under
changed settings, cancelled retries, and later manual edits taking precedence.

The QML suite covers file-picker acceptance and batch drops, duplicate filtering,
special-character filenames, output edits across selection changes, mouse/keyboard
Start activation, text-field shortcuts, queue keyboard navigation/removal,
splitter dragging and persisted split ratio, the current solid background,
and Cancel through the actual button. Both Enter keys, typed-folder draft commits
with mouse/keyboard Start, preservation of unrelated inspected rows after removal,
and a rendered 400-file import are covered. Picker/drop events are driven through Qt;
this is not automation of clicking Windows Explorer's native picker.

The offscreen platform emits a known missing-font-directory warning; tests load
the host's Segoe UI font. The latest suite emitted no QML engine binding warnings.

## Responsiveness measurements

The audit's 400-file duplicate-name import took **28,629 ms**, with preparation
blocking the UI thread. The first restricted run after the fix took **1,177 ms**
with a maximum **30 ms** heartbeat gap. In the final unrestricted run, the
controller fixture took **610 ms** with a **29 ms** gap; the actual offscreen QML
window imported 400 files in **547 ms**, observing 24 timer callbacks and a maximum
**84 ms** gap. Both use a 20 ms heartbeat. The controller test also publishes all
400 unique archives, preserves an existing archive, and checks repeated-import
deduplication and grouped row insertion. Timings are local observations, including
test polling; they are not guarantees for other disks or network paths.

The earlier animated-QML cancellation test used a 64 MiB all-byte-values fixture.
Cancellation finished in **264 ms**, including the scheduled 250 ms delay before
clicking Cancel. A 20 ms timer observed 12 callbacks with a maximum **27 ms** gap.
No final output was published.

The retained 2026-10-19 controller-only 500 MiB acceptance run passed compression, restore, byte
verification, and cancellation. For its highly compressible all-`A` fixture:
compression took 9,686 ms; total through restore/verification was 14,740 ms; the
maximum 20 ms timer gap was 30 ms; sampled peak working set was 14,192,640 bytes.
Cancellation took 217 ms, including a scheduled 150 ms delay.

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
requires an environment that permits creating hard links. The current complete
39-group result was obtained outside the restrictive sandbox; the separate
sandbox result remains labelled incomplete.

## Deployment acceptance

The recommended shareable artifact is **`BitFold-Setup-1.0.1-x64.exe`** at the
repository root.
It contains the complete portable package and the signed Microsoft x64 runtime
installer. The retained portable package is **`dist/BitFold`**. Local deployment still reports absent
optional translations and DXC compiler DLLs; local native rendering and startup
passed. Setup installs its bundled runtime automatically if a sufficient x64
version is missing. See [INSTALLING.md](INSTALLING.md).

The 1.0.1 installer was verified on 2026-10-21 using Inno Setup 7.1.0. The native test
installed every package file into a deeply nested folder, checked all SHA-256
hashes, verified desktop/Start menu shortcuts and Windows uninstall registration,
started the native Qt app with development paths removed, round-tripped a file,
reinstalled, and uninstalled. User notes and archives survived both operations;
the pre-existing shared runtime was unchanged. An earlier Inno Setup 6 candidate
failed in the long-path fixture and was replaced; it is not the retained installer.

The host already had runtime 14.51.36247.0, so the native run exercised the
prerequisite-skip path. The missing-runtime, elevation-denied, and real restart
paths still need a disposable clean-machine test; policy tests cover their
decision rules, not an actual Microsoft installation. Normal all-users Program
Files installation and Windows 10 have not been exercised. The installer is not
Authenticode-signed.

Before claiming clean-PC readiness, run Setup on a clean Windows 11 x64 VM with
the network disconnected and no Visual C++ runtime installed. Check that the
bundled prerequisite installs and BitFold starts through Finish and both shortcuts.

Verify double-click launch, text/PNG/PDF restoration, Unicode paths, cancellation,
corrupt-input rejection, repeated batches, drag/drop, and closing during work.
Record OS/runtime versions and results.

## Screenshots

The divider screenshots are rendered QML test fixtures with example filenames;
they show the two collapsed layouts. The older native empty-window and processing screenshots are from the actual app. The
completed-details screenshot uses seeded presentation values to inspect layout;
its displayed sizes are not measured compression results. See the evidence index.
