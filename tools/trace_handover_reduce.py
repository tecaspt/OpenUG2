import json,math,numpy as np,sys
rows=[]
for line in sys.stdin:
 fr,groups,_=json.loads(line); clusters=[]
 for sh,k,n,mat,tex in groups:
  m=np.array(mat).reshape(4,4)
  try:p=np.linalg.solve(m[[0,1,3],:3],-m[[0,1,3],3])
  except np.linalg.LinAlgError:continue
  if np.linalg.norm(p-np.array([1689.7,-882.8,25.6]))>10:continue
  c=next((x for x in clusters if np.linalg.norm(x[0]-p)<.1),None)
  if c is None:c=[p,0,0,m,k,sh];clusters.append(c)
  c[1]+=n
  if n>c[2]:c[0],c[2],c[3],c[4],c[5]=p,n,m,k,sh
 if not clusters:continue
 p,count,n,m,k,sh=max(clusters,key=lambda c:c[1]); right=m[0,:3].copy(); up=m[1,:3].copy();forward=m[3,:3].copy();sx=np.linalg.norm(right);sy=np.linalg.norm(up);forward/=np.linalg.norm(forward);up/=sy;right/=sx
 a=np.dot(m[2,:3],forward);b=m[2,3]-a*m[3,3];near=-b/a;far=-b/(a-1) if abs(a-1)>1e-8 else float('inf')
 pitch=math.degrees(math.asin(forward[2])); rows.append((fr,p,count,m,k,sh,sx,sy,near,far,pitch,right,up,forward))

print("frame\tcall\tshader\tdraws\teye_x\teye_y\teye_z\tright_x\tright_y\tright_z\tup_x\tup_y\tup_z\tforward_x\tforward_y\tforward_z\tsx\tsy\tnear\tfar\tpitch_deg")
byframe={x[0]:x for x in rows}
for fr in range(2029,2461):
 if fr not in byframe:
  print(f"{fr}\tmissing");continue
 _,p,n,m,k,sh,sx,sy,near,far,pitch,r,u,f=byframe[fr]
 vals=[*p,*r,*u,*f,sx,sy,near,far,pitch]
 print(f"{fr}\t{k}\t{sh}\t{n}\t"+"\t".join(f"{v:.9g}" for v in vals))
