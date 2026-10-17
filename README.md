# BitFold

A Windows desktop compression tool based on Huffman encoding in C++17 and Qt Quick/QML.
The engine is independent of Qt. It compresses one file into a versioned `.huf` archive
and restores the original bytes. Existing files are never replaced.

## Quick start

The staged Release application is `dist/BitFold/HuffmanTool.exe` after packaging.
Keep the entire distribution folder together; the executable needs its Qt DLLs and
the `platforms` folder. Install Microsoft's supported x64 Visual C++ Redistributable
if required. A clean-machine test is a separate acceptance check; see `docs/TESTING.md`.
The interface uses Qt Quick Controls' FluentWinUI3 style, with System, Light and Dark
theme choices.

Add or drop one or more files into the queue, choose an operation and output
folder, then click **Start batch**. **Auto-detect each file** compresses regular
files and restores HUF1 / `.huf` archives, so both can share a batch. Each file
produces a separate output; this is not a multi-file archive format.

- Leave the output folder empty to save beside each source. Generated names
  receive numeric suffixes when necessary, including collisions inside a batch.
- Select a row to inspect source/output paths, customize a queued output name,
  or read its result. Changing operation or destination resets pending output names.
- Add files with **Ctrl+O**, remove selected rows, or clear completed files.
- Failures do not stop later files. **Retry unsuccessful** queues failed and
  cancelled items again; review their outputs and press Start batch to retry.
- **Cancel batch** stops the active file cooperatively and keeps unstarted files
  queued. Closing during work waits for cancellation and temporary-file cleanup.
- **Open output folder** opens the selected successful file's folder, or the
  most recently saved output folder. Queue history lasts for the current session.

Files are processed sequentially, and existing outputs are never replaced.
Progress represents the fraction of files processed, with progress within the
active file; it is not an estimate of time remaining. Header overhead means
small files and already-compressed media can become larger. Folders are not
accepted as inputs.

## Build with the requested kit

Install Visual Studio 2022's Desktop development with C++ workload, a Windows SDK,
CMake 3.22+, and Qt 6.8+ for **MSVC 2022 x64**, including Quick, Quick Controls,
and Quick Dialogs. Do not mix a MinGW Qt kit with MSVC.
Open `CMakeLists.txt` in Qt Creator or Visual Studio, or use a developer PowerShell:

```powershell
cmake --preset vs2022 -DCMAKE_PREFIX_PATH="C:/Qt/6.8.3/msvc2022_64"
cmake --build --preset release
ctest --test-dir build -C Release --output-on-failure
```

No Qt installed? Build and test the engine and command-line tool:

```powershell
cmake --preset core-vs2022
cmake --build --preset core-release
ctest --preset core-release
build-core/Release/bitfold_cli.exe compress input.txt input.txt.huf
build-core/Release/bitfold_cli.exe decompress input.txt.huf restored.txt
```

The CLI accepts Unicode paths, supports Ctrl+C, and exits with 0 on success, 1 on
failure, 2 for invalid arguments, or 130 for cancellation. It will not overwrite
an existing output. Quote paths containing spaces.

This checkout was also built using the locally available **Visual Studio Build
Tools 2026 / MSVC 19.51** and Qt **6.8.3's MSVC 2022 binary kit**. That is the tested
compiler combination, not a claim that VS2022 itself was installed. Reproduce it
with `-G "Visual Studio 18 2026" -A x64` in place of the VS2022 preset. The exact
local Qt path is recorded in `docs/TESTING.md`; it is not hardcoded into the project.

## Structure

- `core/`: deterministic tree, arbitrary-length codes, CRC, format, bit I/O, engine.
- `platform/`: Windows input locking and exclusive temporary-file publication.
- `gui/`: Qt Quick/QML interface, queue model, batch controller, worker thread,
  progress, cancellation and results.
- `cli/`: a small executable for scripts and independent verification.
- `tests/`: core fault-injection tests, native filesystem tests, GUI workflows,
  independent Python format oracle, and file-corpus verification.
- `resources/`: original application icon and Windows/Qt resources.
- `scripts/`: repeatable packaging.
- `docs/`: format, architecture, testing evidence, demo and viva notes.

## Format and boundaries

HUF1 uses a fixed 2,076-byte header: magic, original size, exact payload bit count,
256 64-bit frequencies, content CRC-32, and header CRC-32. All integers are
little-endian and payload bits are MSB-first. See `docs/FORMAT.md` before writing
another encoder or decoder.

V1 preserves file contents only: no filenames, timestamps, permissions, encryption,
directories, or multiple files. CRC detects accidental corruption, not deliberate
tampering. Support is Windows x64; the Qt-free core can be reused elsewhere after
adding and testing a platform file service. Device paths and NTFS alternate data
streams are rejected. Input must be a regular file with no incompatible open writer.

Canonical Huffman, multi-file archives, ZIP comparison, stored/raw blocks, installers,
and visual tree explorers remain future work. An incompatible format gets a new
magic/version; it must not silently change HUF1.

## Packaging

```powershell
./scripts/package.ps1 -QtRoot C:/Qt/6.8.3/msvc2022_64 -BuildDir build -QtSourceArchive C:/Downloads/qtbase-everywhere-src-6.8.3.zip
```

Packaging requires a fresh destination and never deletes an existing package.
See the generated `THIRD_PARTY_NOTICES.md`, Qt license texts, and the testing
checklist before distributing. No paid service is required.
