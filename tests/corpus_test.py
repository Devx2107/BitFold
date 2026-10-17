"""Independent CLI corpus/format checks; Python standard library only.
Usage: python tests/corpus_test.py build/Release/bitfold_cli.exe
"""
from pathlib import Path
import hashlib
import heapq
import random
import struct
import subprocess
import sys
import tempfile
import zlib
from golden_reference import golden


def png():
    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', 8, 8, 8, 2, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress((b'\0' + bytes([20, 100, 150]) * 8) * 8)) + chunk(b'IEND', b''))


def pdf():
    result = bytearray(b'%PDF-1.4\n')
    stream = b'BT /F1 18 Tf 40 100 Td (BitFold round trip) Tj ET\n'
    objects = [b'<< /Type /Catalog /Pages 2 0 R >>', b'<< /Type /Pages /Kids [3 0 R] /Count 1 >>',
               b'<< /Type /Page /Parent 2 0 R /MediaBox [0 0 300 200] /Resources << /Font << /F1 4 0 R >> >> /Contents 5 0 R >>',
               b'<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>',
               b'<< /Length ' + str(len(stream)).encode() + b' >>\nstream\n' + stream + b'endstream']
    offsets = [0]
    for i, obj in enumerate(objects, 1):
        offsets.append(len(result))
        result += f'{i} 0 obj\n'.encode() + obj + b'\nendobj\n'
    xref = len(result)
    result += b'xref\n0 6\n0000000000 65535 f \n'
    result += b''.join(f'{n:010d} 00000 n \n'.encode() for n in offsets[1:])
    result += f'trailer\n<< /Size 6 /Root 1 0 R >>\nstartxref\n{xref}\n%%EOF\n'.encode()
    return bytes(result)


def independent_decode(archive):
    assert archive[:4] == b'HUF1'
    size, bits = struct.unpack_from('<QQ', archive, 4)
    frequencies = struct.unpack_from('<256Q', archive, 20)
    crc, header_crc = struct.unpack_from('<II', archive, 2068)
    assert zlib.crc32(archive[:2072]) == header_crc
    assert sum(frequencies) == size and len(archive) == 2076 + (bits + 7) // 8
    heap = [(count, symbol, symbol) for symbol, count in enumerate(frequencies) if count]
    heapq.heapify(heap)
    while len(heap) > 1:
        a, b = heapq.heappop(heap), heapq.heappop(heap)
        heapq.heappush(heap, (a[0] + b[0], min(a[1], b[1]), (a[2], b[2])))
    if not heap:
        assert bits == 0 and crc == 0
        return b''
    root = heap[0][2]
    cursor = 0
    def bit():
        nonlocal cursor
        assert cursor < bits
        value = (archive[2076 + cursor // 8] >> (7 - cursor % 8)) & 1
        cursor += 1
        return value
    result = bytearray()
    for _ in range(size):
        node = root
        if isinstance(node, int):
            assert bit() == 0
        while not isinstance(node, int):
            node = node[bit()]
        result.append(node)
    assert cursor == bits and zlib.crc32(result) == crc
    if bits % 8:
        assert archive[-1] & ((1 << (8 - bits % 8)) - 1) == 0
    return bytes(result)


def main():
    sys.stdout.reconfigure(encoding='utf-8')
    cli = Path(sys.argv[1]).resolve()
    rng = random.Random(741)
    corpus = {'empty': b'', 'one': b'\xff', 'golden': b'ABBA',
              'notes-λ.txt': ('Huffman coding\n' * 2000).encode(),
              'image.png': png(), 'document.pdf': pdf(), 'allbytes.bin': bytes(range(256)) * 8,
              'random.bin': rng.randbytes(200000)}
    with tempfile.TemporaryDirectory(prefix='BitFold-corpus-') as folder:
        for name, data in corpus.items():
            source = Path(folder) / name
            archive = source.with_name(name + '.huf')
            restored = source.with_name(name + '.restored')
            source.write_bytes(data)
            for mode, a, b in [('compress', source, archive), ('decompress', archive, restored)]:
                result = subprocess.run([str(cli), mode, str(a), str(b)], capture_output=True, timeout=60)
                assert result.returncode == 0, result.stderr
            assert restored.read_bytes() == data
            assert independent_decode(archive.read_bytes()) == data
            if name == 'golden':
                assert archive.read_bytes() == golden()
            digest = hashlib.sha256(data).hexdigest()
            assert hashlib.sha256(restored.read_bytes()).hexdigest() == digest
            for file in (source, restored):
                if not data:
                    # Windows certutil on this host rejects zero-length files (ERROR_FILE_INVALID).
                    assert digest == 'e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855'
                    continue
                check = subprocess.run(['certutil', '-hashfile', str(file), 'SHA256'], capture_output=True, timeout=30)
                assert check.returncode == 0 and digest.encode() in check.stdout.lower(), (check.stdout, check.stderr)
            print(f'PASS {name}: {len(data)} -> {archive.stat().st_size} bytes; SHA256 {digest}')
    print('8 corpus files passed byte equality, independent decoding and SHA256; certutil checked the 7 nonempty files.')


if __name__ == '__main__':
    main()
