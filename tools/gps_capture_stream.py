"""Stream raw apitrace from stdin to pose CSV.

Usage: unsnap CAPTURE | python3 -I tools/gps_capture_stream.py TRACE_TOOLS_DIR
TRACE_TOOLS_DIR must contain the existing atrace.py reader.
Missing car transforms are omitted; empty headings mean no arrow was recovered.
"""
import sys,hashlib,collections,math,csv
import numpy as np
if len(sys.argv) != 2:
    sys.exit('usage: gps_capture_stream.py TRACE_TOOLS_DIR < raw-trace > poses.csv')
sys.path.insert(0,sys.argv[1])
from atrace import R

def pid(p): return p[0] if isinstance(p,list) else (p[1] if isinstance(p,tuple) else p)
sh={}; st={}; vs=None; rt=None; frame=0; targets={}; out=csv.writer(sys.stdout);out.writerow(['frame','x','y','z','retail_arrow_deg'])
def flush():
 global targets
 if not targets:return
 t=max(targets.values(),key=lambda x:sum(v[0] for v in x['roads'].values()))
 if not t['roads'] or not t['cars']:return
 try:
  road=np.array(max(t['roads'].values(),key=lambda x:x[0])[1]); car=np.array(t['cars'][0]); pos=np.linalg.inv(road)@car; pos=pos[:3,3]/pos[3,3]
  if not np.all(np.isfinite(pos)) or max(abs(pos))>10000:return
  heading=''
  if t['arrow'] and t['vps']:
   for k,_ in t['vps'].most_common():
    m=np.array(k).reshape(3,3)
    if abs(np.linalg.det(m))>.1:break
   else: m=None
   if m is not None:
    w=np.linalg.solve(m,np.array(t['arrow'])); fw=-w[:,2]; heading=round(math.degrees(math.atan2(fw[1],fw[0])),2)
  out.writerow([frame,*[round(x,2) for x in pos],heading])
 except (np.linalg.LinAlgError,ValueError,KeyError,IndexError,ZeroDivisionError):pass

def target():return targets.setdefault(rt,{'roads':{},'cars':[],'vps':collections.Counter(),'arrow':None})
for k,nm,a,r in R(sys.stdin.buffer).calls():
 m=nm.split('::')[-1]
 if m=='CreateVertexShader':
  b=a.get('pFunction'); b=b[1] if isinstance(b,tuple) else b''; sh[pid(a.get('ppShader'))]=hashlib.md5(b).hexdigest()[:8]
 elif m=='SetVertexShader':vs=sh.get(a['pShader'])
 elif m=='SetVertexShaderConstantF':
  v=a['pConstantData']; s=a['StartRegister']
  for i in range(a['Vector4fCount']):st[s+i]=v[i*4:i*4+4]
 elif m=='SetRenderTarget':rt=pid(a.get('pRenderTarget'))
 elif m.startswith('Draw'):
  try:
   if vs in ('f18a832e','6677a798'):
    t=target();key=tuple(round(st[i][3],1) for i in (0,1,3));d=t['roads'];d.setdefault(key,[0,[st[i][:] for i in (0,1,2,3)]])[0]+=1
   elif vs=='6f08f45c':target()['vps'][tuple(round(x,3) for i in (0,1,3) for x in st[i][:3])]+=1
   elif vs=='216c74b1' and 5.5<st[13][3]<7.0:
    t=target()
    if not t['cars']:t['cars'].append([st[i][:] for i in (10,11,12,13)])
   elif vs=='ba242e68' and abs(st[6][3]-7.7235)<.01 and abs(st[5][3]+2.4909)<.01:target()['arrow']=[st[i][:3] for i in (0,1,3)]
  except (KeyError,IndexError):pass
 elif m=='Present':
  flush();frame+=1;targets={}
  if frame%1000==0:print('frame',frame,file=sys.stderr,flush=True)
flush();print('frames',frame,file=sys.stderr)
