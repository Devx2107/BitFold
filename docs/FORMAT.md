# HUF1 format specification — frozen v1

## Byte layout

| Offset | Bytes | Field |
|---:|---:|---|
| 0 | 4 | ASCII `HUF1` |
| 4 | 8 | Unsigned original byte count |
| 12 | 8 | Unsigned meaningful payload bit count |
| 20 | 2048 | 256 unsigned 64-bit frequencies, ordered by byte value 0..255 |
| 2068 | 4 | CRC-32 of original contents |
| 2072 | 4 | CRC-32 of bytes 0..2071 |
| 2076 | variable | Packed Huffman payload |

Multibyte fields are explicitly little-endian. There is no ABI padding. CRC is
CRC-32/ISO-HDLC: reflected polynomial `0xEDB88320`, initial register `0xFFFFFFFF`,
final XOR `0xFFFFFFFF`; ASCII `123456789` has CRC `0xCBF43926`. Empty content has CRC 0.

## Tree reconstruction

Create one leaf per nonzero frequency. Heap order is `(frequency, minimum byte
value in subtree)`, ascending. Pop two nodes; the first is left, the second right.
The parent has their summed frequency and minimum symbol. Repeat until one node
remains. Disjoint live subtrees have distinct minimum symbols, so ties are total.
Left is bit 0; right is bit 1. No host-specific pointer or allocation order matters.

A one-leaf tree assigns code `0` (one bit). Empty input has no tree. Code sequences
must support up to 255 bits; do not store every code in a uint64_t.

## Bitstream

Write code bits in root-to-leaf order. Fill each byte from bit 7 down to bit 0.
Unused low bits in the final byte are zero. Payload bytes = `bits / 8 + (bits % 8 != 0)`.
No footer, extra bytes, or concatenated archives are allowed.

For `ABBA`, A and B each have frequency 2; A=0, B=1. The payload is 0110 padded
with zeros, giving byte `0x60`. Content CRC bytes are `6b e5 66 b2`; header CRC
bytes are `99 f0 df c3`. The complete archive is 2,077 bytes. The Python oracle
in `tests/golden_reference.py` constructs this independently using struct and zlib.

## Mandatory rejection conditions

- Truncated header, wrong magic, unsupported version, or header CRC mismatch.
- Frequency sum overflow or sum unequal to original size.
- Tree/weighted-length arithmetic overflow or inconsistent payload bit count.
- File length unequal to `2076 + payload bytes`.
- Nonzero content CRC on empty input.
- Premature payload exhaustion, invalid single-symbol bit, excess decoded symbol
  counts, incorrect final counts, or unused meaningful bits.
- Nonzero final padding, trailing bytes, or content CRC mismatch.

Every node sum and weighted bit count uses checked uint64_t arithmetic. Inputs
whose resulting sizes cannot be represented fail explicitly; a 64-bit header is
not a promise that every theoretical 64-bit size can be processed.

The decoder produces exactly the declared original size and finishes at a symbol
boundary. Every nonempty code consumes at least one bit, so validated original
size is at most payload bit count. No memory is allocated from the original-size
field. CRC is integrity checking, not a signature or malicious-tampering defense.

Empty archives are valid 2,076-byte files. Single-symbol archives contain actual
zero payload bits, one per source byte; there is no implicit-repeat shortcut.

Future incompatible encodings must use a new format version. Canonical codes or
raw/stored mode cannot be introduced under HUF1 without breaking this contract.
