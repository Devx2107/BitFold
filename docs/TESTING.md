# Verification record — 17 October 2026

## Tested environment

- Windows 11 x64, Windows SDK 10.0.26100.0.
- CPU: Intel Core i5-10400F @ 2.90 GHz; files were on the host's C: volume.
- Visual Studio Build Tools 2026, MSVC 19.51.36260.0.
- CMake 4.3.1-msvc1.
- Qt 6.8.3, official `msvc2022_64` kit, dynamically linked.
- Python 3.12 for independent format/corpus checks.

The requested VS2022 preset is included, but the actual installed compiler is
VS2026. A VS2022 compiler run and a clean-PC/VM deployment run are **not verified**.

The downloaded Qt kit is local to this task at:
`C:/Users/DevX/Documents/Codex/2026-10-17/plan-huffman-compression-tool-c-and/work/Qt/6.8.3/msvc2022_64`.
An ignored `CMakeUserPresets.json` supplies `local`, `local-release`, and
`local-debug` presets for this machine. No global PATH or existing toolchain
configuration was changed.

## Results

| Check | Result |
|---|---|
| Full Release build | Passed |
| Full Debug build | Passed |
| Core CTest suite, Debug and Release | 38 test groups passed |
| Core AddressSanitizer, RelWithDebInfo | 38 test groups passed; no reported sanitizer errors |
| GUI regular scenarios, Debug | Passed; optional 500 MiB case skipped in this configuration |
| GUI Release, including 500 MiB case | 8 QtTest entries passed, including init/cleanup; zero failed/skipped |
| Independent Python decoder | All 8 corpus files matched originals |
| Independent ABBA golden archive | Exact bytes matched Python struct/zlib reference |
| SHA-256 / byte equality | All 8 files matched; certutil independently checked the 7 nonempty files |
| Package startup with development PATH removed | Passed with native Windows Qt platform plugin |
| Packaged CLI round-trip | Passed |
| Visual inspection of rendered window | Passed after supplying the headless test font |
| Clean machine with no developer tools | Not performed |

Core test groups cover deterministic ties, prefix codes, known weighted path
length, >64-bit code sequences, >4 GiB synthetic counters, checked overflow,
MSB-first bit packing, chunk boundaries, random data, partial reads, corrupt
headers/content, truncation, padding, trailing bytes, every single-byte low-bit
mutation of the golden archive, injected I/O failures, cancellation, callbacks,
input changes, progress semantics, Unicode paths, hardlinks, source write-locking,
and real no-overwrite publication races.

The I/O fault tests inject partial-write/disk-full and flush/close errors through
the file-service boundary. They do not physically fill a disk or induce a kernel
close failure. Files larger than 4 GiB were not actually processed: the 64-bit
boundary test checks synthetic header/tree arithmetic.

## 500 MiB acceptance measurement

Latest Release run, on the development host's local temporary directory:

- Input: **524,288,000 bytes**, all byte `A` (explicitly a highly compressible fixture).
- Compression including GUI completion observation: **8,145 ms**.
- Total through restore and byte verification: **13,168 ms**.
- Maximum observed 20 ms GUI heartbeat gap: **32 ms**, with 636 timer callbacks.
- Peak sampled process working set: **27,000,832 bytes** (about 25.8 MiB).
- Separate cancellation run: **206 ms** from start, including a scheduled 150 ms
  delay before pressing Cancel; no final output was published.

These numbers are fixture- and machine-specific, not throughput guarantees for
random files, network disks, or all hardware. The GUI interaction tests run with
Qt's offscreen platform; package startup additionally exercised native qwindows.
Full interactive native-window performance has not been separately benchmarked.
The full QtTest evidence is saved in `evidence/gui-release.txt`.

## Corpus

| Fixture | Original bytes | Archive bytes |
|---|---:|---:|
| Empty | 0 | 2,076 |
| One byte | 1 | 2,077 |
| ABBA golden | 4 | 2,077 |
| Repetitive Unicode-named text | 30,000 | 15,826 |
| Valid generated PNG | 74 | 2,120 |
| Valid generated PDF | 593 | 2,427 |
| All byte values repeated | 2,048 | 4,124 |
| Seeded random bytes | 200,000 | 202,076 |

On this host certutil rejects zero-byte files with ERROR_FILE_INVALID. The empty
file was verified by byte equality, independent decoding, and Python SHA-256
against the standard empty digest; it is not reported as a successful certutil run.

## Reproduce

From a shell where CMake and the matching compiler are available:

```powershell
cmake --preset local
cmake --build --preset local-release
ctest --preset local-release
cmake --build --preset local-debug
ctest --preset local-debug
python tests/corpus_test.py build/Release/bitfold_cli.exe
python tests/package_smoke.py dist/BitFold
```

To include the larger GUI case:

```powershell
$env:BITFOLD_LARGE_TEST = '1'
ctest --test-dir build -C Release -R gui_tests --output-on-failure
Get-Content build/gui-test-results.txt
Remove-Item Env:BITFOLD_LARGE_TEST
```

To reproduce ASan, configure a separate build directory with
`-DHUFFMAN_BUILD_GUI=OFF -DHUFFMAN_SANITIZE=ON`, build RelWithDebInfo, and run CTest
with that configuration. Include the compiler's `bin/Hostx64/x64` directory in the
process PATH so the ASan runtime DLL can be loaded. This was tested with MSVC.

