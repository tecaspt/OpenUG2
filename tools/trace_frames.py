#!/usr/bin/env python3
"""Index frames in a Snappy-compressed Direct3D 9 .trace file.

    python3 tools/trace_frames.py capture.trace --from 0 --to 10 --calls Draw

Headerless TSV: frame_index, first_call_no, last_call_no, n_calls,
n_DrawIndexedPrimitive, n_DrawPrimitive, n_SetTexture, n_CreateTexture,
n_DrawPrimitiveUP, n_DrawIndexedPrimitiveUP.
--calls appends a column of comma-separated matching call numbers.
--draws DIR writes per-frame gzip JSONL; --dump-call C prints one call as JSON.
A match is a case-sensitive substring of the full function name.
Call numbers follow enter order. A frame ends at a Present with a complete
leave event. Frame numbers and both range bounds are zero-based and inclusive.
"""

import argparse
import base64
from array import array
from collections import deque
import gzip
from io import BytesIO, StringIO
import json
import math
from pathlib import Path
import struct
import sys
import tempfile
import zlib


# The trace writer fills blocks of at most 1 MiB before compression.
CHUNK_SIZE = 1 << 20
MAX_COMPRESSED = 32 + CHUNK_SIZE + CHUNK_SIZE // 6


class TraceError(Exception):
    pass


class Truncated(TraceError):
    pass


def read_uint(read_byte, bits=64):
    value = 0
    for shift in range(0, bits, 7):
        byte = read_byte()
        value |= (byte & 0x7f) << shift
        if byte < 0x80:
            if value < 1 << bits:
                return value
            break
    raise TraceError('integer out of range')


