# Per-frame GPS arrow world orientation from SPEED2.5 index (rotation only).
# Usage: python3 -I tools/gps_capture_reconstruct.py FIRST LAST [STEP]  (needs re-tools/trace/idx5)
import sys,json,gzip,math
import os; IDX=os.environ.get('TRACE_IDX','re-tools/trace/idx5'); MAIN=1324448; ARROW=None
def rows(st,a): return [st[a][:3],st[a+1][:3],st[a+2][:3]]
def mtv(R,v): return [sum(R[i][j]*v[i] for i in range(3)) for j in range(3)]  # R^T v
def mv(R,v): return [sum(R[i][j]*v[j] for j in range(3)) for i in range(3)]
def mm_t(A,B): # A^T B
    return [[sum(A[k][i]*B[k][j] for k in range(3)) for j in range(3)] for i in range(3)]
f0,f1=int(sys.argv[1]),int(sys.argv[2]); step=int(sys.argv[3]) if len(sys.argv)>3 else 1
for f in range(f0,f1+1,step):
    roads={}; road=None; vps={}; st={}; rt=None; V=None; arrow=None; cars=[]
    for l in gzip.open(f'{IDX}/frame_{f:05d}.jsonl.gz','rt'):
        r=json.loads(l)
        if r['type']=='state': st={int(k):v for k,v in r['vsc'].items()}
        elif r['type']=='rt': rt=r['rt']
        elif r['type']=='draw':
            for k,v in (r.get('dvsc') or {}).items(): st[int(k)]=v
            if rt!=MAIN: continue
            if r['vs'] in ('f18a832e','6677a798'):
                k2=tuple(round(st[a][3],1) for a in (0,1,3)); roads.setdefault(k2,[0,[st[a][:] for a in (0,1,2,3)]])[0]+=1
            if r['vs']=='6f08f45c':
                key=tuple(round(x,3) for a in (0,1,3) for x in st[a][:3]); vps[key]=vps.get(key,0)+1; V=1
            elif r['vs']=='216c74b1' and 13 in st and 5.5<st[13][3]<7.0 and not cars:
                cars.append(([st[10][:3],st[11][:3],st[13][:3]],None,[st[a][:] for a in (10,11,12,13)]))
            elif r['vs']=='ba242e68' and V:
                t=(r.get('tex') or {}).get('0')
                MV=[st[0][:3],st[1][:3],st[3][:3]]; org=(st[4][3],st[5][3],st[6][3])
                if abs(org[2]-7.7235)<0.01 and abs(org[1]+2.4909)<0.01: arrow=(MV,V); arrowfull=[st[a][:] for a in (0,1,2,3)]
    if roads: road=max(roads.values(),key=lambda x:x[0])[1]
    if not arrow:
        if road:
            import numpy as np; R=np.array(road); e=np.linalg.solve(R[[0,1,3],:3],-R[[0,1,3],3]); print(f,'noarrow',*(round(x,1) for x in e))
        else: print(f,'noarrow')
        continue
    import numpy as np
    ks=[k for k in sorted(vps,key=vps.get,reverse=True) if abs(np.linalg.det(np.array(k).reshape(3,3)))>0.1]; Mvp=np.array(ks[0]).reshape(3,3)
    inv=np.linalg.inv(Mvp)
    MV,_=arrow; W=(inv@np.array(MV)).tolist()
    Vr=None
    fw=mv(W,[0,0,-1]); up=mv(W,[0,1,0])
    cam=(inv@np.array([0,0,1.0])); cam=(cam/np.linalg.norm(cam)).tolist()
    out=[f,round(math.degrees(math.atan2(fw[1],fw[0])),2),round(math.degrees(math.asin(max(-1,min(1,fw[2])))),2),
         round(math.degrees(math.atan2(cam[1],cam[0])),2),round(math.degrees(math.asin(max(-1,min(1,cam[2])))),2)]
    if cars:
        MVc,Vc,org=cars[0]; Wc=inv@np.array(MVc); cf=Wc[:,0]/np.linalg.norm(Wc[:,0]); out+= [round(math.degrees(math.atan2(cf[1],cf[0])),2), round(math.degrees(math.asin(cf[2])),2)]
    if road:
        R=np.array(road); A=R[[0,1,3],:3]; b=-R[[0,1,3],3]; eye=np.linalg.solve(A,b)
        Cm=np.array(arrowfull); full=np.linalg.inv(R)@Cm; apos=full[:3,3]/full[3,3] if abs(full[3,3])>1e-6 else full[:3,3]
        out+=[*(round(x,2) for x in eye),*(round(x,2) for x in apos)]
        if cars and cars[0][2]:
            fc=np.linalg.inv(R)@np.array(cars[0][2]); cpos=fc[:3,3]/fc[3,3]; out+=[*(round(x,2) for x in cpos)]
    print(*out)
