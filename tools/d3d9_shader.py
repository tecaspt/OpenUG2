#!/usr/bin/env python3
"""Disassemble, extract and evaluate Direct3D 9 shader bytecode."""

import argparse
from dataclasses import dataclass
import math
import operator
from pathlib import Path
import re
import struct
import sys
import zlib

from trace_frames import Calls, SHADERS, Stream, TraceError, Truncated, handle


class ShaderError(ValueError):
    pass


# One entry for each wire opcode, in order within each range. The digit is
# the source operand count; ! denotes instructions without a destination.
def opcode_table(start, entries):
    result = {}
    for i, item in enumerate(entries.split()):
        has_dst = not item.endswith('!')
        name, count = item.rstrip('!')[:-1], int(item.rstrip('!')[-1])
        result[start + i] = name, has_dst, count
    return result


OPS = opcode_table(0, '''
    nop0! mov1 add2 sub2 mad3 mul2 rcp1 rsq1 dp32 dp42 min2 max2 slt2 sge2 exp1 log1
    lit1 dst2 lrp3 frc1 m4x42 m4x32 m3x42 m3x32 m3x22 call1! callnz2! loop2! ret0!
    endloop0! label1! dcl0 pow2 crs2 sgn3 abs1 nrm1 sincos3 rep1! endrep0! if1! ifc2!
    else0! endif0! break0! breakc2! mova1 defb0 defi0
''')
OPS.update(opcode_table(64, '''
    texcoord0 texkill0 tex0 texbem1 texbeml1 texreg2ar1 texreg2gb1 texm3x2pad1
    texm3x2tex1 texm3x3pad1 texm3x3tex1 texm3x3diff1 texm3x3spec2 texm3x3vspec1
    expp1 logp1 cnd3 def0 texreg2rgb1 texdp3tex1 texm3x2depth1 texdp31 texm3x31
    texdepth0 cmp3 bem2 dp2add3 dsx1 dsy1 texldd4 setp2 texldl2 breakp1!
'''))
OPS[0xfffd] = ('phase', False, 0)

COMPONENTS = 'xyzw'
IDENTITY = (0, 1, 2, 3)
REGISTER_SETS = ('BOOL', 'INT4', 'FLOAT4', 'SAMPLER')
CONSTANT_TYPES = {14: 0, 7: 1, 2: 2, 10: 3, 11: 2, 12: 2, 13: 2}
SEMANTICS = ('position', 'blendweight', 'blendindices', 'normal', 'psize', 'texcoord',
             'tangent', 'binormal', 'tessfactor', 'positiont', 'color', 'fog', 'depth', 'sample')
SAMPLER_TYPES = {1: '1d', 2: '2d', 3: 'cube', 4: 'volume'}
COMPARISONS = {1: 'gt', 2: 'eq', 3: 'ge', 4: 'lt', 5: 'ne', 6: 'le'}
SOURCE_MODS = ('{}', '-{}', '{}_bias', '-{}_bias', '{}_bx2', '-{}_bx2', '1-{}',
               '{}_x2', '-{}_x2', '{}_dz', '{}_dw', '{}_abs', '-{}_abs', '!{}')
DEST_SHIFTS = {0: '', 1: '_x2', 2: '_x4', 3: '_x8', 13: '_d8', 14: '_d4', 15: '_d2'}


@dataclass(frozen=True)
class Register:
    kind: int
    index: int
    mask: int = 15
    swizzle: tuple = IDENTITY
    modifier: int = 0
    shift: int = 0
    relative: object = None

    @property
    def number(self):
        return self.index + {11: 2048, 12: 4096, 13: 6144}.get(self.kind, 0)


@dataclass(frozen=True)
class Instruction:
    offset: int
    name: str
    dst: Register = None
    src: tuple = ()
    predicate: Register = None
    literals: tuple = ()
    declaration: int = None
    coissue: bool = False


@dataclass(frozen=True)
class Constant:
    name: str
    register_set: int
    index: int
    count: int


