#!/usr/bin/env python3
"""Synthetic capture tests for trace_query.py."""

import gzip
import io
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
import zlib

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))

import trace_query as tq
from trace_frames_test import uint, text, chunk, number, ptr as pointer, values as array, blob


def locked_rect(pitch, address):
    signature = b'\x0c' + uint(address) + text(b'D3DLOCKED_RECT')
    signature += uint(2) + text(b'Pitch') + text(b'pBits')
    return signature + number(pitch) + pointer(address)


def rect(left, top, right, bottom):
    signature = b'\x0c\x02' + text(b'RECT')
    signature += uint(4) + b''.join(text(field) for field in (b'left', b'top', b'right', b'bottom'))
    return signature + b''.join(number(value) for value in (left, top, right, bottom))


def capture(version=5, broken=False, copies=False, ui=False, missing=False):
    calls = []

    def call(name, args=(), output=(), interface='IDirect3DDevice9', result=0, this_value=99):
        index = len(calls)
        names = ['this'] + [key for key, _ in (*args, *output)]
        signature = uint(index) + text((interface + '::' + name).encode())
        signature += uint(len(names)) + b''.join(text(key.encode()) for key in names)
        enter = b'\x00\x01' + signature + b'\x01\x00' + pointer(this_value)
        enter += b''.join(b'\x01' + uint(i) + value for i, (_, value) in enumerate(args, 1))
        leave = b'\x01' + uint(index)
        leave += b''.join(b'\x01' + uint(i) + value
                          for i, (_, value) in enumerate(output, len(args) + 1))
        calls.append(enter + b'\x00' + leave + b'\x02' + number(result) + b'\x00')

    def texture(handle, fmt, data, pitch=None):
        call('CreateTexture', [('Width', number(4)), ('Height', number(4)),
             ('Levels', number(1)), ('Usage', number(0)), ('Format', number(fmt)),
             ('Pool', number(1)), ('pSharedHandle', pointer(0))],
             [('ppTexture', array(pointer(handle)))])
        if pitch is None:
            pitch = len(data) if fmt in (tq.DXT1, tq.DXT3, tq.DXT5) else len(data) // 4
        call('LockRect', [('Level', number(0)), ('pRect', b'\x00'), ('Flags', number(0))],
             [('pLockedRect', array(locked_rect(pitch, 1000 + handle)))],   # real captures: pointer = one-element array
             interface='IDirect3DTexture9', this_value=handle)
        call('memcpy', [('dest', pointer(1000 + handle)), ('src', blob(data)),
                        ('n', number(len(data)))], interface='')
        call('UnlockRect', [('Level', number(0))], interface='IDirect3DTexture9', this_value=handle)

    if ui:
        def state(key, value):
            call('SetRenderState', [('State', number(key)), ('Value', number(value))])

        def bind(value):
            call('SetTexture', [('Stage', number(0)), ('pTexture', pointer(value))])

        def quad(points, color, primitive=6, count=2, stride=32):
            corners = ((0, 0), (1, 0), (1, 1), (0, 1))
            data = b''.join(struct.pack('<3fI2f8s', x, y, 0, color, u, v, b'ignored!')
                            for (x, y), (u, v) in zip(points, corners))
            call('DrawPrimitiveUP', [('PrimitiveType', number(primitive)),
                 ('PrimitiveCount', number(count)), ('pVertexStreamZeroData', blob(data)),
                 ('VertexStreamZeroStride', number(stride))])

        full = ((-1, 1), (1, 1), (1, -1), (-1, -1))
        right = ((0, 1), (1, 1), (1, -1), (0, -1))
        diamond = ((0, 1), (1, 0), (0, -1), (-1, 0))
        texture(101, 21, bytes((14, 30, 100, 128)) * 16)
        texture(102, 21, bytes((25, 80, 50, 255)) * 16)
        bind(101)
        state(19, 5)
        state(20, 6)
        quad(full, 0xffffffff)
        call('Present')
        quad(full, 0xffffff00)
        quad(full, 0xffffffff, primitive=5)
        quad(full, 0xffffffff, count=1)
        quad(full, 0xffffffff, stride=24)
        bind(102)
        state(20, 2)
        quad(right, 0x8000ffff)
        bind(101)
        state(19, 7)
        quad(diamond, 0x80ff00ff)
        if missing:
            bind(999)
            quad(full, 0xffffffff)
        call('Present')
        quad(full, 0xffffffff)
        call('Present')
        header = b'\x06\x06\x00' if version == 6 else b'\x05'
        return b'at' + chunk(header + b''.join(calls))

    dxt1 = struct.pack('<HHI', 0xf800, 0x07e0, 4)
    dxt5 = b'\xff\x00\x08\x00\x00\x00\x00\x00' + struct.pack('<HHI', 0xf800, 0xf800, 0)
    row = bytes.fromhex('11223344') * 4
    rgba = (row + b'\x00' * 64) * 4
    texture(101, tq.DXT1, dxt1)
    texture(102, tq.DXT5, dxt5)
    texture(103, 21, rgba, pitch=80)
    call('SetTexture', [('Stage', number(0)), ('pTexture', pointer(101))])
    call('SetTexture', [('Stage', number(2)), ('pTexture', pointer(102))])
    call('SetTexture', [('Stage', number(5)), ('pTexture', pointer(103))])
    call('SetRenderState', [('State', number(27)), ('Value', number(1))])
    call('SetRenderState', [('State', number(19)), ('Value', number(5))])
    call('SetRenderState', [('State', number(20)), ('Value', number(6))])
    call('DrawPrimitive', [('PrimitiveType', number(4)), ('PrimitiveCount', number(2))])
    call('Present')
    if copies:
        texture(201, 21, rgba, pitch=80)
        call('CreateTexture', [('Width', number(4)), ('Height', number(4)),
             ('Levels', number(1)), ('Usage', number(0)), ('Format', number(21)),
             ('Pool', number(0)), ('pSharedHandle', pointer(0))],
             [('ppTexture', array(pointer(202)))])
        call('UpdateTexture', [('pSourceTexture', pointer(201)), ('pDestinationTexture', pointer(202))])
        call('CreateOffscreenPlainSurface', [('Width', number(4)), ('Height', number(4)),
             ('Format', number(21)), ('Pool', number(1)), ('pSharedHandle', pointer(0))],
             [('ppSurface', array(pointer(301)))])
        call('LockRect', [('pRect', b'\x00'), ('Flags', number(0))],
             [('pLockedRect', array(locked_rect(80, 1301)))], interface='IDirect3DSurface9', this_value=301)
        call('memcpy', [('dest', pointer(1301)), ('src', blob(rgba)), ('n', number(len(rgba)))], interface='')
        call('UnlockRect', interface='IDirect3DSurface9', this_value=301)
        call('CreateTexture', [('Width', number(4)), ('Height', number(4)),
             ('Levels', number(1)), ('Usage', number(0)), ('Format', number(21)),
             ('Pool', number(0)), ('pSharedHandle', pointer(0))],
             [('ppTexture', array(pointer(203)))])
        call('GetSurfaceLevel', [('Level', number(0))], [('ppSurfaceLevel', array(pointer(302)))],
             interface='IDirect3DTexture9', this_value=203)
        call('UpdateSurface', [('pSourceSurface', pointer(301)), ('pSourceRect', b'\x00'),
             ('pDestinationSurface', pointer(302)), ('pDestPoint', b'\x00')])
        call('SetTexture', [('Stage', number(0)), ('pTexture', pointer(202))])
        call('SetTexture', [('Stage', number(2)), ('pTexture', pointer(203))])
        call('DrawPrimitive', [('PrimitiveType', number(4)), ('PrimitiveCount', number(2))])
        call('Present')
    call('SetTexture', [('Stage', number(2)), ('pTexture', pointer(0))])
    call('SetRenderState', [('State', number(27)), ('Value', number(0))])
    call('DrawPrimitive', [('PrimitiveType', number(4)), ('PrimitiveCount', number(2))])
    call('Present')

    data = (uint(version) + (uint(version) + b'\x00' if version == 6 else b'')) + b''.join(calls)
    result = b'at' + chunk(data)
    return result[:-5] if broken else result


