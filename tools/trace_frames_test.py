import gzip
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest


SCRIPT = Path(__file__).with_name('trace_frames.py')


def uint(n):
    data = bytearray()
    while n >= 128:
        data.append(128 | (n & 127))
        n >>= 7
    return bytes(data) + bytes([n])


def text(data):
    return uint(len(data)) + data


def chunk(data):
    n = len(data) - 1
    if n < 60:
        tag = bytes([n * 4])
    else:
        width = (n.bit_length() + 7) // 8
        tag = bytes([(59 + width) * 4]) + n.to_bytes(width, 'little')
    block = uint(len(data)) + tag + data
    return len(block).to_bytes(4, 'little') + block


def number(n):
    return b'\x04' + uint(n)


def ptr(n):
    return b'\x0d' + uint(n) if n else b'\x00'


def blob(data):
    return b'\x08' + text(data)


def values(*args):
    return b'\x0b' + uint(len(args)) + b''.join(args)


def floats(*args):
    return values(*(b'\x05' + struct.pack('<f', n) for n in args))


def fixture(version, broken=False):
    def call(name, args=(), output=(), result=number(0)):
        index = len(calls)
        names = ['this'] + [key for key, _ in (*args, *output)]
        signature = uint(index) + text(('IDirect3DDevice9::' + name).encode())
        signature += uint(len(names)) + b''.join(text(n.encode()) for n in names)
        enter = b'\x00\x01' + signature + b'\x01\x00' + ptr(99)
        enter += b''.join(b'\x01' + uint(i) + value for i, (_, value) in enumerate(args, 1))
        leave = b'\x01' + uint(index)
        leave += b''.join(b'\x01' + uint(i) + value
                          for i, (_, value) in enumerate(output, len(args) + 1))
        calls.append(enter + b'\x00' + leave + b'\x02' + result + b'\x00')

    calls = []
    call('CreateVertexShader', [('pFunction', b'\x0e\x07' + text(b'shader') + blob(b'abc'))],
         [('ppShader', values(ptr(11)))])
    call('CreatePixelShader', [('pFunction', blob(b'123456789'))], [('ppShader', values(ptr(12)))])
    call('SetVertexShader', [('pShader', ptr(11))])
    call('SetPixelShader', [('pShader', ptr(12))])
    call('SetTexture', [('Stage', number(1)), ('pTexture', ptr(42))])
    enum = b'\x09\x01\x01' + text(b'D3DRS_ZENABLE') + number(7) + number(7)
    call('SetRenderState', [('State', enum), ('Value', number(1))])
    call('SetTextureStageState', [('Stage', number(1)), ('Type', number(1)), ('Value', number(4))])
    call('SetSamplerState', [('Sampler', number(1)), ('Type', number(2)), ('Value', number(3))])
    call('SetVertexShaderConstantF', [('StartRegister', number(2)),
         ('pConstantData', floats(1.23456789, 2, 3, 4, 5, 6, 7, 8)), ('Vector4fCount', number(2))])
    call('SetPixelShaderConstantF', [('StartRegister', number(0)),
         ('pConstantData', blob(struct.pack('<4f', 8, 7, 6, 5))), ('Vector4fCount', number(1))])
    call('SetRenderTarget', [('RenderTargetIndex', number(0)), ('pRenderTarget', ptr(123))])
    call('Clear', [('Flags', number(3)), ('Color', number(0xffffffff)),
                   ('Z', b'\x05' + struct.pack('<f', 0.5)), ('Stencil', number(4))])
    call('DrawPrimitive', [('PrimitiveType', number(4)), ('PrimitiveCount', number(5))])
    call('SetVertexShaderConstantF', [('StartRegister', number(2)),
         ('pConstantData', floats(9, 2, 3, 4)), ('Vector4fCount', number(1))])
    call('DrawIndexedPrimitive', [('PrimitiveType', number(5)), ('primCount', number(6))])
    call('Present')
    call('DrawPrimitiveUP', [('PrimitiveType', number(6)), ('PrimitiveCount', number(7)),
                             ('pVertexStreamZeroData', blob(b'\x00' * 400))])
    call('DrawIndexedPrimitiveUP', [('PrimitiveType', number(4)), ('PrimitiveCount', number(8))])
    call('Present')
    header = b'\x06\x05' + text(b'api') + text(b'd3d9') + b'\x00' if version == 6 else b'\x05'
    data = header + b''.join(calls)
    packed = b'at' + b''.join(chunk(data[i:i + 63]) for i in range(0, len(data), 63))
    return packed + chunk(b'\x00\x01\x0c')[:-1] if broken else packed