@dataclass(frozen=True)
class Shader:
    kind: str
    major: int
    minor: int
    instructions: tuple
    constants: tuple

    @property
    def version(self):
        minor = 'x' if (self.major, self.minor) == (2, 1) else self.minor
        return f'{self.kind}_{self.major}_{minor}'


def parse_ctab(data):
    if len(data) < 28:
        raise ShaderError('truncated CTAB header')
    size, _, _, count, table, _, _ = struct.unpack_from('<7I', data)
    if size < 28 or size > len(data) or (count and (table < size or table + count * 20 > len(data))):
        raise ShaderError('invalid CTAB constant table')
    result = []
    for n in range(count):
        name, register_set, index, slots, _, _, _ = struct.unpack_from('<I4H2I', data, table + n * 20)
        end = data.find(b'\0', name)
        if name < size or end < 0:
            raise ShaderError(f'invalid CTAB name offset for constant {n}')
        result.append(Constant(data[name:end].decode('utf-8', errors='replace'), register_set, index, slots))
    return result


class InstructionTokens:
    def __init__(self, tokens, first, end, major):
        self.tokens = tokens
        self.pos = first
        self.end = end
        self.major = major

    def take(self):
        if self.pos >= self.end:
            raise ShaderError('truncated instruction operands')
        value = self.tokens[self.pos]
        self.pos += 1
        return value

    def register(self, dest=False, address=False):
        token = self.take()
        if not token & 0x80000000:
            raise ShaderError('expected register token')
        kind = ((token >> 28) & 7) | ((token >> 8) & 24)
        index = token & 0x7ff
        relative = None
        if token & 0x2000:
            if address:
                raise ShaderError('nested relative addressing')
            relative = (Register(3, 0, swizzle=(0,)*4) if self.major == 1
                        else self.register(address=True))
        if dest:
            mask = (token >> 16) & 15
            modifier, shift = (token >> 20) & 15, (token >> 24) & 15
            if not mask or modifier & 8 or shift not in DEST_SHIFTS:
                raise ShaderError('invalid destination mask, modifier or shift')
            return Register(kind, index, mask=mask, modifier=modifier, shift=shift, relative=relative)
        modifier = (token >> 24) & 15
        if modifier >= len(SOURCE_MODS):
            raise ShaderError('unknown source modifier')
        swizzle = tuple((token >> (16 + i * 2)) & 3 for i in range(4))
        return Register(kind, index, swizzle=swizzle, modifier=modifier, relative=relative)


def decode_instruction(token, stream, offset, major, minor):
    opcode = token & 0xffff
    if opcode not in OPS:
        raise ShaderError(f'unknown opcode 0x{opcode:04x}')
    name, has_dst, nsrc = OPS[opcode]
    controls = (token >> 16) & 255
    predicated = bool(token & (1 << 28))
    declaration = None
    literals = ()
    predicate = None
    if controls and name not in ('ifc', 'breakc', 'setp', 'tex'):
        raise ShaderError(f'unknown {name} controls 0x{controls:02x}')
    if name in ('ifc', 'breakc', 'setp'):
        if controls not in COMPARISONS:
            raise ShaderError(f'unknown {name} comparison {controls}')
        name = {'ifc': 'if', 'breakc': 'break'}.get(name, name) + '_' + COMPARISONS[controls]
    elif name == 'tex':
        if major >= 2 and controls in (0, 1, 2):
            name, nsrc = ('texld', 'texldp', 'texldb')[controls], 2
        elif major == 1 and minor == 4 and not controls:
            name, nsrc = 'texld', 1
        elif controls:
            raise ShaderError(f'unknown texture controls 0x{controls:02x}')
    elif name == 'texcoord' and (major, minor) == (1, 4):
        name, nsrc = 'texcrd', 1
    elif name in ('sgn', 'sincos') and major >= 3:
        nsrc = 1
    if predicated and (major == 1 or name in ('dcl', 'def', 'defi', 'defb')):
        raise ShaderError(f'invalid predicated {name}')
    if name == 'dcl':
        declaration = stream.take()
    dest = stream.register(dest=True) if has_dst else None
    if predicated:
        predicate = stream.register()
        if predicate.kind != 19:
            raise ShaderError('expected predicate register')
    if name in ('def', 'defi', 'defb'):
        if name == 'defb':
            literals = (bool(stream.take()),)
        else:
            fmt = '<4f' if name == 'def' else '<4i'
            literals = struct.unpack(fmt, struct.pack('<4I', *(stream.take() for _ in range(4))))
    src = tuple(stream.register() for _ in range(nsrc))
    return Instruction(offset, name, dest, src, predicate, literals, declaration, bool(token & (1 << 30)))