def draw(frame, call, textures, alpha, first=1):
    return {'type': 'draw', 'call': call, 'vs': 'v', 'ps': 'p',
            'tex': {str(i): h for i, h in enumerate(textures)},
            'rs': {'D3DRS_ALPHABLENDENABLE': alpha, 'D3DRS_ZENABLE': first},
            'fn': 'DrawPrimitive', 'prim': 4, 'count': 2}


class QueryTests(unittest.TestCase):
    def run_command(self, *args):
        stdout, stderr = io.StringIO(), io.StringIO()
        old = sys.stdout, sys.stderr
        try:
            sys.stdout, sys.stderr = stdout, stderr
            code = tq.main(list(args))
        finally:
            sys.stdout, sys.stderr = old
        return code, stdout.getvalue(), stderr.getvalue()

    def test_decode_exact_pixels(self):
        self.assertEqual(tq.decode_texture(tq.DXT1, 4, 4, struct.pack('<HHI', 0xf800, 0x07e0, 4))[:8],
                         bytes((255, 0, 0, 255, 0, 255, 0, 255)))
        block = b'\xff\x00\x08\x00\x00\x00\x00\x00' + struct.pack('<HHI', 0xf800, 0xf800, 0)
        pixels = tq.decode_texture(tq.DXT5, 4, 4, block)
        self.assertEqual(pixels[:8], bytes((255, 0, 0, 255, 255, 0, 0, 0)))
        block = bytes.fromhex('10 32 54 76 98 ba dc fe') + struct.pack('<HHI', 0xf800, 0xf800, 0)
        pixels = tq.decode_texture(tq.DXT3, 4, 4, block)
        self.assertEqual(pixels[:8], bytes((255, 0, 0, 0, 255, 0, 0, 17)))
        self.assertEqual(pixels[-4:], bytes((255, 0, 0, 255)))
        self.assertEqual(tq.decode_texture(21, 1, 1, bytes.fromhex('11223344')),
                         bytes((0x33, 0x22, 0x11, 0x44)))
        self.assertEqual(tq.decode_texture(22, 1, 1, b'\x00\x80\x00\x00'), b'\x00\x80\x00\xff')
        self.assertEqual(tq.decode_texture(25, 1, 1, struct.pack('<H', 0xffff)), b'\xff\xff\xff\xff')
        self.assertEqual(tq.decode_texture(23, 1, 1, struct.pack('<H', 0xf800)), b'\xff\x00\x00\xff')
        self.assertEqual(tq.decode_texture(26, 1, 1, struct.pack('<H', 0x1234)), b'\x22\x33\x44\x11')
        self.assertEqual(tq.decode_texture(28, 1, 1, b'\x7f'), b'\x00\x00\x00\x7f')
        self.assertEqual(tq.decode_texture(50, 1, 1, b'\x7f'), b'\x7f\x7f\x7f\xff')

    def test_textures_and_copies(self):
        for version in (5, 6):
            with self.subTest(version=version), tempfile.TemporaryDirectory() as temp:
                trace = Path(temp, 'capture.trace')
                trace.write_bytes(capture(version))
                code, _, errors = self.run_command('textures', str(trace), '--out', str(Path(temp, 'out')))
                self.assertEqual((code, errors), (0, ''))
                lines = Path(temp, 'out/index.tsv').read_text().splitlines()
                self.assertEqual(lines[0].split('\t'), ['handle', 'width', 'height', 'format',
                                 'pool', 'levels', 'first_call', 'draws', 'png', 'status'])
                rows = {int(row.split('\t')[0]): row.split('\t') for row in lines[1:]}
                self.assertEqual(set(rows), {101, 102, 103})
                self.assertEqual(rows[101][6:8], ['18', '2'])
                self.assertEqual(rows[103][6:8], ['18', '2'])
                self.assertEqual({row[9] for row in rows.values()}, {'ok'})

                def first_row(handle):
                    png = Path(temp, f'out/tex_{handle}.png').read_bytes()
                    idat_size = struct.unpack('>I', png[33:37])[0]
                    return zlib.decompress(png[41:41 + idat_size])[1:17]

                red, green = bytes((255, 0, 0, 255)), bytes((0, 255, 0, 255))
                self.assertEqual(first_row(101), red + green + red + red)
                self.assertEqual(first_row(102), red + bytes((255, 0, 0, 0)) + red + red)
                self.assertEqual(first_row(103), bytes.fromhex('33221144') * 4)

    def test_update_copies(self):
        with tempfile.TemporaryDirectory() as temp:
            trace = Path(temp, 'capture.trace')
            trace.write_bytes(capture(copies=True))
            code, _, errors = self.run_command('textures', str(trace), '--out', str(Path(temp, 'out')))
            self.assertEqual((code, errors), (0, ''))
            lines = Path(temp, 'out/index.tsv').read_text().splitlines()
            rows = {int(row.split('\t')[0]): row.split('\t') for row in lines[1:]}
            self.assertEqual((rows[202][7], rows[203][7]), ('2', '1'))
            self.assertEqual({rows[202][9], rows[203][9]}, {'ok'})
            code, _, errors = self.run_command('textures', str(trace), '--out', str(Path(temp, 'one')),
                                               '--from', '1', '--to', '1')
            self.assertEqual((code, errors), (0, ''))
            lines = Path(temp, 'one/index.tsv').read_text().splitlines()
            selected = {int(row.split('\t')[0]): row.split('\t') for row in lines[1:]}
            self.assertEqual(set(selected), {103, 202, 203})
            self.assertEqual({row[7] for row in selected.values()}, {'1'})
            for handle in (202, 203):
                png = Path(temp, f'out/tex_{handle}.png').read_bytes()
                header = struct.unpack('>IIBBBBB', png[16:29])
                self.assertEqual(header, (4, 4, 8, 6, 0, 0, 0))
                idat_size = struct.unpack('>I', png[33:37])[0]
                raw = zlib.decompress(png[41:41 + idat_size])
                self.assertEqual(raw[:17], b'\x00' + bytes.fromhex('33221144') * 4)

    def test_materials_and_diff(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            for frame, rows in enumerate(([draw(0, 20, [7, 3], 1), draw(0, 21, [3, 7], 1),
                                            draw(0, 22, [8], 0)],
                                           [draw(1, 30, [8], 0), draw(1, 31, [9], 1)])):
                with gzip.open(root / f'frame_{frame:05d}.jsonl.gz', 'wt') as out:
                    for row in rows:
                        out.write(json.dumps(row) + '\n')
            code, output, _ = self.run_command('materials', temp, '--from', '0', '--to', '1')
            self.assertEqual(code, 0)
            lines = output.splitlines()
            self.assertEqual(len(lines), 4)
            grouped = next(line for line in lines if '\t3,7\t' in line)
            self.assertTrue(grouped.endswith('\t2\t20'))
            code, output, _ = self.run_command('diff', temp, '--a', '0:0', '--b', '1:1')
            self.assertEqual(code, 0)
            self.assertIn('only_b', output)
            self.assertIn('only_a', output)
            self.assertIn('\t31', output)

    def test_ui_tsv_and_blend_pixels(self):
        for version in (5, 6):
            with self.subTest(version=version), tempfile.TemporaryDirectory() as temp:
                trace, tsv, png = (Path(temp, name) for name in ('capture.trace', 'ui.tsv', 'ui.png'))
                trace.write_bytes(capture(version, ui=True))
                code, stdout, errors = self.run_command('ui', str(trace), '--frame', '1',
                    '--width', '4', '--height', '4', '--out', str(tsv), '--png', str(png))
                self.assertEqual((code, stdout, errors), (0, '', ''))
                self.assertEqual(tsv.read_text().splitlines(), [
                    'call\tx\ty\tw\th\trotated\tcolor\tsame_color\ttexture\ttexture_size\tu0\tv0\tu1\tv1\tSRCBLEND\tDESTBLEND',
                    '13\t0\t0\t4\t4\t0\tFFFFFF00\t1\t101\t4x4\t0\t0\t1\t1\t5\t6',
                    '19\t2\t0\t2\t4\t0\t8000FFFF\t1\t102\t4x4\t0\t0\t1\t1\t5\t2',
                    '22\t0\t0\t4\t4\t1\t80FF00FF\t1\t101\t4x4\t0\t0\t1\t1\t7\t2',
                ])
                data = png.read_bytes()
                idat_size = struct.unpack_from('>I', data, 33)[0]
                pixels = zlib.decompress(data[41:41 + idat_size])

                def pixel(x, y):
                    offset = y * 17 + 1 + x * 4
                    return tuple(pixels[offset:offset + 4])

                self.assertEqual(pixel(0, 0), (100, 30, 0, 64))    # SRCALPHA / INVSRCALPHA
                self.assertEqual(pixel(3, 3), (100, 110, 25, 128)) # SRCALPHA / ONE over the first quad
                self.assertEqual(pixel(1, 1), (150, 30, 7, 80))   # DESTALPHA / ONE over the first quad
                self.assertEqual(pixel(2, 2), (200, 110, 39, 160)) # all three blends, in draw order

    def test_ui_keeps_unknown_texture_in_tsv(self):
        with tempfile.TemporaryDirectory() as temp:
            trace, png = (Path(temp, name) for name in ('capture.trace', 'ui.png'))
            trace.write_bytes(capture(ui=True, missing=True))
            args = ('ui', str(trace), '--frame', '1', '--width', '4', '--height', '4')
            code, tsv, errors = self.run_command(*args)
            self.assertEqual((code, errors), (0, ''))
            self.assertEqual(tsv.splitlines()[-1].split('\t')[8:10], ['999', ''])
            code, preview_tsv, errors = self.run_command(*args, '--png', str(png))
            self.assertEqual((code, preview_tsv), (0, tsv))
            self.assertIn('texture 999', errors)
            self.assertIn('contents unknown', errors)
            trace.write_bytes(capture(ui=True))
            expected = png.with_name('known.png')
            self.assertEqual(self.run_command(*args, '--png', str(expected))[0], 0)
            self.assertEqual(png.read_bytes(), expected.read_bytes())

    def test_unknown_format_and_truncation(self):
        with tempfile.TemporaryDirectory() as temp:
            trace = Path(temp, 'capture.trace')
            trace.write_bytes(capture(broken=True))
            code, _, errors = self.run_command('textures', str(trace), '--out', str(Path(temp, 'out')))
            self.assertEqual(code, 0)
            self.assertIn('warning:', errors)
            self.assertTrue(Path(temp, 'out/index.tsv').exists())


if __name__ == '__main__':
    unittest.main()
