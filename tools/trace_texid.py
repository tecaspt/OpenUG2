#!/usr/bin/env python3
"""Stream unsnap output; emit texture lifetimes and complete level-0 uploads as TSV.

Usage: unsnap TRACE | python3 -I texid.py OUTPUT
Or, from the repository: trace_texid.py ATRACEDIR OUTPUT
Only complete full-surface locks are hashed. Padded rows are normalized to tight
D3D layout; partial writes and unsupported formats are reported without hashes.
"""
import collections, csv, hashlib, os, sys
if len(sys.argv) not in (2, 3):
    sys.exit("usage: texid.py [ATRACEDIR] OUTPUT")
sys.path.insert(0, sys.argv[1] if len(sys.argv) == 3 else os.path.dirname(os.path.abspath(__file__)))
from atrace import R

def ptr(x):
    while isinstance(x, list) and len(x) == 1: x = x[0]
    return x[1] if isinstance(x, tuple) and x[0] == 'ptr' else x

def layout(fmt, w, h):
    if fmt in ('D3DFMT_DXT1', 'D3DFMT_DXT3', 'D3DFMT_DXT5'):
        return ((w+3)//4)*(8 if fmt.endswith('1') else 16), (h+3)//4
    bpp = {'D3DFMT_A8R8G8B8':4, 'D3DFMT_X8R8G8B8':4, 'D3DFMT_R5G6B5':2, 'D3DFMT_A8':1, 'D3DFMT_P8':1}.get(fmt)
    return (w*bpp, h) if bpp else (0, 0)

out = csv.writer(open(sys.argv[-1], 'w', newline=''), delimiter='\t', lineterminator='\n')
out.writerow(['handle','generation','create_call','upload_call','frame','width','height','format','levels','md5','status'])
textures, active, gens = {}, {}, collections.Counter()
frameout = csv.writer(open(sys.argv[-1] + '.frames.tsv', 'w', newline=''), delimiter='\t', lineterminator='\n')
frameout.writerow(['frame','handle','generation','draws'])
bound0 = None
frame_draws = collections.Counter()
frame = 0
counts = collections.Counter()

def emit(t, call, digest, status):
    out.writerow([t['id'],t['gen'],t['call'],call,frame,t['w'],t['h'],t['fmt'],t['levels'],digest,status])

for call, name, a, ret in R(sys.stdin.buffer).calls():
    method = name.split('::')[-1]
    if method in ('UpdateSurface', 'UpdateTexture') or (method == 'LockRect' and 'IDirect3DSurface9' in name): counts[name] += 1
    if method == 'CreateTexture' and ret == 'D3D_OK':
        handle = ptr(a.get('ppTexture'))
        if handle is None: continue
        gens[handle] += 1
        t = dict(id=handle, gen=gens[handle], call=call, w=a['Width'], h=a['Height'], fmt=a['Format'], levels=a['Levels'])
        textures[handle] = t
        emit(t, '', '', 'created')
    elif method == 'LockRect' and 'IDirect3DTexture9' in name and ret == 'D3D_OK' and a.get('Level') == 0:
        handle = ptr(a.get('this')); t = textures.get(handle); locked = a.get('pLockedRect')
        if t and isinstance(locked, list) and locked:
            info = locked[0]; base = ptr(info.get('pBits')); pitch = info.get('Pitch', 0)
            row, rows = layout(t['fmt'], t['w'], t['h'])
            if isinstance(base,int) and row and pitch >= row and a.get('pRect') is None:
                active[handle] = dict(t=t, base=base, pitch=pitch, row=row, rows=rows, chunks=[])
            else:
                emit(t, call, '', 'partial_or_unsupported_lock')
    elif name == 'memcpy' and isinstance(a.get('src'), tuple) and a['src'][0] == 'blob':
        dst = ptr(a.get('dest')); data = a['src'][1]
        if isinstance(dst,int):
            for lock in active.values():
                offset = dst - lock['base']; size = lock['pitch'] * lock['rows']
                if 0 <= offset and offset + len(data) <= size: lock['chunks'].append((offset,data))
    elif method == 'UnlockRect' and 'IDirect3DTexture9' in name and a.get('Level') == 0:
        lock = active.pop(ptr(a.get('this')),None)
        if lock:
            size = lock['pitch'] * lock['rows']; buf = bytearray(size); mask = bytearray(size)
            for off, data in lock['chunks']:
                buf[off:off+len(data)] = data; mask[off:off+len(data)] = b'\1'*len(data)
            row, pitch = lock['row'], lock['pitch']
            if all(all(mask[y*pitch:y*pitch+row]) for y in range(lock['rows'])):
                digest=hashlib.md5(); [digest.update(buf[y*pitch:y*pitch+row]) for y in range(lock['rows'])]
                emit(lock['t'],call,digest.hexdigest(),'upload')
            else: emit(lock['t'],call,'','incomplete')
    elif method == 'SetTexture' and a.get('Stage') == 0:
        bound0 = ptr(a.get('pTexture')) if a.get('pTexture') else None
    elif method.startswith('Draw') and bound0 in textures:
        frame_draws[(bound0, textures[bound0]['gen'])] += 1
    elif method == 'Present':
        for (handle, gen), n in frame_draws.items(): frameout.writerow((frame,handle,gen,n))
        frame_draws.clear()
        frame += 1
        if frame % 500 == 0: print('frames',frame, file=sys.stderr,flush=True)
for (handle, gen), n in frame_draws.items(): frameout.writerow((frame,handle,gen,n))
print('other upload calls:',dict(counts),file=sys.stderr)
