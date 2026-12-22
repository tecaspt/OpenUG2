#!/usr/bin/env python3
"""Query textures and material states in Direct3D 9 apitrace captures.

    python3 tools/trace_query.py textures capture.trace --out textures
    python3 tools/trace_query.py materials dumps --from 100 --to 200
    python3 tools/trace_query.py diff dumps --a 100:120 --b 121:140
    python3 tools/trace_query.py ui capture.trace --frame 100 --width 1280 --height 720

Only Python's standard library is used. The texture command streams the trace,
keeps level-0 images of live textures, and writes images only for textures used
by completed draws in the selected frame range. Frame bounds are inclusive.
"""

import argparse
from collections import deque
import csv
import gzip
import json
import math
from pathlib import Path
import struct
import sys
import zlib

import trace_frames as tf

STRUCT_POINTERS = frozenset(('pLockedRect', 'pRect', 'pSourceRect', 'pDestPoint'))


DXT1 = int.from_bytes(b'DXT1', 'little')
DXT3 = int.from_bytes(b'DXT3', 'little')
DXT5 = int.from_bytes(b'DXT5', 'little')
FORMATS = {
    21: ('D3DFMT_A8R8G8B8', 4), 22: ('D3DFMT_X8R8G8B8', 4),
    23: ('D3DFMT_R5G6B5', 2), 25: ('D3DFMT_A1R5G5B5', 2),
    26: ('D3DFMT_A4R4G4B4', 2), 28: ('D3DFMT_A8', 1), 50: ('D3DFMT_L8', 1),
    DXT1: ('D3DFMT_DXT1', 8), DXT3: ('D3DFMT_DXT3', 16), DXT5: ('D3DFMT_DXT5', 16),
}
MATERIAL_RS = ('ALPHABLENDENABLE', 'SRCBLEND', 'DESTBLEND', 'BLENDOP', 'ZENABLE',
               'ZWRITEENABLE', 'ALPHATESTENABLE', 'ALPHAREF', 'CULLMODE')
DRAW_FIELDS = dict.fromkeys(('PrimitiveType', 'PrimitiveCount', 'primCount',
                             'BaseVertexIndex', 'MinVertexIndex', 'NumVertices',
                             'startIndex', 'StartVertex'), 'state')



def handle(value):
    while isinstance(value, list) and len(value) == 1:
        value = value[0]
    return value if isinstance(value, int) and value else None


def failed(result):
    return isinstance(result, int) and (result & 0xffffffff) >= 0x80000000


