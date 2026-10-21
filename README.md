# BitFold

A Windows desktop tool for compressing and restoring individual files with Huffman
coding. The engine uses plain C++17; the interface uses Qt 6 Quick/QML.
The desktop window is titled **BitFold Installer** and uses a solid background.

## Run the app

For another PC, share **[BitFold-Setup-1.0.1-x64.exe](BitFold-Setup-1.0.1-x64.exe)**
from this folder. Double-click it, approve
Windows' administrator prompt, and follow Setup. It includes Qt and the Microsoft
x64 runtime, adds shortcuts and an uninstall entry, and offers to launch BitFold.
No separate downloads or internet connection are needed during installation.
See [installation details](docs/INSTALLING.md) and [verification limits](docs/TESTING.md).

For portable use, open **`dist/BitFold/HuffmanTool.exe`**. Keep that entire folder
together, including Qt DLLs, plugins, license notices, and source archives.
Portable use may require installing the Microsoft x64 runtime separately.

The setup EXE, its checksum, `dist/`, and build output are generated locally and
are not tracked by Git. A fresh clone must be built and packaged before the app
is available there.

## Use it

1. Choose **Add files** or drag files onto the queue.
2. Choose **Compress**, **Restore**, or **Auto-detect each file**.
3. Leave the output folder empty to save beside each source, or choose a folder.
4. Click **Start batch**. Select a file to inspect its output path and results.

Use **Select All** or **Ctrl+A** to select the entire queue. Only each file's
**Select** button highlights; related information retains its neutral appearance.

- Each input produces its own output; a batch is not a multi-file archive.
- Existing files are never overwritten. Numbered copies keep their extensions:
  `report (1).pdf` when restoring, or `report (1).pdf.huf` when compressing.
- File inspection and output naming run in the background. Wait for preparation
  to finish before starting; **Cancel** during preparation leaves the queue unchanged.
- A typed output-folder draft is applied when you start the batch. **Choose folder**
  applies the chosen folder immediately and prepares pending names again.
- Edit a pending/unsuccessful file's output path in the details panel.
- **Cancel** stops the active file safely and leaves unstarted files queued.
- **Retry unsuccessful** requeues failed/cancelled files using current batch settings.
  With unchanged settings, explicit output paths are retained; later explicit edits
  take precedence. Changing batch settings regenerates pending destinations.
- Long automatic names are shortened while preserving extensions and collision
  numbers. Explicit names that are too long or end in a space/period fail with a
  message and remain editable.
- Drag the divider across the full workspace, including either edge to collapse
  a panel. It remains available in compact windows and remembers your split.
- Double-click the divider, or focus it and press Home, to restore the default.
  Narrow queue controls and file rows can scroll horizontally.
- System, Light, and Dark themes are available. Queue history lasts one session.

Restore removes the final `.huf` from the archive's name. Older numbered archives
such as `report.pdf.huf.1` are supported too. Keep the original extension before
`.huf`: the archive stores file bytes, not its original filename. If an archive
has been renamed without that suffix, choose the correct output filename in the
details panel; the suggested name ends in `.decoded`.

| Shortcut | Action |
|---|---|
| Ctrl+O | Add files |
| Ctrl+Enter | Start the batch |
| Alt+C | Cancel active work |
| Up / Down in the queue | Inspect the previous / next file |
| Space in the queue | Toggle the current file's selection |
| Ctrl+A / Delete | Select all / remove selected queue entries |

Text fields keep their normal editing shortcuts. Tab to the divider and use Left /
Right to adjust its width, or Home to reset it.

## Build and test

Requires Windows x64, C++17, CMake 3.22+, and Qt 6.8+ with Quick, Quick Controls, and
Quick Dialogs. Use the matching **MSVC 2022 x64 Qt kit** with an MSVC compiler.
Test builds also require Qt Test and Qt Quick Test.

From a Visual Studio 2022 Developer PowerShell:

```powershell
cmake --preset vs2022 -DCMAKE_PREFIX_PATH="C:/Qt/6.8.3/msvc2022_64"
cmake --build --preset release
ctest --test-dir build -C Release --output-on-failure
```

See [BUILDING.md](docs/BUILDING.md) for this machine's local preset, engine-only
builds, CLI usage, and packaging. See [TESTING.md](docs/TESTING.md) for what has
actually been verified and the remaining checks.

## Repository map

| Folder | Purpose |
|---|---|
| `core/` | Qt-free Huffman algorithm, bit I/O, format validation, and engine |
| `platform/` | Windows file locking, temporary files, and safe publication |
| `gui/` | Qt controller/worker and reusable QML interface components |
| `cli/` | Command-line compression and restoration |
| `tests/` | Core, controller, rendered-QML, corpus, and package checks |
| `resources/` | Application icon and Windows resources |
| `scripts/` | Portable packaging and offline installer builders |
| `installer/` | Windows Setup definition and Microsoft runtime detection |
| `docs/` | Build guide, architecture, format, verification, and demo notes |
| `licenses/` | Third-party license texts; retain when distributing |
| `dist/BitFold/` | Current generated runnable package |
| `BitFold-Setup-1.0.1-x64.exe` | Single-file offline installer at the repo root; share this file |

Build directories (`build*/`) are disposable CMake output. Machine-specific
`CMakeUserPresets.json` is local and ignored. Source and documentation remain the
source of truth; older distributions are not kept in the repository.

## Technical reference

- [Architecture and failure handling](docs/ARCHITECTURE.md)
- [HUF1 binary format](docs/FORMAT.md)
- [Demo and viva notes](docs/DEMO_AND_VIVA.md)
- [Third-party notices](THIRD_PARTY_NOTICES.md)

HUF1 has a fixed 2,076-byte header, so small or already-compressed files may grow.
It preserves file bytes, not filenames, timestamps, permissions, folders, or
multiple files. CRC detects accidental corruption; it is not encryption or
authentication. Windows x64 is the supported platform.