def parse(data):
    if len(data) < 4 or len(data) % 4:
        raise ShaderError('expected complete 32-bit shader tokens')
    tokens = struct.unpack(f'<{len(data) // 4}I', data)
    version = tokens[0]
    kind = {0xfffe: 'vs', 0xffff: 'ps'}.get(version >> 16)
    major, minor = (version >> 8) & 255, version & 255
    versions = {'vs': ((1, 1), (2, 0), (2, 1), (3, 0)),
                'ps': ((1, 1), (1, 2), (1, 3), (1, 4), (2, 0), (2, 1), (3, 0))}
    if kind is None or (major, minor) not in versions[kind]:
        raise ShaderError(f'unsupported shader version token 0x{version:08x}')
    instructions, constants = [], []
    pos = 1
    while pos < len(tokens):
        token = tokens[pos]
        offset = pos
        pos += 1
        if token == 0xffff:
            if pos != len(tokens):
                raise ShaderError('unexpected tokens after END')
            return Shader(kind, major, minor, tuple(instructions), tuple(constants))
        if token & 0xffff == 0xfffe:
            end = pos + ((token >> 16) & 0x7fff)
            if end > len(tokens):
                raise ShaderError(f'truncated comment at DWORD {offset}')
            if pos < end and tokens[pos] == 0x42415443:  # CTAB
                constants.extend(parse_ctab(data[(pos + 1) * 4:end * 4]))
            pos = end
            continue
        end = pos + ((token >> 24) & 15) if major >= 2 else len(tokens)
        if end > len(tokens):
            raise ShaderError(f'truncated instruction at DWORD {offset}')
        stream = InstructionTokens(tokens, pos, end, major)
        try:
            inst = decode_instruction(token, stream, offset, major, minor)
            if major >= 2 and stream.pos != end:
                raise ShaderError('instruction length does not match operands')
        except ShaderError as exc:
            raise ShaderError(f'DWORD {offset}: {exc}') from exc
        instructions.append(inst)
        pos = stream.pos
    raise ShaderError('shader has no END token')


def register_name(register, shader):
    kind, index = register.kind, register.index
    if kind in (2, 11, 12, 13):
        return f'c{register.number}'
    if kind == 3:
        return f'{"a" if shader.kind == "vs" else "t"}{index}'
    if kind == 4 and index in (0, 1, 2):
        return ('oPos', 'oFog', 'oPts')[index]
    if kind == 6:
        return f'{"o" if shader.major >= 3 else "oT"}{index}'
    if kind in (9, 15) and index == 0:
        return 'oDepth' if kind == 9 else 'aL'
    if kind == 17 and index in (0, 1):
        return ('vPos', 'vFace')[index]
    prefix = {0: 'r', 1: 'v', 5: 'oD', 7: 'i', 8: 'oC', 10: 's', 14: 'b',
              16: 'h', 18: 'l', 19: 'p'}.get(kind)
    if prefix is None:
        raise ShaderError(f'unknown register type {kind}, index {index}')
    return f'{prefix}{index}'


def format_register(register, shader, dest=False):
    name = register_name(register, shader)
    if register.relative is not None:
        address = format_register(register.relative, shader)
        base = str(register.number)
        name = name[:-len(base)] + '[' + address + (f' + {base}' if base != '0' else '') + ']'
    if dest:
        if register.mask != 15:
            name += '.' + ''.join(ch for i, ch in enumerate(COMPONENTS) if register.mask & (1 << i))
        return name
    name = SOURCE_MODS[register.modifier].format(name)
    if register.swizzle != IDENTITY and register.kind != 15:
        swizzle = ''.join(COMPONENTS[i] for i in register.swizzle)
        name += '.' + (swizzle[0] if len(set(swizzle)) == 1 else swizzle)
    return name