The offscreen Qt plugin may warn that its font directory is absent. Tests load
Segoe UI explicitly from Windows for screenshots; the deployed native Windows
plugin uses Windows font discovery. No Microsoft font files are redistributed.

## Clean-PC acceptance still required

Copy the entire `dist/BitFold` folder to a clean Windows 11 x64 machine or VM.
Install the official supported x64 Visual C++ Redistributable if necessary, using
a version at least as new as the build compiler. Then verify double-click launch,
text/PNG/PDF restore, Unicode paths, cancellation, corrupt-input rejection,
repeated operations, drag/drop, and closing during work. Record the OS/runtime
versions and results before claiming clean-PC readiness.

The earlier Widgets deployment emitted warnings about absent translations and
optional DXC shader compiler files. The clean-machine test above remained required.
That Widgets deployment has since been replaced by the Qt Quick interface described
below.

## Queue UI follow-up - 17 October 2026

The queue-based UI was built and checked on the current Windows 11 workspace
using Qt 6.8.3 **MinGW 13.1.0** and its matching compiler, installed only under
ignored `build-qt/`. This is separate from the earlier MSVC verification above.
The system's GCC 15 UCRT kit is incompatible with this Qt kit; use the matching
compiler and runtime. The CLI now selects its Unicode entry point on MinGW.

The following user-facing checks describe the prior Widgets frontend; they are
historical and are not claims of current QML interaction coverage.

Validated behaviors:

- Single-file compression/restoration, Unicode paths, empty input and corrupt archives.
- Mixed auto-detected batches, duplicate input filtering, and same-name files from
  different directories sharing an output folder.
- Existing output preservation, including outputs created after queueing.
- Continuing after errors, retrying only unsuccessful files, and retaining custom
  output names when more files are added.
- Cancellation leaves unstarted files queued; resuming processes those files.
- Removal/clear controls and per-file result selection.
- Default and 800 x 740 layouts: no table/path overlap, with persistent batch actions.
- Empty, queued and completed screenshots inspected from the actual Qt widgets.

Release CTest passed both suites. The GUI suite passed all 12 entries with the
optional 500 MiB scenario enabled (zero failures/skips). That run measured 11,176 ms
for compression, 25,562 ms through restore/byte verification, a 618 ms maximum GUI
heartbeat gap, 33,398,784 bytes peak sampled working set, and 232 ms cancellation
including the scheduled 150 ms delay. An earlier run exceeded the existing one-second
heartbeat threshold; its cause was not established. These timings are observations
from this host, not performance guarantees.

Local reproduction (PowerShell, from the repository root):

```powershell
$env:PATH = "$PWD/build-qt/6.8.3/mingw_64/bin;$PWD/build-qt/Tools/mingw1310_64/bin;$env:PATH"
cmake -S . -B build-desktop -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_CXX_COMPILER="$PWD/build-qt/Tools/mingw1310_64/bin/g++.exe" `
  -DCMAKE_PREFIX_PATH="$PWD/build-qt/6.8.3/mingw_64"
cmake --build build-desktop -j 4
$env:BITFOLD_LARGE_TEST = '1'
ctest --test-dir build-desktop --output-on-failure
```

The local executable is `build-desktop/HuffmanTool.exe`. Its Qt/MinGW runtime
libraries are staged beside it for local startup; this is not a clean-PC acceptance
or a replacement for the distribution/license process described above.

## Qt Quick migration verification - 17 October 2026

The Widgets frontend and its window class were removed. The executable now loads
the `BitFold/Main` QML module using Qt 6.8.3 Quick, Quick Controls, Quick Dialogs,
and the FluentWinUI3 controls style with Fusion fallback. Batch scheduling and
queue data live in `BatchController` and `JobQueueModel`; the Qt Quick interface
uses stable job IDs and retains selection while the active job changes.

Verified on Windows 11 using the matching Qt 6.8.3 MinGW 13.1 kit under the ignored
`build-qt/` folder:

- Release configure/build, QML compilation, native application startup, and CTest.
- Empty-queue screenshot at the default window size. The queue, operation/output
  toolbar, inspector, theme selector, and persistent batch footer rendered.
- Controller checks for mixed compression/restoration, duplicate paths, collision
  naming, existing and late-created output collisions, stable IDs, retries,
  cancellation, and close-after-cancel cleanup.
- Optional 500 MiB round-trip and responsiveness run: compression 11,295 ms,
  round-trip verification 21,116 ms, 976 heartbeat ticks, maximum heartbeat gap
  220 ms, and peak sampled working set 14,536,704 bytes. Scheduled cancellation
  completed in 230 ms including the 150 ms timer delay.
- `windeployqt --qmldir gui/qml` scanned the FluentWinUI3, Fusion, Quick Dialogs,
  and other imported QML modules. A staged package launched with Qt/QML environment
  variables and development PATH removed, and the CLI round-trip passed after the
  matching MinGW runtime DLLs were placed beside the executable.

The package startup check here validates the local MinGW staging path. The release
packaging script targets the documented MSVC kit, and clean-machine MSVC deployment
acceptance remains outstanding. Full interactive Quick Test coverage across themes,
scaling levels, and a 1,000-row queue also remains outstanding.