def decompress(block, partial=False, max_output=None):
    """Decode one raw Snappy block, optionally keeping complete prefix tags."""
    pos = 0
    decoded = bytearray()

    def take_uint(width):
        nonlocal pos
        end = pos + width
        if end > len(block):
            raise Truncated('incomplete Snappy tag')
        value = int.from_bytes(block[pos:end], 'little')
        pos = end
        return value

    try:
        size = read_uint(lambda: take_uint(1), 32)
        if max_output is not None and size > max_output:
            raise TraceError('uncompressed chunk exceeds writer block size')
        while pos < len(block):
            tag = block[pos]
            pos += 1
            kind = tag & 3
            length = (tag >> 2) + 1
            if kind == 0:
                if length > 60:
                    length = take_uint(length - 60) + 1
                if length > size - len(decoded):
                    raise TraceError('Snappy literal exceeds declared output size')
                end = pos + length
                if end > len(block):
                    if partial:
                        decoded.extend(block[pos:])
                    raise Truncated('incomplete Snappy literal')
                decoded.extend(block[pos:end])
                pos = end
                continue
            if kind == 1:
                length = 4 + ((tag >> 2) & 7)
                offset = ((tag & 0xe0) << 3) | take_uint(1)
            else:
                offset = take_uint(2 if kind == 2 else 4)
            if not 0 < offset <= len(decoded):
                raise TraceError('invalid Snappy copy offset')
            if length > size - len(decoded):
                raise TraceError('Snappy copy exceeds declared output size')
            start = len(decoded) - offset
            pattern = decoded[start:start + min(length, offset)]
            if length > offset:
                pattern = (pattern * ((length + offset - 1) // offset))[:length]
            decoded.extend(pattern)
        if len(decoded) != size:
            raise Truncated('Snappy block ended before its declared output size')
    except Truncated as exc:
        if not partial:
            raise TraceError(str(exc)) from exc
    return decoded


class ShaderHash(str):
    pass


class Stream:
    def __init__(self, file):
        self.file = file
        self.chunk = b''
        self.pos = 0
        self.partial_chunk = False
        magic = file.read(2)
        if magic == b'a':
            raise Truncated('incomplete trace header')
        if magic != b'at':
            raise TraceError('expected the Snappy trace header')

    def fill(self):
        while self.pos == len(self.chunk):
            if self.partial_chunk:
                raise Truncated('incomplete final compressed chunk')
            header = self.file.read(4)
            if not header:
                return False
            if len(header) < 4:
                raise Truncated('incomplete final chunk length')
            length = int.from_bytes(header, 'little')
            if not 0 < length <= MAX_COMPRESSED:
                raise TraceError('invalid compressed chunk size')
            block = self.file.read(length)
            self.partial_chunk = len(block) < length
            self.chunk = decompress(block, self.partial_chunk, CHUNK_SIZE)
            self.pos = 0
        return True

    def byte(self, eof_ok=False):
        if self.pos == len(self.chunk) and not self.fill():
            if eof_ok:
                return None
            raise Truncated('incomplete trace header or call event')
        result = self.chunk[self.pos]
        self.pos += 1
        return result

    def take(self, size, keep=False):
        result = bytearray() if keep is True else None
        crc = 0
        while size:
            if not self.fill():
                raise Truncated('incomplete string, blob, or numeric value')
            count = min(size, len(self.chunk) - self.pos)
            end = self.pos + count
            if result is not None:
                result.extend(self.chunk[self.pos:end])
            if keep == 'crc':
                crc = zlib.crc32(memoryview(self.chunk)[self.pos:end], crc)
            self.pos = end
            size -= count
        return ShaderHash(f'{crc:08x}') if keep == 'crc' else result

    def uint(self):
        return read_uint(self.byte)

    def string(self, keep=False):
        return self.take(self.uint(), keep)


class Calls:
    def __init__(self, stream):
        self.stream = stream
        self.functions = {}
        self.structs = {}
        self.enums = {}
        self.bitmasks = {}
        self.backtrace_frames = set()
        version = stream.uint()
        if version not in (5, 6):
            raise TraceError(f'unsupported trace version {version}')
        if version == 6:
            if stream.uint() > version:
                raise TraceError('semantic version exceeds format version')
            while True:
                size = stream.uint()
                if not size:
                    break
                stream.take(size)
                stream.string()

    def function(self):
        s = self.stream
        ident = s.uint()
        if ident not in self.functions:
            name = s.string(keep=True).decode('utf-8', errors='replace')
            args = tuple(self.text() for _ in range(s.uint()))
            self.functions[ident] = name, args
        return self.functions[ident]

    def text(self):
        return self.stream.string(keep=True).decode('utf-8', errors='replace')

    def integer_value(self):
        tag = self.stream.byte()
        if tag not in (3, 4):
            raise TraceError('expected a signed or unsigned integer value')
        value = self.stream.uint()
        return -value if tag == 3 else value

    def value(self, mode=None):
        s = self.stream
        tag = s.byte()
        if tag <= 2:
            return (None, False, True)[tag]
        if tag in (3, 4, 13):
            value = s.uint()
            return -value if tag == 3 else value
        if tag in (5, 6):
            fmt = '<f' if tag == 5 else '<d'
            data = s.take(struct.calcsize(fmt), bool(mode))
            return struct.unpack(fmt, data)[0] if mode else None
        if tag == 7:
            if mode:
                return self.text()
            s.string()
            return None
        if tag == 8:
            data = s.string(keep='crc' if mode == 'crc' else bool(mode))
            return bytes(data) if data is not None and mode != 'crc' else data
        if tag in (9, 10):
            ident = s.uint()
            cache = self.enums if tag == 9 else self.bitmasks
            number = self.integer_value if tag == 9 else s.uint
            if ident not in cache:
                names = {}
                for _ in range(s.uint()):
                    name = self.text()
                    names.setdefault(number(), name)
                cache[ident] = names
            value = number()
            return Enum(value, cache[ident].get(value)) if mode and tag == 9 else value
        if tag in (11, 12):
            if tag == 11:
                count = s.uint()
                keys = None
            else:
                ident = s.uint()
                if ident not in self.structs:
                    self.text()
                    self.structs[ident] = tuple(self.text() for _ in range(s.uint()))
                keys = self.structs[ident]
                count = len(keys)
            if mode:
                children = [self.value(mode) for _ in range(count)]
                return dict(zip(keys, children)) if keys is not None else children
            for _ in range(count):
                self.value()
            return None
        if tag == 14:
            human = self.value('dump' if mode == 'dump' else None)
            machine = self.value(mode)
            return {'human': human, 'machine': machine} if mode == 'dump' else machine
        if tag == 15:
            count = s.uint()
            if mode:
                return ''.join(chr(n) if n <= 0x10ffff else '\ufffd'
                               for n in (s.uint() for _ in range(count)))
            for _ in range(count):
                s.uint()
            return None
        raise TraceError(f'unknown value tag {tag}')

    def details(self, names, selection):
        s = self.stream
        args = {}
        result = None
        while True:
            tag = s.byte()
            if tag == 0:
                return args, result
            if tag == 1:
                index = s.uint()
                key = names[index] if index < len(names) else str(index)
                mode = 'dump' if selection == 'dump' else selection.get(key)
                value = self.value(mode)
                if mode:
                    args[key] = value
            elif tag == 2:
                result = self.value('state' if selection else None)
            elif tag in (3, 5):  # Thread and flags.
                s.uint()
            elif tag == 4:
                for _ in range(s.uint()):
                    ident = s.uint()
                    if ident in self.backtrace_frames:
                        continue
                    while True:
                        field = s.byte()
                        if field == 0:
                            break
                        if field in (1, 2, 3):
                            s.string()
                        elif field in (4, 5):
                            s.uint()
                        else:
                            raise TraceError(f'unknown stack frame field {field}')
                    self.backtrace_frames.add(ident)
            else:
                raise TraceError(f'unknown call detail {tag}')

    def events(self, select=None):
        s = self.stream
        next_call = 0
        open_calls = {}
        while True:
            event = s.byte(eof_ok=True)
            if event is None:
                if open_calls:
                    raise Truncated('trace ended with a call still open')
                return
            if event == 0:
                s.uint()  # Thread ID.
                name, names = self.function()
                selection = select(next_call, name) if select else {}
                args, _ = self.details(names, selection)
                open_calls[next_call] = names, selection
                yield next_call, name, args, None
                next_call += 1
            elif event == 1:
                number = s.uint()
                if number not in open_calls:
                    raise TraceError(f'leave without a matching enter: call {number}')
                names, selection = open_calls.pop(number)
                args, result = self.details(names, selection)
                yield number, None, args, result
            else:
                raise TraceError(f'unknown event {event}')


class Enum(int):
    def __new__(cls, value, name):
        obj = super().__new__(cls, value)
        obj.name = name
        return obj


PRESENT = {'IDirect3DDevice9::Present', 'IDirect3DSwapChain9::Present'}
COUNTERS = {'DrawIndexedPrimitive': 0, 'DrawPrimitive': 1,
            'SetTexture': 2, 'CreateTexture': 3,
            'DrawPrimitiveUP': 4, 'DrawIndexedPrimitiveUP': 5}


def index_frames(file, out, first=0, last=None, match=None):
    frame, start = 0, 0
    counts = [0] * len(COUNTERS)
    matches = array('Q')
    # An overlapping Present can leave out of order. Keep rows in enter order.
    pending = deque()
    awaiting = set()

    def flush(final=False):
        while pending:
            row, hits = pending[0]
            if row[2] in awaiting:
                if not final:
                    return
                pending.popleft()
                continue
            pending.popleft()
            out.write('\t'.join(map(str, row)))
            if match is not None:
                out.write('\t')
                for i in range(0, len(hits), 1024):
                    if i:
                        out.write(',')
                    out.write(','.join(map(str, hits[i:i + 1024])))
            out.write('\n')

    try:
        for number, name, _, _ in Calls(Stream(file)).events():
            if name is None:
                if number in awaiting:
                    awaiting.remove(number)
                    flush()
                    if last is not None and frame > last and not pending:
                        return
                continue
            selected = frame >= first and (last is None or frame <= last)
            if selected:
                counter = COUNTERS.get(name.rsplit('::', 1)[-1])
                if counter is not None:
                    counts[counter] += 1
                if match is not None and match in name:
                    matches.append(number)
            if name in PRESENT:
                if selected:
                    row = (frame, start, number, number - start + 1, *counts)
                    pending.append((row, matches))
                    awaiting.add(number)
                    counts = [0] * len(COUNTERS)
                    matches = array('Q')
                frame += 1
                start = number + 1
    finally:
        flush(final=True)


DRAWS = {'DrawPrimitive', 'DrawIndexedPrimitive', 'DrawPrimitiveUP', 'DrawIndexedPrimitiveUP'}
SHADERS = {'CreateVertexShader': 'vs', 'CreatePixelShader': 'ps'}
BIND_SHADERS = {'SetVertexShader': 'vs', 'SetPixelShader': 'ps'}
CONSTANTS = {'SetVertexShaderConstantF': 'vsc', 'SetPixelShaderConstantF': 'psc'}
FIELDS = dict.fromkeys(DRAWS, ('PrimitiveType', 'PrimitiveCount', 'primCount'))
FIELDS.update(dict.fromkeys(BIND_SHADERS, ('pShader',)))
FIELDS.update(dict.fromkeys(CONSTANTS, ('StartRegister', 'pConstantData', 'Vector4fCount')))
FIELDS.update({
    'SetTexture': ('Stage', 'pTexture'), 'SetRenderState': ('State', 'Value'),
    'SetTextureStageState': ('Stage', 'Type', 'Value'),
    'SetSamplerState': ('Sampler', 'Type', 'Value'),
    'SetRenderTarget': ('RenderTargetIndex', 'pRenderTarget'),
    'Clear': ('Flags', 'Color', 'Z', 'Stencil'),
})
FIELDS = {fn: dict.fromkeys(keys, 'state') for fn, keys in FIELDS.items()}
FIELDS.update(dict.fromkeys(SHADERS, {'pFunction': 'crc', 'ppShader': 'state'}))


# Numeric fallbacks for traces that serialize state selectors without a signature.
RENDER_NAMES = {
    7: 'ZENABLE', 8: 'FILLMODE', 9: 'SHADEMODE', 14: 'ZWRITEENABLE',
    15: 'ALPHATESTENABLE', 16: 'LASTPIXEL', 19: 'SRCBLEND', 20: 'DESTBLEND',
    22: 'CULLMODE', 23: 'ZFUNC', 24: 'ALPHAREF', 25: 'ALPHAFUNC',
    26: 'DITHERENABLE', 27: 'ALPHABLENDENABLE', 28: 'FOGENABLE', 29: 'SPECULARENABLE',
    34: 'FOGCOLOR', 35: 'FOGTABLEMODE', 36: 'FOGSTART', 37: 'FOGEND', 38: 'FOGDENSITY',
    48: 'RANGEFOGENABLE', 52: 'STENCILENABLE', 53: 'STENCILFAIL', 54: 'STENCILZFAIL',
    55: 'STENCILPASS', 56: 'STENCILFUNC', 57: 'STENCILREF', 58: 'STENCILMASK',
    59: 'STENCILWRITEMASK', 60: 'TEXTUREFACTOR', 136: 'CLIPPING', 137: 'LIGHTING',
    139: 'AMBIENT', 140: 'FOGVERTEXMODE', 141: 'COLORVERTEX', 142: 'LOCALVIEWER',
    143: 'NORMALIZENORMALS', 145: 'DIFFUSEMATERIALSOURCE', 146: 'SPECULARMATERIALSOURCE',
    147: 'AMBIENTMATERIALSOURCE', 148: 'EMISSIVEMATERIALSOURCE', 151: 'VERTEXBLEND',
    152: 'CLIPPLANEENABLE', 154: 'POINTSIZE', 155: 'POINTSIZE_MIN', 156: 'POINTSPRITEENABLE',
    157: 'POINTSCALEENABLE', 158: 'POINTSCALE_A', 159: 'POINTSCALE_B', 160: 'POINTSCALE_C',
    161: 'MULTISAMPLEANTIALIAS', 162: 'MULTISAMPLEMASK', 163: 'PATCHEDGESTYLE',
    165: 'DEBUGMONITORTOKEN', 166: 'POINTSIZE_MAX', 167: 'INDEXEDVERTEXBLENDENABLE',
    168: 'COLORWRITEENABLE', 170: 'TWEENFACTOR', 171: 'BLENDOP', 172: 'POSITIONDEGREE',
    173: 'NORMALDEGREE', 174: 'SCISSORTESTENABLE', 175: 'SLOPESCALEDEPTHBIAS',
    176: 'ANTIALIASEDLINEENABLE', 178: 'MINTESSELLATIONLEVEL', 179: 'MAXTESSELLATIONLEVEL',
    180: 'ADAPTIVETESS_X', 181: 'ADAPTIVETESS_Y', 182: 'ADAPTIVETESS_Z', 183: 'ADAPTIVETESS_W',
    184: 'ENABLEADAPTIVETESSELLATION', 185: 'TWOSIDEDSTENCILMODE', 186: 'CCW_STENCILFAIL',
    187: 'CCW_STENCILZFAIL', 188: 'CCW_STENCILPASS', 189: 'CCW_STENCILFUNC',
    190: 'COLORWRITEENABLE1', 191: 'COLORWRITEENABLE2', 192: 'COLORWRITEENABLE3',
    193: 'BLENDFACTOR', 194: 'SRGBWRITEENABLE', 195: 'DEPTHBIAS', 206: 'SEPARATEALPHABLENDENABLE',
    207: 'SRCBLENDALPHA', 208: 'DESTBLENDALPHA', 209: 'BLENDOPALPHA',
    **{128 + i: f'WRAP{i}' for i in range(8)}, **{190 + i: f'WRAP{i}' for i in range(8, 16)},
}
TSS_NAMES = dict(enumerate(('COLOROP COLORARG1 COLORARG2 ALPHAOP ALPHAARG1 ALPHAARG2 '
                           'BUMPENVMAT00 BUMPENVMAT01 BUMPENVMAT10 BUMPENVMAT11 '
                           'TEXCOORDINDEX').split(), 1))
TSS_NAMES.update(dict(enumerate(('BUMPENVLSCALE BUMPENVLOFFSET TEXTURETRANSFORMFLAGS '
                                 'COLORARG0 ALPHAARG0 RESULTARG').split(), 22)))
TSS_NAMES[32] = 'CONSTANT'
SAMP_NAMES = dict(enumerate(('ADDRESSU ADDRESSV ADDRESSW BORDERCOLOR MAGFILTER MINFILTER '
                            'MIPFILTER MIPMAPLODBIAS MAXMIPLEVEL MAXANISOTROPY SRGBTEXTURE '
                            'ELEMENTINDEX DMAPOFFSET').split(), 1))


def state_key(value, prefix, names):
    return (getattr(value, 'name', None) or
            (prefix + names[value] if value in names else str(value)))


def handle(value):
    if isinstance(value, list):
        value = value[0] if value else None
    return value or None


def json_value(value):
    if isinstance(value, float):
        return float(f'{value:.6g}') if math.isfinite(value) else str(value)
    if isinstance(value, bytes):
        return {'blob': base64.b64encode(value).decode('ascii')}
    if isinstance(value, dict):
        return {key: json_value(item) for key, item in value.items()}
    if isinstance(value, (list, tuple)):
        return [json_value(item) for item in value]
    return value


def write_json(out, record):
    out.write(json.dumps(json_value(record), separators=(',', ':'), allow_nan=False) + '\n')


def dump_call(file, out, wanted):
    for number, name, args, result in Calls(Stream(file)).events(
            lambda n, _: 'dump' if n == wanted else {}):
        if number == wanted:
            if name is not None:
                record = {'call': number, 'fn': name, 'args': args}
            else:
                record['args'].update(args)
                record['return'] = result
                write_json(out, record)
                return
    raise TraceError(f'call {wanted} not found')


class DrawState:
    def __init__(self):
        self.state = {key: {} for key in ('tex', 'rs', 'tss', 'samp', 'vsc', 'psc')}
        self.state.update(vs=None, ps=None, rt=None)
        self.shaders = {'vs': {}, 'ps': {}}
        self.previous = {'vsc': {}, 'psc': {}}

    def frame_start(self, frame):
        self.previous = {'vsc': {}, 'psc': {}}
        return dict(self.state, type='state', frame=frame)

    def apply(self, number, fn, args, result, emit):
        s = self.state
        if isinstance(result, int) and ((result & 0xffffffff) >= 0x80000000):
            return
        if fn in SHADERS:
            key = SHADERS[fn]
            shader = handle(args.get('ppShader'))
            digest = args.get('pFunction')
            if shader is not None and isinstance(digest, ShaderHash):
                self.shaders[key][shader] = digest
        elif fn in BIND_SHADERS:
            key = BIND_SHADERS[fn]
            s[key] = self.shaders[key].get(handle(args.get('pShader')))
        elif fn == 'SetTexture':
            s['tex'][args['Stage']] = handle(args.get('pTexture'))
        elif fn == 'SetRenderState':
            s['rs'][state_key(args['State'], 'D3DRS_', RENDER_NAMES)] = args['Value']
        elif fn == 'SetTextureStageState':
            key = state_key(args['Type'], 'D3DTSS_', TSS_NAMES)
            s['tss'].setdefault(args['Stage'], {})[key] = args['Value']
        elif fn == 'SetSamplerState':
            key = state_key(args['Type'], 'D3DSAMP_', SAMP_NAMES)
            s['samp'].setdefault(args['Sampler'], {})[key] = args['Value']
        elif fn in CONSTANTS:
            data, count = args.get('pConstantData'), args['Vector4fCount']
            if isinstance(data, bytes):
                values = struct.iter_unpack('<4f', data) if len(data) == count * 16 else ()
            elif isinstance(data, list) and len(data) == count * 4:
                values = zip(*[iter(data)] * 4)
            else:
                values = ()
            for reg, value in enumerate(values, args['StartRegister']):
                s[CONSTANTS[fn]][reg] = tuple(value)
        elif fn == 'SetRenderTarget' and args['RenderTargetIndex'] == 0:
            s['rt'] = handle(args.get('pRenderTarget'))
            if emit:
                return dict(type='rt', call=number, rt=s['rt'])
        elif fn == 'Clear' and emit:
            return dict(type='clear', call=number, flags=args['Flags'], color=args['Color'] & 0xffffffff,
                        z=args['Z'], stencil=args['Stencil'])
        elif fn in DRAWS and emit:
            row = {key: s[key] for key in ('vs', 'ps', 'tex', 'rs', 'tss', 'samp')}
            for key in ('vsc', 'psc'):
                row['d' + key] = {reg: val for reg, val in s[key].items()
                                  if val != self.previous[key].get(reg)}
                self.previous[key] = s[key].copy()
            return dict(row, type='draw', call=number, fn=fn, prim=args['PrimitiveType'],
                        count=args.get('PrimitiveCount', args.get('primCount')))


def draw_frames(file, directory, first, last):
    directory = Path(directory)
    directory.mkdir(parents=True, exist_ok=True)
    state = DrawState()
    frame = 0
    queue = deque()
    pending = {}
    out = temporary = None

    def select(_, name):
        return FIELDS.get(name.split('::')[-1], {}) if name.startswith('IDirect3DDevice9::') else {}

    try:
        for number, name, args, result in Calls(Stream(file)).events(select):
            if name is not None:
                if name in PRESENT or select(number, name):
                    item = [number, name, args, None, False]
                    queue.append(item)
                    pending[number] = item
                continue
            item = pending.pop(number, None)
            if item is None:
                continue
            item[2].update(args)
            item[3:] = result, True
            # Leave events can interleave; apply effects in enter order.
            while queue and queue[0][4]:
                call, full_name, args, result, _ = queue.popleft()
                if frame >= first and out is None:
                    with tempfile.NamedTemporaryFile(dir=directory, delete=False) as file_tmp:
                        temporary = Path(file_tmp.name)
                    out = gzip.open(temporary, 'wt', encoding='utf-8', compresslevel=3)
                    write_json(out, state.frame_start(frame))
                if full_name in PRESENT:
                    if out is not None:
                        out.close()
                        out = None
                        temporary.replace(directory / f'frame_{frame:05d}.jsonl.gz')
                        temporary = None
                    if frame == last:
                        return
                    frame += 1
                else:
                    row = state.apply(call, full_name.split('::')[-1], args, result, out is not None)
                    if row is not None:
                        write_json(out, row)
    finally:
        if out is not None:
            out.close()
        if temporary is not None:
            temporary.unlink()


def selftest():
    def uint(n):
        result = bytearray()
        while n >= 128:
            result.append((n & 127) | 128)
            n >>= 7
        result.append(n)
        return bytes(result)

    def text(data):
        return uint(len(data)) + data

    def chunk(data):
        length = len(data) - 1
        if length < 60:
            tag = bytes([length << 2])
        else:
            width = (length.bit_length() + 7) // 8
            tag = bytes([(59 + width) << 2]) + length.to_bytes(width, 'little')
        block = uint(len(data)) + tag + data
        return len(block).to_bytes(4, 'little') + block

    def enter(ident, name=None, args=(), details=b''):
        signature = uint(ident)
        if name is not None:
            signature += text(name) + uint(len(args)) + b''.join(map(text, args))
        return b'\x00\x01' + signature + details + b'\x00'

    def leave(number, details=b''):
        return b'\x01' + uint(number) + details + b'\x00'

    def check(ok):
        if not ok:
            raise AssertionError('unexpected self-test result')

    block = b'\x10\x04ab\x09\x02\x0e\x02\x00\x0f\x02\x00\x00\x00'
    check(decompress(block) == b'ab' * 8)  # Literal and all three copy tags.

    enum = b'\x09\x00\x01' + text(b'enum') + b'\x03\x01\x04\x00'
    bits = b'\x0a\x00\x01' + text(b'flag') + b'\x01\x01'
    struct = (b'\x0c\x00' + text(b'S') + b'\x02' + text(b'e') + text(b'b')
              + enum + bits)
    cached = b'\x0c\x00\x09\x00\x04\x01\x0a\x00\x00'
    values = (b'\x0b\x0b\x00\x01\x02\x04\x80\x01\x05' + bytes(4)
              + b'\x06' + bytes(8) + b'\x07' + text(b'long text' * 9)
              + b'\x08' + text(bytes(3)) + b'\x0d\x80\x02'
              + b'\x0f\x02A\xac\x41\x0e' + struct + cached)
    backtrace = (b'\x04\x02\x00\x01' + text(b'module') + b'\x02'
                 + text(b'function') + b'\x03' + text(b'file')
                 + b'\x04\x01\x05\x02\x00\x00')
    calls = (
        enter(0, b'IDirect3DDevice9::CreateTexture', [b'arg'], b'\x01\x00' + values)
        + enter(1, b'IDirect3DDevice9::SetTexture', details=backtrace)
        + leave(1, b'\x02\x04\x00\x05\x01') + leave(0)
        + enter(2, b'IDirect3DDevice9::DrawIndexedPrimitive') + leave(2)
        + enter(3, b'IDirect3DDevice9::Present') + leave(3)
        + enter(1) + leave(4) + enter(4, b'IDirect3DDevice9::DrawPrimitive') + leave(5)
        + enter(5, b'IDirect3DSwapChain9::Present') + leave(6)
    )
    v6 = b'\x06\x05' + text(b'key') + text(b'value') + b'\x00' + calls
    # Split across values and calls; include a long literal.
    data = b'at' + chunk(v6[:127]) + b''.join(chunk(v6[i:i + 7])
                                            for i in range(127, len(v6), 7))
    expected = '0\t0\t3\t4\t1\t0\t1\t1\t0\t0\n1\t4\t6\t3\t0\t1\t1\t0\t0\t0\n'
    for fixture in (data, b'at' + chunk(b'\x05' + calls)):
        out = StringIO()
        index_frames(BytesIO(fixture), out)
        check(out.getvalue() == expected)
    out = StringIO()
    index_frames(BytesIO(data), out, first=1, last=1, match='Texture')
    check(out.getvalue() == '1\t4\t6\t3\t0\t1\t1\t0\t0\t0\t4\n')
    overlap = (b'\x05' + enter(0, b'IDirect3DDevice9::Present') + enter(0)
               + leave(1) + leave(0))
    out = StringIO()
    index_frames(BytesIO(b'at' + chunk(overlap)), out)
    check(out.getvalue() == '0\t0\t0\t1\t0\t0\t0\t0\t0\t0\n1\t1\t1\t1\t0\t0\t0\t0\t0\t0\n')
    for broken, warning in ((data + b'\x03\x00', 'chunk length'),
                            (data + chunk(enter(3) + leave(7))[:-1], 'compressed chunk'),
                            (data + chunk(enter(3) + b'\x01\x07'), 'call event'),
                            (data + chunk(enter(3)), 'still open')):
        out = StringIO()
        try:
            index_frames(BytesIO(broken), out)
        except Truncated as exc:
            check(warning in str(exc) and out.getvalue() == expected)
        else:
            check(False)
    print('self-test passed')


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('trace', nargs='?', help='input .trace path')
    parser.add_argument('--from', dest='first', type=int, default=0,
                        help='first zero-based frame to print (inclusive)')
    parser.add_argument('--to', dest='last', type=int,
                        help='last zero-based frame to print (inclusive)')
    parser.add_argument('--calls', metavar='NAME',
                        help='append comma-separated call numbers matching NAME')
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument('--draws', metavar='OUT_DIR', help='write per-frame gzip JSONL')
    modes.add_argument('--dump-call', type=int, metavar='C', help='print one decoded call as JSON')
    parser.add_argument('--selftest', action='store_true', help='run in-memory checks')
    args = parser.parse_args()
    if args.selftest:
        selftest()
        return 0
    if args.trace is None:
        parser.error('an input .trace path is required')
    if args.first < 0 or (args.last is not None and args.last < args.first):
        parser.error('expected 0 <= --from <= --to')
    if args.dump_call is not None and args.dump_call < 0:
        parser.error('--dump-call needs a nonnegative call number')
    try:
        with open(args.trace, 'rb') as file:
            if args.draws:
                draw_frames(file, args.draws, args.first, args.last)
            elif args.dump_call is not None:
                dump_call(file, sys.stdout, args.dump_call)
            else:
                index_frames(file, sys.stdout, args.first, args.last, args.calls)
    except Truncated as exc:
        print(f'warning: {exc}', file=sys.stderr)
    except (OSError, TraceError, KeyError, RecursionError) as exc:
        print(f'error: {exc}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
