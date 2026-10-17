# Five-minute demonstration

1. Launch `HuffmanTool.exe` from the complete distribution folder.
2. Choose repetitive text, compress it and explain both the header and payload.
3. Drop the resulting `.huf` file. Decompress to a new filename and compare bytes
   or run `certutil -hashfile` with SHA256 on both original and restored files.
4. Compress a small PNG/PDF and explain why total size may increase.
5. Show that an existing output is refused and a corrupt archive fails without a
   restored file being published.
6. Start a large file, interact with the window, cancel, and show that there is no
   completed output or leftover temporary file under normal conditions.

## Questions to prepare

**Why greedy?** Repeatedly combine the two least frequent nodes. An exchange
argument places two least-frequent symbols as deepest siblings in an optimal
prefix tree; merging them reduces the problem to a smaller optimal subproblem.

**What is optimal?** Huffman minimizes weighted code length among binary,
symbol-by-symbol prefix codes for the provided frequencies. It does not capture
repeated strings like dictionary compressors and is not universally best.

**Why original size and bit count?** Original size bounds output; bit count defines
the exact encoded payload and padding. Both must agree with the frequency table.
Redundant information helps reject malformed files, but neither replaces a CRC.

**Why tie-breaking?** Two correct Huffman implementations can construct different
trees when frequencies tie. HUF1 defines a total order so the same histogram
always reconstructs the same tree and bit assignments.

**Why does a tiny file grow?** The fixed header is 2,076 bytes. Compression savings
must exceed that cost. Random or already-compressed bytes tend to have similar
frequencies and offer little benefit to bytewise Huffman coding.

**Why a single-symbol bit?** A one-node tree normally has a zero-length path. V1
explicitly assigns `0` so every emitted byte still corresponds to an input bit.
The original byte count and padding rule remove ambiguity.

**Does CRC make an archive secure?** No. It detects accidental corruption with a
finite probability of collision. It is neither encryption nor authentication.

**How is file safety implemented?** Write a unique temporary file, validate it,
flush/close, then publish without replacing an existing destination. Rejecting an
existing filename only at the start would leave a race window.

**Why not a queued Cancel slot?** The worker may be busy and unable to process its
event queue. A shared atomic cancellation flag can be read inside its current loop.

**Why not kill the thread?** Abrupt termination can leave resources and files in
inconsistent states. Cooperative cancellation reaches cleanup normally.

**Why not use ZIP/zlib?** They are appropriate existing solutions for general
compression. This project intentionally implements Huffman to teach its algorithm,
binary format design, streaming I/O and desktop worker lifecycle.

Report only the performance and platforms actually measured in `TESTING.md`.
