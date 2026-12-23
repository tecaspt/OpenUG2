import io
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib

from trace_frames_test import blob, chunk, number, ptr, text, uint, values

import d3d9_shader as shader


def words(*tokens):
    return struct.pack(f'<{len(tokens)}I', *tokens)


def f32(value):
    return struct.unpack('<I', struct.pack('<f', value))[0]


def reg(kind, index):
    return 0x80000000 | ((kind & 7) << 28) | ((kind & 24) << 8) | index


def dst(kind, index, mask=15, mods=0):
    return reg(kind, index) | mask << 16 | mods << 20


def src(kind, index, swizzle=0xe4, mod=0, relative=False):
    return reg(kind, index) | swizzle << 16 | mod << 24 | relative << 13


def op(code, *args, controls=0, predicate=False):
    return [code | len(args) << 24 | controls << 16 | predicate << 28, *args]


def comment(data):
    data += b'\0' * (-len(data) % 4)
    return [0xfffe | (len(data) // 4) << 16, *struct.unpack(f'<{len(data)//4}I', data)]


class ShaderTests(unittest.TestCase):
    def test_legacy_profiles(self):
        vs = words(0xfffe0101, 1, dst(4, 0), src(2, 4, relative=True), 0xffff)
        self.assertEqual(shader.disassemble(shader.parse(vs)),
                         'vs_1_1\nmov oPos, c[a0.x + 4]\n')
        for minor in (1, 2, 3):
            with self.subTest(minor=minor):
                ps = words(0xffff0100 + minor, 64, dst(3, 0), 66, dst(3, 1),
                           1, dst(0, 0), src(3, 1), 0xffff)
                self.assertEqual(shader.disassemble(shader.parse(ps)),
                                 f'ps_1_{minor}\ntexcoord t0\ntex t1\nmov r0, t1\n')
        ps14 = words(0xffff0104, 64, dst(0, 0), src(3, 1), 0xfffd,
                     66, dst(0, 1), src(0, 0, mod=9), 0xffff)
        self.assertEqual(shader.disassemble(shader.parse(ps14)),
                         'ps_1_4\ntexcrd r0, t1\nphase\ntexld r1, r0_dz\n')

    def test_ctab_declarations_modifiers_predicate_and_relative(self):
        header = words(28, 0, 0xffff0300, 2, 28, 0, 0)
        info = struct.pack('<I4H2I', 68, 2, 4, 2, 0, 0, 0)
        info += struct.pack('<I4H2I', 74, 3, 1, 1, 0, 0, 0)
        data = words(0xffff0300, *comment(b'CTAB' + header + info + b'Tints\0Atlas\0'),
                     *op(31, 5, dst(1, 0, mods=4)), *op(31, 2 << 27, dst(10, 1)),
                     *op(81, dst(2, 4), *map(f32, (1.5, -2, 3, 4))),
                     *op(48, dst(7, 0), 0xffffffff, 2, 3, 4), *op(47, dst(14, 0), 1),
                     *op(94, dst(19, 0), src(1, 0, 0), src(2, 4, 0), controls=1),
                     *op(1, dst(0, 1, 3, 3), src(19, 0, mod=13),
                         src(2, 5, 0x1b, 12), predicate=True),
                     *op(1, dst(0, 2), src(1, 3, relative=True), src(15, 0, 0)),
                     *op(66, dst(0, 3), src(0, 2), src(10, 1), controls=1),
                     *op(41, src(0, 1, 0), src(2, 4, 0), controls=2),
                     *op(42), *op(43), 0xffff)
        self.assertEqual(shader.disassemble(shader.parse(data)),
                         'ps_3_0\n// CTAB: name\tregister_set\tindex\tcount\n'
                         '// Tints\tFLOAT4\t4\t2\n// Atlas\tSAMPLER\t1\t1\n'
                         'dcl_texcoord_centroid v0\ndcl_2d s1 // Atlas\n'
                         'def c4, 1.5, -2, 3, 4 // Tints\ndefi i0, -1, 2, 3, 4\ndefb b0, true\n'
                         'setp_gt p0, v0.x, c4.x // Tints\n'
                         '(!p0) mov_sat_pp r1.xy, -c5_abs.wzyx // Tints\n'
                         'mov r2, v[aL + 3]\ntexldp r3, r2, s1 // Atlas\n'
                         'if_eq r1.x, c4.x // Tints\nelse\nendif\n')

    def test_decl_and_texture_variants(self):
        data = words(0xffff0200, *op(31, 0x80000000, dst(3, 0, 3)),
                     *op(31, 0x80000000 | 3 << 27, dst(10, 0)),
                     *op(37, dst(0, 1, 3), src(3, 0, 0), src(2, 0), src(2, 1)),
                     *op(66, dst(0, 2), src(3, 0), src(10, 0), controls=2), 0xffff)
        self.assertEqual(shader.disassemble(shader.parse(data)),
                         'ps_2_0\ndcl t0.xy\ndcl_cube s0\nsincos r1.xy, t0.x, c0, c1\n'
                         'texldb r2, t0, s0\n')
        data = words(0xfffe0300, *op(37, dst(0, 0, 3), src(1, 1, 0)),
                     *op(95, dst(0, 2), src(0, 1), src(10, 0)), 0xffff)
        self.assertEqual(shader.disassemble(shader.parse(data)),
                         'vs_3_0\nsincos r0.xy, v1.x\ntexldl r2, r1, s0\n')

    def test_eval_arithmetic_and_dependent_texture(self):
        data = words(0xffff0200, *op(18, dst(0, 0, mods=1), src(2, 0), src(1, 0), src(2, 1)),
                     *op(88, dst(0, 1), src(2, 2), src(0, 0), src(2, 1)),
                     *op(8, dst(0, 2), src(0, 1), src(2, 0)),
                     *op(36, dst(0, 3), src(2, 3)),
                     *op(32, dst(0, 4), src(0, 3, 0xff), src(2, 2, 0x55)),
                     *op(66, dst(0, 5), src(0, 4), src(10, 0)),
                     *op(66, dst(0, 6), src(0, 5), src(10, 1)),
                     *op(1, dst(8, 0), src(0, 6)),
                     *op(1, dst(8, 0, 2), src(0, 4, 0)),
                     *op(1, dst(8, 1), src(0, 2)),
                     *op(1, dst(8, 2), src(0, 1)), 0xffff)
        inputs = {'v0': (2, 2, -2, .5)}
        consts = {'c0': (.5, .5, .5, .5), 'c1': (1, 0, 0, .5),
                  'c2': (-1, 2, 0, -1), 'c3': (0, 3, 4, 10)}
        textures = {'s0': (1, .5, .25, 0), 's1': (.25, .5, .75, 1)}
        self.assertEqual(shader.evaluate(shader.parse(data), consts, inputs, textures),
                         {'oC0': (.25, 4, .75, 1), 'oC1': (1,)*4, 'oC2': (1, 1, 0, .5)})

    def test_eval_relative_masks_and_definitions(self):
        data = words(0xfffe0200, *op(81, dst(2, 3), *map(f32, (2, 4, 8, 16))),
                     *op(46, dst(3, 0, 1), src(1, 0, 0)),
                     *op(1, dst(0, 0, 1), src(2, 1, relative=True), src(3, 0, 0)),
                     *op(1, dst(4, 0, 5), src(0, 0, 0)), 0xffff)
        self.assertEqual(shader.disassemble(shader.parse(data)),
                         'vs_2_0\ndef c3, 2, 4, 8, 16\nmova a0.x, v0.x\n'
                         'mov r0.x, c[a0.x + 1]\nmov oPos.xz, r0.x\n')
        self.assertEqual(shader.evaluate(shader.parse(data), {'c3': (0,)*4}, {'v0': (2,)*4}, {}),
                         {'oPos': (2, None, 2, None)})

    def test_eval_predication_is_per_component(self):
        data = words(0xffff0300, *op(94, dst(19, 0), src(1, 0), src(2, 0), controls=1),
                     *op(1, dst(8, 0), src(19, 0), src(1, 0), predicate=True),
                     *op(1, dst(8, 0), src(19, 0, mod=13), src(2, 0), predicate=True), 0xffff)
        self.assertEqual(shader.evaluate(shader.parse(data), {'c0': (0, 1, 2, 3)},
                                         {'v0': (1, 0, 3, 2)}, {}), {'oC0': (1, 1, 3, 3)})

    def test_unsupported_and_corrupt_are_errors(self):
        derivative = words(0xffff0300, *op(91, dst(0, 0), src(1, 0)), 0xffff)
        with self.assertRaisesRegex(shader.ShaderError, 'unsupported.*dsx'):
            shader.evaluate(shader.parse(derivative), {}, {'v0': (1,)*4}, {})
        with self.assertRaisesRegex(shader.ShaderError, 'truncated'):
            shader.parse(words(0xffff0200, 0x04000001, dst(0, 0)))
        with self.assertRaisesRegex(shader.ShaderError, 'END'):
            shader.parse(words(0xffff0200, *op(1, dst(0, 0), src(1, 0))))
        move = words(0xfffe0200, *op(1, dst(4, 0), src(1, 0)), 0xffff)
        with self.assertRaisesRegex(shader.ShaderError, 'undefined.*v0'):
            shader.evaluate(shader.parse(move), {}, {}, {})

    def test_cli_eval_and_dis(self):
        data = words(0xfffe0300, *op(31, 0, dst(6, 0)), *op(1, dst(6, 0), src(2, 0)), 0xffff)
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'shader.bin'
            path.write_bytes(data)
            script = [sys.executable, '-B', shader.__file__]
            result = subprocess.check_output([*script, 'dis', str(path)], text=True)
            self.assertEqual(result, 'vs_3_0\ndcl_position o0\nmov o0, c0\n')
            result = subprocess.check_output([*script, 'eval', str(path), '--const', 'c0=1,2,3,4'], text=True)
            self.assertEqual(result, 'o0 = 1, 2, 3, 4\n')

    def test_extract_trace_v5_v6_with_array_and_repr(self):
        vs = words(0xfffe0200, *op(1, dst(4, 0), src(1, 0)), 0xffff)
        ps = words(0xffff0201, *op(1, dst(8, 0), src(1, 0)), 0xffff)
        vs_crc, ps_crc = (f'{zlib.crc32(data):08x}' for data in (vs, ps))

        def call(index, name, code, handle, result=0):
            signature = text(('IDirect3DDevice9::Create' + name + 'Shader').encode())
            signature += b'\x02' + text(b'pFunction') + text(b'ppShader')
            enter = b'\x00\x00' + uint(index) + signature + b'\x01\x00' + code + b'\x00'
            leave = b'\x01' + uint(index) + b'\x01\x01' + values(ptr(handle))
            return enter + leave + b'\x02' + number(result) + b'\x00'

        calls = (call(0, 'Vertex', blob(vs), 1, 0x80004005)
                 + call(1, 'Vertex', values(b'\x0e\x07' + text(b'assembly') + blob(vs)), 12)
                 + call(2, 'Vertex', blob(vs), 99)
                 + call(3, 'Pixel', blob(ps), 15))
        with tempfile.TemporaryDirectory() as tmp:
            for header in (b'\x05', b'\x06\x06\x00'):
                with self.subTest(version=header[0]):
                    out = Path(tmp) / str(header[0])
                    shader.extract(io.BytesIO(b'at' + chunk(header + calls)), out)
                    self.assertEqual({p.name for p in out.iterdir()},
                                     {'index.tsv', f'vs_{vs_crc}.txt', f'ps_{ps_crc}.txt'})
                    self.assertEqual((out / f'vs_{vs_crc}.txt').read_text(), 'vs_2_0\nmov oPos, v0\n')
                    self.assertEqual((out / f'ps_{ps_crc}.txt').read_text(), 'ps_2_x\nmov oC0, v0\n')
                    self.assertEqual((out / 'index.tsv').read_text(),
                                     'crc32\tkind\tversion\tinstruction_count\tcreation_call\treturned_handle\tconstant_names\n'
                                     f'{vs_crc}\tvs\tvs_2_0\t1\t1\t12\t\n{ps_crc}\tps\tps_2_x\t1\t3\t15\t\n')


if __name__ == '__main__':
    unittest.main()