def declaration_name(inst, shader):
    token = inst.declaration
    if inst.dst.kind == 10:
        kind = (token >> 27) & 15
        return 'dcl_' + SAMPLER_TYPES.get(kind, f'texturetype{kind}')
    if shader.kind == 'ps' and (shader.major < 3 or inst.dst.kind == 17):
        return 'dcl'
    usage, index = token & 15, (token >> 16) & 15
    semantic = SEMANTICS[usage] if usage < len(SEMANTICS) else f'usage{usage}'
    return 'dcl_' + semantic + (str(index) if index else '')


def format_number(value):
    if isinstance(value, bool):
        return 'true' if value else 'false'
    if isinstance(value, int):
        return str(value)
    return format(value, '.9g')


def disassemble(shader):
    lines = [shader.version]
    table = {}
    if shader.constants:
        lines.append('// CTAB: name\tregister_set\tindex\tcount')
    for constant in shader.constants:
        register_set = (REGISTER_SETS[constant.register_set] if constant.register_set < len(REGISTER_SETS)
                        else str(constant.register_set))
        lines.append(f'// {constant.name}\t{register_set}\t{constant.index}\t{constant.count}')
        for index in range(constant.index, constant.index + constant.count):
            table.setdefault((constant.register_set, index), []).append(constant.name)
    for inst in shader.instructions:
        line = '+' if inst.coissue else ''
        if inst.predicate is not None:
            line += f'({format_register(inst.predicate, shader)}) '
        line += declaration_name(inst, shader) if inst.declaration is not None else inst.name
        operands, registers = [], []
        if inst.dst is not None:
            line += DEST_SHIFTS[inst.dst.shift]
            line += ''.join(suffix for i, suffix in enumerate(('_sat', '_pp', '_centroid'))
                            if inst.dst.modifier & (1 << i))
            operands.append(format_register(inst.dst, shader, dest=True))
            registers.append(inst.dst)
        operands.extend(format_number(value) for value in inst.literals)
        operands.extend(format_register(reg, shader) for reg in inst.src)
        registers.extend(inst.src)
        if operands:
            line += ' ' + ', '.join(operands)
        names = dict.fromkeys(name for reg in registers
                              for name in table.get((CONSTANT_TYPES.get(reg.kind), reg.number), ()))
        if names:
            line += ' // ' + ', '.join(names)
        lines.append(line)
    return '\n'.join(lines) + '\n'


UNDEFINED = (None,) * 4
MAX_FLOAT = float.fromhex('0x1.fffffep127')
OUTPUT_TYPES = {4, 5, 6, 8, 9}
BINARY = {'add': operator.add, 'sub': operator.sub, 'mul': operator.mul, 'min': min, 'max': max,
          'slt': lambda a, b: float(a < b), 'sge': lambda a, b: float(a >= b)}
RELATIONS = dict(zip(COMPARISONS.values(), (operator.gt, operator.eq, operator.ge,
                                          operator.lt, operator.ne, operator.le)))
MATRICES = {'m4x4': (4, 4), 'm4x3': (4, 3), 'm3x4': (3, 4), 'm3x3': (3, 3), 'm3x2': (3, 2)}


def float32(value):
    return struct.unpack('<f', struct.pack('<f', value))[0]


def compare(inst, relation, read, i):
    return RELATIONS[relation](read(inst.src[0], i), read(inst.src[1], i))


