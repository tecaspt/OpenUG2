#!/usr/bin/env python3
"""Join trace uploads to asset hashes; retain all ambiguous names and lifetimes."""
import collections, csv, sys

def rows(path):
    with open(path, newline='') as f: return list(csv.DictReader(f, delimiter='\t'))
assets=collections.defaultdict(list)
for a in rows(sys.argv[1]): assets[(a['width'],a['height'],a['format'],a['md5'])].append(a)
traces=rows(sys.argv[2]); matched=0; uploads=0
out=csv.writer(open(sys.argv[3],'w',newline=''),delimiter='\t',lineterminator='\n')
out.writerow(['handle','generation','create_call','upload_call','frame','width','height','format','levels','md5','name','key','path'])
for t in traces:
    if t['status']!='upload': continue
    uploads+=1; hits=assets.get((t['width'],t['height'],t['format'],t['md5']),[])
    if hits: matched+=1
    for a in hits or [dict(name='',key='',path='')]:
        out.writerow([t[k] for k in ('handle','generation','create_call','upload_call','frame','width','height','format','levels','md5')]+[a['name'],a['key'],a['path']])
print(f'{matched}/{uploads} uploads matched ({100*matched/uploads if uploads else 0:.1f}%)', file=sys.stderr)
