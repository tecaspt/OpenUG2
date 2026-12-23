#!/usr/bin/env python3
"""Write engine_records.bin from your own unprotected retail 1.2 executable.
Usage: engine_records_extract.py speed2.exe engine_records.bin
Copies the engine (0x7f0de0) and decel (0x7f1aa8) tables that src/audio.c reads when the installed speed2.exe
keeps them protected on disk. Place the result in the game data folder. Do not share it."""
import struct
import sys

ENG, DEC = (0x7f0de0, 43 * 0x4c), (0x7f1aa8, 37 * 0x34)


def offset(data, va):
    pe = struct.unpack_from('<I', data, 0x3c)[0]
    count, opt = struct.unpack_from('<H', data, pe + 6)[0], struct.unpack_from('<H', data, pe + 20)[0]
    base = struct.unpack_from('<I', data, pe + 24 + 28)[0]
    for i in range(count):
        size, rva, raw, off = struct.unpack_from('<4I', data, pe + 24 + opt + 40 * i + 8)
        if rva <= va - base < rva + raw:
            return off + va - base - rva
    raise SystemExit('address not in file')


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    data = open(sys.argv[1], 'rb').read()
    out = b''.join(data[offset(data, va):offset(data, va) + size] for va, size in (ENG, DEC))
    name = offset(data, struct.unpack_from('<I', out, 4)[0]) if struct.unpack_from('<I', out, 4)[0] >> 20 == 7 else 0
    if not name or data[name:name + 7] != b'CAR_00_':
        raise SystemExit('this executable keeps the tables protected on disk')
    open(sys.argv[2], 'wb').write(out)
    print('wrote', len(out), 'bytes')


main()