def calculate(inst, read, targets, sample):
    """Compute only the lanes written, so unused source lanes may be undefined."""
    name = inst.name

    def get(operand, lane):
        return read(inst.src[operand], lane)

    def dot(dim):
        return sum(get(0, i) * get(1, i) for i in range(dim))

    if name in BINARY:
        return [BINARY[name](get(0, i), get(1, i)) for i in targets]
    if name == 'mov':
        return [get(0, i) for i in targets]
    if name == 'mova':
        return [int(math.copysign(math.floor(abs(get(0, i)) + .5), get(0, i))) for i in targets]
    if name == 'abs':
        return [abs(get(0, i)) for i in targets]
    if name == 'frc':
        return [get(0, i) - math.floor(get(0, i)) for i in targets]
    if name == 'mad':
        return [get(0, i) * get(1, i) + get(2, i) for i in targets]
    if name == 'lrp':
        return [get(0, i) * get(1, i) + (1 - get(0, i)) * get(2, i) for i in targets]
    if name == 'cmp':
        return [get(1 if get(0, i) >= 0 else 2, i) for i in targets]
    if name in ('dp3', 'dp4', 'dp2add'):
        result = dot({'dp3': 3, 'dp4': 4, 'dp2add': 2}[name])
        if name == 'dp2add':
            result += get(2, 0)
        return [result] * len(targets)
    if name in ('exp', 'log', 'rcp', 'rsq', 'pow'):
        value = get(0, 0)
        func = {'exp': lambda x: 2.0 ** x, 'log': lambda x: math.log2(abs(x)),
                'rcp': lambda x: 1.0 / x, 'rsq': lambda x: 1.0 / math.sqrt(abs(x)),
                'pow': lambda x: math.pow(abs(x), get(1, 0))}[name]
        return [func(value)] * len(targets)
    if name == 'nrm':
        length2 = sum(get(0, i) ** 2 for i in range(3))
        scale = 1 / math.sqrt(length2) if length2 else MAX_FLOAT
        return [get(0, i) * scale for i in targets]
    if name == 'crs':
        if 3 in targets:
            raise ShaderError('crs does not define .w')
        return [get(0, (i + 1) % 3) * get(1, (i + 2) % 3)
                - get(0, (i + 2) % 3) * get(1, (i + 1) % 3) for i in targets]
    if name == 'dst':
        lanes = (lambda: 1.0, lambda: get(0, 1) * get(1, 1), lambda: get(0, 2), lambda: get(1, 3))
        return [lanes[i]() for i in targets]
    if name in MATRICES:
        width, height = MATRICES[name]
        if any(i >= height for i in targets):
            raise ShaderError(f'{name} destination mask writes an undefined lane')
        return [sum(get(0, j) * read(inst.src[1], j, i) for j in range(width)) for i in targets]
    if name.startswith('setp_'):
        return [compare(inst, name[5:], read, i) for i in targets]
    if name in ('texld', 'texldp', 'texldb', 'texldl', 'texldd'):
        return sample(inst, targets)
    raise ShaderError(f'unsupported instruction {name}')


def scalars(reg, values):
    if len(values) == 1 and (reg.startswith('b') or reg in ('vFace', 'oFog', 'oPts', 'oDepth')):
        return tuple(values) * 4
    if len(values) != 4:
        raise ShaderError(f'{reg} requires four components')
    return tuple(values)


