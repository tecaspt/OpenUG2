#!/usr/bin/env python3
"""Write shop_views.bin from your own unprotected retail 1.2 executable.
Usage: shop_views_extract.py speed2.exe shop_views.bin
Copies the shop part views (0x7f4608-0x7f60e7) that src/shop_view.h reads when the installed speed2.exe
keeps them protected on disk. Place the result in the game data folder. Do not share it."""
import struct
import sys

START, SIZE, ROW, ROWS = 0x7f4608, 0x1ae0, 60, 98


def offset(data, va):
    pe = struct.unpack_from('<I', data, 0x3c)[0]
    count, opt = struct.unpack_from('<H', data, pe + 6)[0], struct.unpack_from('<H', data, pe + 20)[0]
    base = struct.unpack_from('<I', data, pe + 24 + 28)[0]
    for i in range(count):
        _, rva, raw, off = struct.unpack_from('<4I', data, pe + 24 + opt + 40 * i + 8)
        if rva <= va - base < rva + raw:
            return off + va - base - rva
    raise SystemExit('address not in file')


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    data = open(sys.argv[1], 'rb').read()
    start = offset(data, START)
    out = data[start:start + SIZE]
    if len(out) != SIZE or any(struct.unpack_from('<I', out, i * ROW)[0] > 1 for i in range(ROWS)):
        raise SystemExit('this executable keeps the views protected on disk')
    open(sys.argv[2], 'wb').write(out)
    print('wrote', len(out), 'bytes')


main()
