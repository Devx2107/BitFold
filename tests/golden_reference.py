"""Independent format oracle: standard-library struct/zlib, no project code."""
import struct
import zlib

def golden():
    frequencies = [0] * 256
    frequencies[65] = frequencies[66] = 2
    prefix = b'HUF1' + struct.pack('<QQ', 4, 4)
    prefix += struct.pack('<256Q', *frequencies)
    prefix += struct.pack('<I', zlib.crc32(b'ABBA'))
    return prefix + struct.pack('<I', zlib.crc32(prefix)) + b'\x60'

if __name__ == '__main__':
    import sys
    from pathlib import Path
    if len(sys.argv) == 2:
        assert Path(sys.argv[1]).read_bytes() == golden(), 'Golden archive mismatch'
        print('Independent Python golden archive matches.')
    else:
        print('CRC trailer:', ', '.join(hex(b) for b in golden()[2068:2076]))