def evaluate(shader, consts, inputs, textures):
    if shader.major not in (2, 3):
        raise ShaderError(f'evaluation is unsupported for {shader.version}')
    regs = {name: tuple(float32(x) for x in scalars(name, val))
            for source in (consts, inputs) for name, val in source.items()}
    output = {}
    samplers = {}

    def key(reg, offset=0):
        if reg.relative is not None:
            addr = reg.relative
            if addr.kind not in (3, 15):
                raise ShaderError('unsupported relative address register')
            offset += int(read(addr, 0))
        if not offset:
            return register_name(reg, shader)
        index = reg.index + offset
        if not 0 <= index < 2048:
            raise ShaderError('relative register outside bank')
        return register_name(Register(reg.kind, index), shader)

    def read(reg, lane, offset=0):
        name = key(reg, offset)
        component = reg.swizzle[lane]
        value = regs.get(name, UNDEFINED)[component]
        if value is None:
            raise ShaderError(f'undefined {name}.{COMPONENTS[component]}')
        modifier = reg.modifier
        if modifier == 0:
            return value
        if modifier == 1:
            return -value
        if modifier == 11:
            return abs(value)
        if modifier == 12:
            return -abs(value)
        if modifier == 13 and reg.kind in (14, 19):
            return not value
        raise ShaderError(f'unsupported source modifier {SOURCE_MODS[modifier].format(name)}')

    def sample(inst, targets):
        coords, sampler, *gradients = inst.src
        if sampler.kind != 10 or sampler.relative is not None or sampler.modifier:
            raise ShaderError('unsupported texture sampler operand')
        name = key(sampler)
        if name not in textures:
            raise ShaderError(f'no constant colour supplied for {name}')
        dimension = samplers.get(name, 2)
        for i in range(dimension):
            read(coords, i)
            for gradient in gradients:
                read(gradient, i)
        if inst.name in ('texldl', 'texldb', 'texldp'):
            w = read(coords, 3)
            if inst.name == 'texldp' and not w:
                raise ShaderError('zero projective texture divisor')
        rgba = tuple(float32(x) for x in scalars(name, textures[name]))
        return [rgba[sampler.swizzle[i]] for i in targets]

    # Definitions have shader-local scope and override external constants.
    for inst in shader.instructions:
        if inst.name in ('def', 'defi', 'defb'):
            regs[key(inst.dst)] = scalars(key(inst.dst), inst.literals)
        elif inst.name == 'dcl' and inst.dst.kind == 10:
            texture_type = (inst.declaration >> 27) & 15
            if texture_type not in SAMPLER_TYPES:
                raise ShaderError(f'unsupported sampler declaration type {texture_type}')
            samplers[key(inst.dst)] = {1: 1, 2: 2, 3: 3, 4: 3}[texture_type]

    # Reject rather than approximate flow, derivatives, and other unimplemented effects.
    supported = set(BINARY) | set(MATRICES) | {
        'mov', 'mova', 'abs', 'frc', 'mad', 'lrp', 'cmp', 'dp3', 'dp4', 'dp2add', 'exp',
        'log', 'rcp', 'rsq', 'pow', 'nrm', 'crs', 'dst', 'texld', 'texldp', 'texldb', 'texldl', 'texldd',
        'def', 'defi', 'defb', 'dcl', 'nop',
    } | {'setp_' + comparison for comparison in RELATIONS}
    for inst in shader.instructions:
        try:
            if inst.name not in supported:
                raise ShaderError(f'unsupported instruction {inst.name}')
            if inst.name in ('def', 'defi', 'defb', 'dcl', 'nop'):
                continue
            dest = inst.dst
            if inst.coissue or dest.shift or dest.modifier & 4:
                raise ShaderError(f'unsupported destination controls on {inst.name}')
            if any(reg.kind == 16 for reg in (dest, *inst.src)):
                raise ShaderError('unsupported half-precision register')
            targets = [i for i in range(4) if dest.mask & (1 << i)]
            if dest.kind in (4, 9) and (dest.kind == 9 or dest.index in (1, 2)):
                targets = [0]
            if inst.predicate is not None:
                targets = [i for i in targets if read(inst.predicate, i)]
            if not targets:
                continue
            target = key(dest)
            result = list(regs.get(target, UNDEFINED))
            for i, value in zip(targets, calculate(inst, read, targets, sample)):
                if not math.isfinite(value):
                    raise ShaderError('non-finite result')
                if dest.modifier & 1:
                    value = min(1.0, max(0.0, value))
                result[i] = value if dest.kind in (3, 19) and inst.name in ('mova', *('setp_' + c for c in RELATIONS)) else float32(value)
            regs[target] = tuple(result)
            if dest.kind in OUTPUT_TYPES:
                output[target] = regs[target]
        except (ValueError, ArithmeticError) as exc:
            raise ShaderError(f'DWORD {inst.offset} ({inst.name}): {exc}') from exc
    return output


def shader_blob(value):
    while isinstance(value, list) and len(value) == 1:
        value = value[0]
    return value if isinstance(value, bytes) else None


