import sys,hashlib,json,collections
sys.path.insert(0,sys.argv[1])
from atrace import R
fr=0;ps={};vs={};cps=cvs=None;vsc={};tex={}; groups={}; transforms={}
for k,nm,a,r in R(sys.stdin.buffer).calls():
 m=nm.split('::')[-1]
 if m in ('CreatePixelShader','CreateVertexShader'):
  b=a.get('pFunction');b=b[1] if isinstance(b,tuple) else b'';p=a.get('ppShader');p=p[0] if isinstance(p,list) else p
  (ps if m=='CreatePixelShader' else vs)[p]=hashlib.md5(b).hexdigest()[:8]
 elif m=='SetPixelShader':cps=ps.get(a['pShader'])
 elif m=='SetVertexShader':cvs=vs.get(a['pShader'])
 elif m=='SetTexture':tex[a['Stage']]=a['pTexture']
 elif m=='SetVertexShaderConstantF':
  v=a['pConstantData'];s=a['StartRegister']
  for i in range(a['Vector4fCount']):
   if s+i<4:vsc[s+i]=v[i*4:i*4+4]
 elif m=='SetTransform':
  if 2029<=fr<=2460:transforms[str(a.get('State'))]=a.get('pMatrix')
 elif m=='Present':
  if groups or transforms:print(json.dumps([fr,list(groups.values()),transforms],separators=(',',':')),flush=True)
  fr+=1;groups={};transforms={}
  if fr>2460:break
 elif 2029<=fr<=2460 and m.startswith('Draw') and cps in ('e41a79a8','c72ddf95') and cvs in ('ba242e68','7c14cddd','6f08f45c') and all(i in vsc for i in range(4)):
  mat=tuple(z for i in range(4) for z in vsc[i]); key=(cvs,mat)
  if key not in groups:groups[key]=[cvs,k,0,mat,tex.get(0)]
  groups[key][2]+=1