def _expand(value, bits):
    return (value * 255 + (1 << bits) // 2) // ((1 << bits) - 1)


def _interpolate(a, b, numerator, denominator):
    return tuple((numerator * a[i] + (denominator - numerator) * b[i] + denominator // 2)
                 // denominator for i in range(3))


def _bc_block(block, format_id):
    alpha = [255] * 16
    if format_id == DXT3:
        bits = int.from_bytes(block[:8], 'little')
        alpha = [((bits >> (4 * i)) & 15) * 17 for i in range(16)]
    elif format_id == DXT5:
        alpha = [block[0], block[1]]
        if alpha[0] > alpha[1]:
            alpha += [((8 - i) * alpha[0] + (i - 1) * alpha[1] + 3) // 7
                      for i in range(2, 8)]
        else:
            alpha += [((6 - i) * alpha[0] + (i - 1) * alpha[1] + 2) // 5
                      for i in range(2, 6)] + [0, 255]
        bits = int.from_bytes(block[2:8], 'little')
        alpha = [alpha[(bits >> (3 * i)) & 7] for i in range(16)]
    c0, c1, indices = struct.unpack_from('<HHI', block, 0 if format_id == DXT1 else 8)
    colors = [(_expand((c0 >> 11) & 31, 5), _expand((c0 >> 5) & 63, 6), _expand(c0 & 31, 5)),
              (_expand((c1 >> 11) & 31, 5), _expand((c1 >> 5) & 63, 6), _expand(c1 & 31, 5))]
    opaque = format_id != DXT1 or c0 > c1
    if opaque:
        colors += [_interpolate(colors[0], colors[1], 2, 3),
                   _interpolate(colors[0], colors[1], 1, 3)]
    else:
        colors += [_interpolate(colors[0], colors[1], 1, 2), (0, 0, 0)]
    pixels = []
    for i in range(16):
        index = (indices >> (2 * i)) & 3
        rgb = colors[index]
        pixels.append((*rgb, 0 if format_id == DXT1 and not opaque and index == 3 else alpha[i]))
    return pixels


def decode_texture(format_id, width, height, data):
    """Return tightly packed RGBA bytes, or None for an unknown format/size."""
    if format_id not in FORMATS or width < 0 or height < 0:
        return None
    stride, rows = layout(format_id, width, height)
    if stride is None or len(data) != stride * rows:
        return None
    if format_id in (DXT1, DXT3, DXT5):
        output = bytearray(width * height * 4)
        for by in range(rows):
            for bx in range((width + 3) // 4):
                start = by * stride + bx * FORMATS[format_id][1]
                pixels = _bc_block(data[start:start + FORMATS[format_id][1]], format_id)
                for y in range(min(4, height - by * 4)):
                    for x in range(min(4, width - bx * 4)):
                        pos = ((by * 4 + y) * width + bx * 4 + x) * 4
                        output[pos:pos + 4] = bytes(pixels[y * 4 + x])
        return bytes(output)
    output = bytearray()
    for pos in range(0, len(data), FORMATS[format_id][1]):
        if format_id in (21, 22):
            b, g, r, a = data[pos:pos + 4]
            output.extend((r, g, b, 255 if format_id == 22 else a))
        elif format_id == 28:
            output.extend((0, 0, 0, data[pos]))
        elif format_id == 50:
            output.extend((data[pos], data[pos], data[pos], 255))
        else:
            value = int.from_bytes(data[pos:pos + 2], 'little')
            if format_id == 23:
                rgba = (_expand((value >> 11) & 31, 5), _expand((value >> 5) & 63, 6),
                        _expand(value & 31, 5), 255)
            elif format_id == 25:
                rgba = (_expand((value >> 10) & 31, 5), _expand((value >> 5) & 31, 5),
                        _expand(value & 31, 5), 255 if value & 0x8000 else 0)
            else:
                rgba = (_expand((value >> 8) & 15, 4), _expand((value >> 4) & 15, 4),
                        _expand(value & 15, 4), _expand((value >> 12) & 15, 4))
            output.extend(rgba)
    return bytes(output)


def layout(format_id, width, height):
    if format_id not in FORMATS:
        return None, None
    size = FORMATS[format_id][1]
    if format_id in (DXT1, DXT3, DXT5):
        return ((width + 3) // 4) * size, (height + 3) // 4
    return width * size, height


def png_bytes(width, height, rgba):
    def chunk(kind, data):
        return (struct.pack('>I', len(data)) + kind + data +
                struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff))
    raw = b''.join(b'\x00' + rgba[y * width * 4:(y + 1) * width * 4]
                   for y in range(height))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 6, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b''))


class Image:
    def __init__(self, width, height, levels, format_id, pool):
        self.width, self.height, self.levels = width, height, levels
        self.format, self.pool = format_id, pool
        self.stride, self.rows = layout(format_id, width, height)
        self.data = bytearray(self.stride * self.rows) if self.stride is not None else None
        self.written = False
        self.partial = False

    def write(self, data, x=0, y=0, width=None, height=None, pitch=None):
        if self.stride is None or self.data is None:
            return False
        width = self.width if width is None else width
        height = self.height if height is None else height
        stride, rows = layout(self.format, width, height)
        bx, by = (4, 4) if self.format in (DXT1, DXT3, DXT5) else (1, 1)
        if x < 0 or y < 0 or x % bx or y % by or x + width > self.width or y + height > self.height:
            self.partial = True
            return False
        # Edge rectangles cover the full compression block in D3D9's memory layout.
        if self.format in (DXT1, DXT3, DXT5):
            width = min(self.width, (x + width + 3) // 4 * 4) - x
            height = min(self.height, (y + height + 3) // 4 * 4) - y
            stride, rows = layout(self.format, width, height)
        pitch = stride if pitch is None else pitch
        if pitch < stride or pitch < 0 or len(data) < stride + max(0, rows - 1) * pitch:
            self.partial = True
            return False
        target = (y // by) * self.stride + (x // bx) * (self.stride // ((self.width + bx - 1) // bx))
        for row in range(rows):
            start = target + row * self.stride
            self.data[start:start + stride] = data[row * pitch:row * pitch + stride]
        self.written = True
        if width != self.width or height != self.height or x or y:
            self.partial = True
        return True


class TextureTracker:
    def __init__(self, first=0, last=None):
        self.first, self.last = first, last
        self.textures = {}
        self.surfaces = {}
        self.locks = {}
        self.bindings = {}
        self.used = {}
        self.frame = 0
        self.finished = -1

    def select(self, _, full_name):
        if not full_name or '::' not in full_name:
            return {'dest': 'state', 'src': True} if full_name == 'memcpy' else {}
        interface, name = full_name.split('::', 1)
        if name == 'memcpy':
            return {'dest': 'state', 'src': True}
        if interface == 'IDirect3DDevice9':
            if name == 'CreateTexture':
                return dict.fromkeys(('this', 'Width', 'Height', 'Levels', 'Format', 'Pool', 'ppTexture'), 'state')
            if name == 'CreateOffscreenPlainSurface':
                return dict.fromkeys(('this', 'Width', 'Height', 'Format', 'Pool', 'ppSurface'), 'state')
            if name in ('UpdateTexture', 'UpdateSurface', 'SetTexture'):
                return {key: 'state' for key in ('this', 'pSourceTexture', 'pDestinationTexture',
                        'pSourceSurface', 'pDestinationSurface', 'pSourceRect', 'pDestPoint', 'Stage', 'pTexture')}
            if name in tf.DRAWS:
                return {'this': 'state', **DRAW_FIELDS}
            return {}
        if name == 'GetSurfaceLevel':
            return {'this': 'state', 'Level': 'state', 'ppSurfaceLevel': 'state'}
        if name == 'LockRect':
            return {'this': 'state', 'Level': 'state', 'pRect': 'state', 'Flags': 'state', 'pLockedRect': 'state'}
        if name in ('UnlockRect', 'Release'):
            return {'this': 'state', 'Level': 'state'} if name == 'UnlockRect' else {'this': 'state'}
        return {}

    def apply(self, call, full_name, args, result):
        # Real captures record pointer-to-struct arguments as one-element arrays.
        args = {key: value[0] if key in STRUCT_POINTERS and isinstance(value, (list, tuple)) and len(value) == 1
                else value for key, value in args.items()}
        if not full_name or failed(result):
            return
        interface, name = full_name.split('::', 1) if '::' in full_name else ('', full_name)
        this = handle(args.get('this'))
        if name == 'CreateTexture':
            image = Image(args['Width'], args['Height'], args['Levels'], args['Format'], args['Pool'])
            target = handle(args.get('ppTexture'))
            if target is not None:
                self.textures[target] = image
        elif name == 'CreateOffscreenPlainSurface':
            target = handle(args.get('ppSurface'))
            if target is not None:
                self.surfaces[target] = Image(args['Width'], args['Height'], 1, args['Format'], args['Pool'])
        elif name == 'GetSurfaceLevel':
            source, target = self.textures.get(this), handle(args.get('ppSurfaceLevel'))
            if source is not None and target is not None:
                if args['Level'] == 0:
                    self.surfaces[target] = source
        elif name == 'LockRect':
            locked = args.get('pLockedRect')
            if not isinstance(locked, dict):
                return
            pointer = handle(locked.get('pBits'))
            image = self.textures.get(this) if interface == 'IDirect3DTexture9' else self.surfaces.get(this)
            if image is None or pointer is None or args.get('Level', 0) != 0:
                return
            rectangle = args.get('pRect')
            if isinstance(rectangle, dict):
                area = (rectangle['left'], rectangle['top'], rectangle['right'] - rectangle['left'],
                        rectangle['bottom'] - rectangle['top'])
            else:
                area = (0, 0, image.width, image.height)
            self.locks[pointer] = (this, interface, area, locked['Pitch'], image)
        elif name == 'memcpy':
            pointer = handle(args.get('dest'))
            lock = self.locks.get(pointer)
            if lock is not None and isinstance(args.get('src'), bytes):
                _, _, area, pitch, image = lock
                image.write(args['src'], *area, pitch=pitch)
        elif name == 'UnlockRect':
            self.locks = {key: value for key, value in self.locks.items() if value[0] != this}
        elif name == 'UpdateTexture':
            source, destination = self.textures.get(handle(args.get('pSourceTexture'))), self.textures.get(handle(args.get('pDestinationTexture')))
            self.copy(source, destination)
        elif name == 'UpdateSurface':
            source = self.surfaces.get(handle(args.get('pSourceSurface')))
            destination = self.surfaces.get(handle(args.get('pDestinationSurface')))
            source_rect, point = args.get('pSourceRect'), args.get('pDestPoint')
            x = point.get('x', 0) if isinstance(point, dict) else 0
            y = point.get('y', 0) if isinstance(point, dict) else 0
            if isinstance(source_rect, dict):
                sx, sy = source_rect['left'], source_rect['top']
                width, height = source_rect['right'] - sx, source_rect['bottom'] - sy
            elif source is not None:
                sx = sy = 0
                width, height = source.width, source.height
            else:
                return
            self.copy(source, destination, sx, sy, x, y, width, height)
        elif name == 'SetTexture':
            self.bindings[args['Stage']] = handle(args.get('pTexture'))
        elif name == 'Release' and result == 0:   # the return value is the remaining reference count
            self.textures.pop(this, None)
            self.surfaces.pop(this, None)
        elif name in tf.DRAWS:
            if self.frame < self.first or (self.last is not None and self.frame > self.last):
                return
            for texture in self.bindings.values():
                if texture is None or texture not in self.textures:
                    continue
                record = self.used.setdefault(texture, [call, 0, self.frame, self.textures[texture]])
                record[1] += 1

    def copy(self, source, destination, sx=0, sy=0, dx=0, dy=0, width=None, height=None):
        if source is None or destination is None or source.data is None or destination.data is None:
            return
        if source.format != destination.format:
            destination.partial = True
            return
        width = source.width if width is None else width
        height = source.height if height is None else height
        if (sx, sy, dx, dy) == (0, 0, 0, 0) and width == source.width == destination.width and height == source.height == destination.height:
            destination.data[:] = source.data
            destination.written, destination.partial = source.written, source.partial
            return
        stride, rows = layout(source.format, width, height)
        if stride is None or source.stride is None:
            return
        unit = FORMATS[source.format][1]
        if source.format in (DXT1, DXT3, DXT5):
            sx, sy, dx, dy = sx // 4, sy // 4, dx // 4, dy // 4
            source_width = (source.width + 3) // 4
            destination_width = (destination.width + 3) // 4
        else:
            source_width, destination_width = source.width, destination.width
        if min(sx, sy, dx, dy) < 0 or sx * unit + stride > source.stride or dx * unit + stride > destination.stride:
            destination.partial = True
            return
        if sy + rows > source.rows or dy + rows > destination.rows:
            destination.partial = True
            return
        for row in range(rows):
            data = source.data[(sy + row) * source.stride + sx * unit:
                               (sy + row) * source.stride + sx * unit + stride]
            start = (dy + row) * destination.stride + dx * unit
            destination.data[start:start + stride] = data
        destination.written = source.written
        destination.partial = True

    def export(self, directory, first, last):
        directory.mkdir(parents=True, exist_ok=True)
        with (directory / 'index.tsv').open('w', newline='', encoding='utf-8') as output:
            writer = csv.writer(output, delimiter='\t', lineterminator='\n')
            writer.writerow(('handle', 'width', 'height', 'format', 'pool', 'levels',
                             'first_call', 'draws', 'png', 'status'))
            for texture, (first_call, draws, frame, image) in sorted(self.used.items(), key=lambda item: item[1][0]):
                if frame > self.finished:
                    continue
                name = FORMATS.get(image.format, (str(image.format),))[0]
                filename, status = '', 'unsupported_format'
                if image.data is not None:
                    rgba = decode_texture(image.format, image.width, image.height, image.data)
                    if rgba is not None and image.width and image.height:
                        filename = f'tex_{texture}.png'
                        (directory / filename).write_bytes(png_bytes(image.width, image.height, rgba))
                        status = 'partial' if image.partial else ('ok' if image.written else 'contents_not_recorded')
                    else:
                        status = 'empty_image' if not image.width or not image.height else 'invalid_contents'
                writer.writerow((texture, image.width, image.height, name, image.pool, image.levels,
                                 first_call, draws, filename, status))


def track_trace(file, tracker, last):
    pending, queue = {}, deque()
    for number, name, args, result in tf.Calls(tf.Stream(file)).events(tracker.select):
        if name is not None:
            if name in tf.PRESENT or tracker.select(number, name):
                item = [number, name, args, None, False]
                pending[number] = item
                queue.append(item)
            continue
        item = pending.pop(number, None)
        if item is None:
            continue
        item[2].update(args)
        item[3:] = result, True
        while queue and queue[0][4]:
            call, name, args, result, _ = queue.popleft()
            if name in tf.PRESENT:
                tracker.finished = tracker.frame
                if tracker.frame == last:
                    return
                tracker.frame += 1
            else:
                tracker.apply(call, name, args, result)


def textures(file, directory, first, last):
    tracker = TextureTracker(first, last)
    try:
        track_trace(file, tracker, last)
    except tf.Truncated as exc:
        print(f'warning: {exc}; exporting completed draws only', file=sys.stderr)
    tracker.export(directory, first, last)


UI_FIELDS = ('call', 'x', 'y', 'w', 'h', 'rotated', 'color', 'same_color',
             'texture', 'texture_size', 'u0', 'v0', 'u1', 'v1', 'SRCBLEND', 'DESTBLEND')
UI_VERTEX = struct.Struct('<3fI2f8x')
UI_DRAW = 'IDirect3DDevice9::DrawPrimitiveUP'
UI_STATE = 'IDirect3DDevice9::SetRenderState'
UI_TEXTURE = 'IDirect3DDevice9::SetTexture'
UI_BLEND_PAIRS = {(2, 1), (5, 6), (5, 2), (7, 2)}


class UITracker(TextureTracker):
    def __init__(self, frame, width, height, preview):
        super().__init__()
        self.target = frame
        self.width, self.height = width, height
        self.pixels = bytearray(width * height * 4) if preview else None
        self.devices = {}
        self.rows = []

    def select(self, call, name):
        if name == UI_DRAW:
            return dict.fromkeys(('this', 'PrimitiveType', 'PrimitiveCount',
                                  'pVertexStreamZeroData', 'VertexStreamZeroStride'), 'state')
        if name == UI_STATE:
            return dict.fromkeys(('this', 'State', 'Value'), 'state')
        if name and name.rsplit('::', 1)[-1] in tf.DRAWS:
            return {}
        return super().select(call, name)

    def apply(self, call, name, args, result):
        if name not in (UI_STATE, UI_TEXTURE, UI_DRAW):
            super().apply(call, name, args, result)
            return
        if failed(result):
            return
        state = self.devices.setdefault(handle(args.get('this')), {})
        if name == UI_STATE:
            state[args['State']] = args['Value']
        elif name == UI_TEXTURE:
            if args['Stage'] == 0:
                state['texture'] = handle(args.get('pTexture'))
        elif self.frame == self.target and (args.get('PrimitiveType'), args.get('PrimitiveCount'),
                args.get('VertexStreamZeroStride')) == (6, 2, UI_VERTEX.size):
            data = args.get('pVertexStreamZeroData')
            if isinstance(data, bytes) and len(data) >= 4 * UI_VERTEX.size:
                self.draw(call, tuple(UI_VERTEX.unpack_from(data, i * UI_VERTEX.size) for i in range(4)), state)

    def draw(self, call, vertices, state):
        if not all(math.isfinite(value) for x, y, _, _, u, v in vertices for value in (x, y, u, v)):
            print(f'warning: call {call}: non-finite vertex coordinates; quad skipped', file=sys.stderr)
            return
        width, height = self.width, self.height
        points = [((x + 1) * width / 2, (1 - y) * height / 2) for x, y, *_ in vertices]
        xs, ys = zip(*points)
        left, right, top, bottom = min(xs), max(xs), min(ys), max(ys)
        rotated = any(abs(x1 - x2) > 1e-4 and abs(y1 - y2) > 1e-4
                      for (x1, y1), (x2, y2) in zip(points, points[1:] + points[:1]))
        colors = [vertex[3] for vertex in vertices]
        us, vs = zip(*((vertex[4], vertex[5]) for vertex in vertices))
        texture = state.get('texture')
        image = self.textures.get(texture)
        size = f'{image.width}x{image.height}' if image is not None else ''
        source, dest = state.get(19, 2), state.get(20, 1)
        self.rows.append((call, left, top, right - left, bottom - top, int(rotated), f'{colors[0]:08X}',
                          int(len(set(colors)) == 1), texture, size, min(us), min(vs), max(us), max(vs),
                          source, dest))
        if self.pixels is None:
            return
        # Rasterize now, while these are still the contents bound at this draw.
        if image is None or not image.written or image.partial or not image.width or not image.height:
            print(f'warning: call {call}: texture {texture} contents unknown; quad skipped', file=sys.stderr)
            return
        if state.get(27) == 0:  # Explicit ALPHABLENDENABLE = false.
            source, dest = 2, 1
        if (source, dest) not in UI_BLEND_PAIRS:
            print(f'warning: call {call}: blend factors {source}/{dest} unsupported; quad skipped', file=sys.stderr)
            return
        rgba = decode_texture(image.format, image.width, image.height, image.data)
        if rgba is None:
            print(f'warning: call {call}: texture {texture} contents unknown; quad skipped', file=sys.stderr)
            return
        attrs = [(u, v, *((color >> shift) & 255 for shift in (16, 8, 0, 24)))
                 for _, _, _, color, u, v in vertices]
        triangles = [ui_triangle(points, attrs, i, j) for i, j in ((1, 2), (2, 3))]
        for y in range(max(0, math.floor(top)), min(height, math.ceil(bottom))):
            for x in range(max(0, math.floor(left)), min(width, math.ceil(right))):
                for triangle in triangles:
                    values = triangle(x + 0.5, y + 0.5) if triangle else None
                    if values is not None:
                        break
                if values is None:
                    continue
                u, v, *color = values
                tx = max(0, min(image.width - 1, int(u * image.width)))
                ty = max(0, min(image.height - 1, int(v * image.height)))
                start = (ty * image.width + tx) * 4
                pixel = (y * width + x) * 4
                ui_blend(self.pixels, pixel, rgba[start:start + 4], color, source, dest)


def ui_triangle(points, attrs, i, j):
    x0, y0 = points[0]
    ex, ey = points[i][0] - x0, points[i][1] - y0
    fx, fy = points[j][0] - x0, points[j][1] - y0
    determinant = ex * fy - ey * fx
    if not determinant:
        return None
    attributes = [(a, b - a, c - a) for a, b, c in zip(attrs[0], attrs[i], attrs[j])]

    def sample(x, y):
        x, y = x - x0, y - y0
        along, across = (x * fy - y * fx) / determinant, (ex * y - ey * x) / determinant
        if min(along, across) >= -1e-9 and along + across <= 1 + 1e-9:
            return tuple(a + along * b + across * c for a, b, c in attributes)

    return sample


def ui_blend(pixels, offset, texel, color, source, dest):
    rgba = [min(255, max(0, texel[i] * color[i] * (1 if i == 3 else 2) / 255))
            for i in range(4)]
    alpha = rgba[3] / 255
    sf = alpha if source == 5 else pixels[offset + 3] / 255 if source == 7 else 1
    df = 1 - alpha if dest == 6 else int(dest == 2)
    for i in range(4):
        pixels[offset + i] = min(255, int(rgba[i] * sf + pixels[offset + i] * df + 0.5))


def ui(file, frame, width, height, out=None, png=None):
    if frame < 0 or width <= 0 or height <= 0:
        raise ValueError('frame must be nonnegative and width/height must be positive')
    tracker = UITracker(frame, width, height, png is not None)
    try:
        track_trace(file, tracker, frame)
    except tf.Truncated as exc:
        print(f'warning: {exc}; using completed draws only', file=sys.stderr)
    output = out.open('w', newline='', encoding='utf-8') if out else sys.stdout
    try:
        writer = csv.writer(output, delimiter='\t', lineterminator='\n')
        writer.writerow(UI_FIELDS)
        for row in tracker.rows:
            writer.writerow(format(value, '.6g') if isinstance(value, float) else value for value in row)
    finally:
        if out:
            output.close()
    if png:
        png.write_bytes(png_bytes(width, height, tracker.pixels))


def read_draws(directory, first=None, last=None):
    directory = Path(directory)
    for path in sorted(directory.glob('frame_*.jsonl.gz')):
        try:
            frame = int(path.stem.split('_')[1].split('.')[0])
        except (IndexError, ValueError):
            continue
        if (first is not None and frame < first) or (last is not None and frame > last):
            continue
        with gzip.open(path, 'rt', encoding='utf-8') as lines:
            for line in lines:
                row = json.loads(line)
                if row.get('type') == 'draw':
                    yield frame, row


def material_key(draw):
    textures = tuple(sorted(handle(value) for value in draw.get('tex', {}).values() if handle(value) is not None))
    states = []
    render = draw.get('rs', {})
    for name in MATERIAL_RS:
        value = render.get('D3DRS_' + name, render.get(name))
        states.append(value)
    return draw.get('vs'), draw.get('ps'), textures, tuple(states)


def collect(directory, first=None, last=None):
    groups = {}
    for _, draw in read_draws(directory, first, last):
        key = material_key(draw)
        group = groups.setdefault(key, [0, draw['call']])
        group[0] += 1
    return groups


def write_materials(groups, output, label=None):
    writer = csv.writer(output, delimiter='\t', lineterminator='\n')
    heading = ['vs', 'ps', 'textures', *MATERIAL_RS, 'draws', 'first_call']
    writer.writerow((['range'] if label is not None else []) + heading)
    for key, (count, first_call) in sorted(groups.items(), key=lambda item: item[1][1]):
        vs, ps, textures, states = key
        row = [vs if vs is not None else '', ps if ps is not None else '',
               ','.join(str(value) for value in textures), *['' if value is None else value for value in states],
               count, first_call]
        writer.writerow(([label] if label is not None else []) + row)


def materials(directory, first, last, output):
    write_materials(collect(directory, first, last), output)


def parse_range(value):
    try:
        first, last = value.split(':', 1)
        return int(first), int(last)
    except ValueError:
        raise argparse.ArgumentTypeError('range must be FIRST:LAST')


def diff(directory, range_a, range_b, output):
    a, b = collect(directory, *range_a), collect(directory, *range_b)
    only_a = {key: value for key, value in a.items() if key not in b}
    only_b = {key: value for key, value in b.items() if key not in a}
    write_materials(only_a, output, 'only_a')
    write_materials(only_b, output, 'only_b')


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    texture_parser = commands.add_parser('textures')
    texture_parser.add_argument('trace', type=argparse.FileType('rb'))
    texture_parser.add_argument('--out', required=True, type=Path)
    texture_parser.add_argument('--from', dest='first', type=int, default=0)
    texture_parser.add_argument('--to', dest='last', type=int)
    material_parser = commands.add_parser('materials')
    material_parser.add_argument('dumpdir', type=Path)
    material_parser.add_argument('--from', dest='first', type=int, default=0)
    material_parser.add_argument('--to', dest='last', type=int)
    diff_parser = commands.add_parser('diff')
    diff_parser.add_argument('dumpdir', type=Path)
    diff_parser.add_argument('--a', required=True, type=parse_range)
    diff_parser.add_argument('--b', required=True, type=parse_range)
    ui_parser = commands.add_parser('ui')
    ui_parser.add_argument('trace', type=argparse.FileType('rb'))
    ui_parser.add_argument('--frame', type=int, required=True)
    ui_parser.add_argument('--width', type=int, required=True)
    ui_parser.add_argument('--height', type=int, required=True)
    ui_parser.add_argument('--out', type=Path)
    ui_parser.add_argument('--png', type=Path)
    args = parser.parse_args(argv)
    try:
        if args.command == 'textures':
            textures(args.trace, args.out, args.first, args.last)
        elif args.command == 'materials':
            materials(args.dumpdir, args.first, args.last, sys.stdout)
        elif args.command == 'ui':
            ui(args.trace, args.frame, args.width, args.height, args.out, args.png)
        else:
            diff(args.dumpdir, args.a, args.b, sys.stdout)
    except (tf.TraceError, OSError, ValueError, KeyError) as exc:
        print(f'error: {exc}', file=sys.stderr)
        return 1
    finally:
        if args.command in ('textures', 'ui'):
            args.trace.close()
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
