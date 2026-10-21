# Architecture and failure semantics

`huffman_core` contains no Qt headers. The algorithm and engine use C++17 and a
small virtual file-service interface. Only `platform/windows_files.cpp` includes
Win32 file APIs. `gui/` is the Qt adapter; the optional CLI also calls the engine.

## Processing

Compression holds the source open with `FILE_SHARE_READ`, denying simultaneous
write/delete sharing. It scans in 64 KiB buffers, builds the tree, rewinds the same
handle, and encodes a second pass. The second pass independently checks byte count,
histogram and CRC. A changed source fails before publication. Decompression first
validates the complete header and archive length, then streams to a temporary file.

Temporary output is exclusively created (`CREATE_NEW`) beside the destination.
Output writes handle short writes and reject zero progress. Finish checks flush
and close before `MoveFileExW(..., 0)` publishes on the same volume without replace
or cross-volume copy flags. The rename is the commit point: cancellation after
commit cannot turn a successful operation into a cancelled result.

Existing paths, including directories and dangling symlinks, are rejected before
processing. The final rename independently prevents an overwrite race. Source and
destination being the same file is covered by the existing-output rule. Temporary
names never use untrusted archive filenames because the archive stores none.

Failure cleanup removes only this operation's temporary file. If removal fails,
`leftoverTemporary` reports its path and the GUI/CLI displays it. Destruction makes
a final best-effort retry. A crash can leave an orphan temp file; no broad cleanup
or deletion sweep runs at startup. Power-loss durability and protection against a
hostile process that can replace directory entries are not promised.

## API

`compress` and `decompress` accept filesystem paths, an optional progress callback,
and a caller-owned atomic cancellation flag. `runOperation` accepts an injected
FileService for tests. Operations are synchronous; callers decide which thread to
use. Result includes status, error code, readable message, input size, committed
output size, elapsed seconds, and any leftover temporary path. Output size is zero
on failure/cancellation. Paths remain Unicode on Windows.

Progress callbacks run on the caller's thread. Exceptions before publication cause
cleanup and CallbackFailed. The final completion notification is best effort:
exceptions there cannot undo a committed file. Input and output services are local
to an operation. Cancellation flag and callback captures must outlive the call.

## GUI lifecycle

The GUI has three layers:

| Layer | Files | Responsibility |
|---|---|---|
| Application | `gui/main.cpp` | Qt startup, theme settings, window geometry, QML loading |
| Operations | `BatchController.*`, `Preparation.*`, `Worker.*` | Queue/model state, background preparation, sequential operations, cancellation |
| Interface | `gui/qml/` | Layout, controls, animation, and presentation |

`Main.qml` owns the workspace and resizable divider. `QueueDelegate.qml` renders
one job; `Inspector.qml` displays its paths and results. `MotionButton.qml`,
`FileBadge.qml`, `StatusPill.qml`, and `ProgressTrack.qml` are reusable controls.
The current window uses a solid background. `AmbientBackground.qml` remains a
reusable component; it is not instantiated by the current main window. Control
animations do not change engine progress or operation results.

The workspace divider has zero-width minima for both panels and no arbitrary
inspector cap. The only maximum is the available workspace minus its 16-pixel
handle, so either panel can collapse while the handle stays accessible. It stays
inline at compact widths. Panel content is clipped; queue actions and rows scroll
horizontally when necessary. Mouse dragging and keyboard adjustment share the
same bounds, and double-click/Home reset to 320 pixels. The saved split ratio
survives window resizing and reopening; the old pixel-width preference is used
when migrating settings that do not yet have a ratio.

The QML-independent BatchController owns the JobQueueModel. `busy` covers both
preparation and file processing; `preparing` and `preparationProgress` expose the
preparation phase. Preparation inspects files, detects archives, and allocates
names from a value snapshot in a cancellable QThread. It never accesses the live
model. Queued progress deliveries are throttled, and completed snapshots commit
on the UI thread with grouped insertions. Cancellation discards uncommitted queue
and setting changes; closing and destruction wait for the thread to stop.

File processing runs one QObject worker in one QThread at a time. Queued worker
deliveries update model roles and controller properties consumed by QML. Controls
that modify jobs are disabled during both phases. Cancel sets a shared atomic
directly, rather than queueing a slot behind the running job.
The worker checks it each chunk and every 4,096 processed symbols. OS I/O may block;
there is no hard real-time cancellation guarantee.

Generated output names reserve both queued sources and other outputs. Collisions
insert ` (1)`, ` (2)`, etc. before the original file's final extension, keeping
Windows file associations intact. For example, a repeated compression produces
`report (1).pdf.huf`; restoring `report.pdf.huf` beside `report.pdf` produces
`report (1).pdf`. Restore also recognizes the legacy `.huf.1` archive suffix.
Archives without a recognized suffix get a `.decoded` suggestion because HUF1
does not store filenames. Explicitly edited destinations are respected and an
existing destination still fails safely, including if it appears after queueing.

Preparation caches canonical output-directory identities and the next suffix for
each generated name, and checks in-memory reservations before probing disk.
Automatic stems are shortened to the destination volume's UTF-16 filename limit;
extensions, archive suffixes, counters, and surrogate pairs are preserved. An
extension that cannot fit is reported for manual correction. The Windows file
service rejects explicit overlength names and names ending in a space or period
before creating output. HUF1 still contains no filename metadata.

Each job records its settings revision and whether its destination was edited.
Retry refreshes failed/cancelled jobs under current settings. Explicit destinations
survive unchanged settings; changing settings regenerates them, while a later
explicit edit wins. `startWithOutputFolder(QString)` commits the typed folder
draft through preparation before starting processing; cancellation prevents a
deferred start. Both Enter keys use this same entry point. Removing checked rows
retains the inspector when its job remains in the queue.

Progress events are throttled to one per 100 ms within a stage; stage transitions
are delivered immediately. Compression uses scan 0–50%, encode 50–99%, then 100%
after publication. Decompression uses 0–99%, then 100%. Empty files avoid division
by zero. Finalizing includes output flush/close and safe publication.

Worker completion quits the thread through thread-safe quit(); thread completion
schedules worker deletion. A window-close request during work sets cancellation
and defers closure until the worker has stopped. The destructor also has a defensive
cancel/quit/wait fallback. Neither terminate() nor a running-QThread deletion is used.

## Complexity

For N input bytes, k distinct symbols and B encoded bits: counting is O(N), heap
construction O(k log k), tree traversal O(k + sum of code lengths), and the simple
bitwise encoder/decoder O(N + B). Here k <= 256, with at most 511 nodes and 255-bit
codes. Memory is bounded by buffers, tree and code table rather than file size.
With a fixed byte alphabet, worst-case code length is a constant, but reporting B
explains the actual work more accurately than ignoring encoded bits.