def extract(file, directory):
    directory.mkdir(parents=True, exist_ok=True)
    pending, index = {}, {}

    def select(_, name):
        if name.rsplit('::', 1)[-1] in SHADERS:
            return {'pFunction': 'state', 'ppShader': 'state'}
        return {}

    try:
        for number, name, args, result in Calls(Stream(file)).events(select):
            if name is not None:
                kind = SHADERS.get(name.rsplit('::', 1)[-1])
                if kind is not None:
                    pending[number] = kind, args
                continue
            if number not in pending:
                continue
            kind, entered = pending.pop(number)
            if isinstance(result, int) and result & 0x80000000:
                continue
            merged = {**entered, **args}
            data = shader_blob(merged.get('pFunction'))
            returned = handle(merged.get('ppShader'))
            if data is None or not isinstance(returned, int):
                print(f'note: call {number}: missing {kind} bytecode or returned handle', file=sys.stderr)
                continue
            crc = f'{zlib.crc32(data):08x}'
            key = kind, crc
            if key in index:
                if number < index[key][0]:
                    _, _, version, count, _, _, names = index[key]
                    index[key] = (number, crc, version, count, kind, returned, names)
                continue
            try:
                shader = parse(data)
                if shader.kind != kind:
                    raise ShaderError(f'expected {kind}, found {shader.version}')
                assembly = disassemble(shader)
            except ShaderError as exc:
                print(f'note: call {number} ({kind}_{crc}): {exc}', file=sys.stderr)
                continue
            (directory / f'{kind}_{crc}.txt').write_text(assembly, encoding='utf-8')
            index[key] = (number, crc, shader.version, len(shader.instructions), kind, returned,
                          ','.join(c.name for c in shader.constants))
    except Truncated as exc:
        print(f'note: {exc}', file=sys.stderr)

    with (directory / 'index.tsv').open('w', encoding='utf-8', newline='') as out:
        out.write('crc32\tkind\tversion\tinstruction_count\tcreation_call\treturned_handle\tconstant_names\n')
        for number, crc, version, count, kind, returned, names in sorted(index.values()):
            names = names.replace('\t', '\\t').replace('\r', '\\r').replace('\n', '\\n')
            out.write(f'{crc}\t{kind}\t{version}\t{count}\t{number}\t{returned}\t{names}\n')


def assignments(args, pattern):
    result = {}
    for arg in args:
        key, separator, text = arg.partition('=')
        if not separator or not re.fullmatch(pattern, key) or key in result:
            raise ShaderError(f'invalid or repeated register assignment: {arg}')
        try:
            values = tuple(float(value) for value in text.split(','))
            if not all(math.isfinite(x) and math.isfinite(float32(x)) for x in values):
                raise ValueError
        except (ValueError, OverflowError) as exc:
            raise ShaderError(f'{key} requires finite numeric components') from exc
        result[key] = scalars(key, values)
    return result


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    dis = commands.add_parser('dis', help='print shader assembly and constants')
    dis.add_argument('file', type=Path)
    ext = commands.add_parser('extract', help='write disassembly and an index from a D3D9 trace')
    ext.add_argument('trace', type=Path)
    ext.add_argument('--out', required=True, type=Path)
    single = commands.add_parser('eval', help='evaluate one input; unspecified lanes are undefined')
    single.add_argument('file', type=Path)
    for name, metavar in (('const', 'c0=X,Y,Z,W'), ('in', 'v0=X,Y,Z,W'), ('tex', 's0=R,G,B,A')):
        single.add_argument('--' + name, action='append', default=[], metavar=metavar)
    args = parser.parse_args(argv)
    try:
        if args.command == 'extract':
            with args.trace.open('rb') as file:
                extract(file, args.out)
        else:
            shader = parse(args.file.read_bytes())
            if args.command == 'dis':
                print(disassemble(shader), end='')
            else:
                result = evaluate(shader, assignments(args.const, r'[cib]\d+'),
                                  assignments(getattr(args, 'in'), r'[vt]\d+|vPos|vFace'),
                                  assignments(args.tex, r's\d+'))
                for register, value in sorted(result.items()):
                    lanes = value[:1] if register in ('oDepth', 'oFog', 'oPts') else value
                    print(f'{register} = ' + ', '.join('undefined' if x is None else format_number(x) for x in lanes))
    except (OSError, ShaderError, TraceError) as exc:
        print(f'error: {exc}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