class TraceFramesTest(unittest.TestCase):
    def invoke(self, *options, version=6, broken=False):
        with tempfile.TemporaryDirectory() as directory:
            src = Path(directory) / 'sample.trace'
            src.write_bytes(fixture(version, broken))
            dst = Path(directory) / 'draws'
            args = [sys.executable, str(SCRIPT), str(src)] + [str(x).replace('OUT', str(dst)) for x in options]
            result = subprocess.run(args, text=True, capture_output=True, check=True)
            frames = {}
            if dst.exists():
                for path in dst.iterdir():
                    self.assertRegex(path.name, r'^frame_\d{5}\.jsonl\.gz$')
                    with gzip.open(path, 'rt') as file:
                        frames[int(path.name[6:11])] = [json.loads(line) for line in file]
            return result, frames

    def test_index(self):
        for version in (5, 6):
            with self.subTest(version=version):
                result, _ = self.invoke('--calls', 'Draw', version=version)
                self.assertEqual(result.stdout, '0\t0\t15\t16\t1\t1\t1\t0\t0\t0\t12,14\n'
                                 '1\t16\t18\t3\t0\t0\t0\t0\t1\t1\t16,17\n')

    def test_draws(self):
        for version in (5, 6):
            with self.subTest(version=version):
                _, frames = self.invoke('--draws', 'OUT', version=version)
                state, rt, clear, first, second = frames[0]
                self.assertEqual((state['type'], state['frame'], state['tex']), ('state', 0, {}))
                self.assertEqual(rt, {'type': 'rt', 'call': 10, 'rt': 123})
                self.assertEqual(clear, {'type': 'clear', 'call': 11, 'flags': 3,
                                         'color': 0xffffffff, 'z': 0.5, 'stencil': 4})
                self.assertEqual((first['vs'], first['ps']), ('352441c2', 'cbf43926'))
                self.assertEqual(first['tex'], {'1': 42})
                self.assertEqual(first['rs'], {'D3DRS_ZENABLE': 1})
                self.assertEqual(first['tss'], {'1': {'D3DTSS_COLOROP': 4}})
                self.assertEqual(first['samp'], {'1': {'D3DSAMP_ADDRESSV': 3}})
                self.assertEqual(first['dvsc'], {'2': [1.23457, 2, 3, 4], '3': [5, 6, 7, 8]})
                self.assertEqual(first['dpsc'], {'0': [8, 7, 6, 5]})
                self.assertEqual(second['dvsc'], {'2': [9, 2, 3, 4]})
                self.assertEqual(second['dpsc'], {})
                carry, third, fourth = frames[1]
                self.assertEqual((carry['frame'], carry['rt'], carry['tex']), (1, 123, {'1': 42}))
                self.assertEqual(carry['vsc'], third['dvsc'])
                self.assertEqual(carry['psc'], third['dpsc'])
                self.assertEqual(fourth['dvsc'], {})
                self.assertEqual([(d['fn'], d['prim'], d['count']) for d in (first, second, third, fourth)],
                                 [('DrawPrimitive', 4, 5), ('DrawIndexedPrimitive', 5, 6),
                                  ('DrawPrimitiveUP', 6, 7), ('DrawIndexedPrimitiveUP', 4, 8)])

    def test_selected_frame(self):
        _, baseline = self.invoke('--draws', 'OUT')
        _, selected = self.invoke('--draws', 'OUT', '--from', 1, '--to', 1)
        self.assertEqual(selected, {1: baseline[1]})

    def test_truncated_chunk(self):
        result, frames = self.invoke('--draws', 'OUT', broken=True)
        self.assertEqual(set(frames), {0, 1})
        self.assertIn('warning:', result.stderr)

    def test_dump_call(self):
        result, _ = self.invoke('--dump-call', 0)
        entry = json.loads(result.stdout)
        self.assertEqual(entry['call'], 0)
        self.assertEqual(entry['args']['ppShader'], [11])
        self.assertEqual(entry['args']['pFunction'], {'human': 'shader', 'machine': {'blob': 'YWJj'}})


if __name__ == '__main__':
    unittest.main()
