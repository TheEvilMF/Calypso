# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""ELECTRIC CAGE online: makes src/tm_cage_points.h, the 18 places of each area where a car starts and comes back (src/tm_cage_places.cpp).

    cage_points.py <folder of the disc> <work folder> [--draw] [--write]        (Python with numpy; --draw needs Pillow and scipy)

Reads the player's own disc: pts/times.pts and pts/park.pts (the title's driving points) and the collision shapes in mplevels/times.psarc and park.psarc. Nothing of them goes into the header but coordinates of our own.
A place lies on a road of the title that goes both ways, between two of its points. It has ground under all four wheels, no roof within 22 ft, no wall or pillar within 10 ft beside, 22 behind and 30 ahead, no steep slope, and looks along the road, into the area.
Of all that are left 18 are chosen that lie as far apart as they can (60 ft at the least), on the floor of the area; small areas choose first. Neighbours in the list lie far apart: a small room has neighbouring numbers.
--write: the header goes into src/, without it into the work folder. --draw: every area from above with its places (grey: ground a car reaches, brown: higher, blue: lower, red: walls, green: roads). LOOK at them after every change of a number here. """
import os,sys,struct,math,re,time
from collections import Counter
os.environ.setdefault('OPENBLAS_NUM_THREADS','1')
import numpy as np
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..','tools')); from psarc import open_psarc

AREAS={'times':[(-137,292,940,2317),(-95,889,-901,172),(-167,461,1504,2334),(-2600,-1584,1668,3032),(-386,704,-1985,-803),(-2600,-1584,-2857,-1245),(-596,128,-840,5),(-96,335,956,2268),(-1393,-1065,-195,629),(-591,-365,-2078,-707)],
'park':[(730,1760,-1035,-106),(-1380,-460,390,1310),(525,1050,-50,1180),(-680,285,-900,-550),(-905,560,-2774,-2120),(-983,-535,-650,400),(-400,755,648,1127),(-585,800,2318,3085)]}
FLOOR={'times':[0,0,0,140,0,140,0,0,0,0],'park':[-8,-8,-8,-24,250,-16,-8,255]}      # 00F421A0
LEVEL={'times':4,'park':7}
BAD=0x0010|0x0800|0x4000|0x1000|0x2000; LESS_BAD={('park',5):0x0810}      # flags of points whose roads are left out (jumps, lifts); the valley has too few others

# ---- the level's collision: a Havok packfile and the meshes beside it
def havok(d):
    S=[]
    for i in range(3):
        b=d[0x40+0x30*i:0x40+0x30*(i+1)]; S.append(struct.unpack('>7I',b[20:48]))
    names={m.start()+1:m.group(1).decode() for m in re.finditer(rb'\x09([A-Za-z0-9_]+)\0',d[S[0][0]:S[0][0]+S[0][1]])}
    b0,l,g,v,e=S[2][0],S[2][1],S[2][2],S[2][3],S[2][4]
    D=d[b0:b0+l]; loc={}; glo={}; vir={}
    for i in range(l,g-7,8):
        a,b=struct.unpack('>II',d[b0+i:b0+i+8]); 
        if a!=0xffffffff: loc[a]=b
    for i in range(g,v-11,12):
        a,k,b=struct.unpack('>III',d[b0+i:b0+i+12]); 
        if a!=0xffffffff: glo[a]=b
    for i in range(v,e-11,12):
        a,k,b=struct.unpack('>III',d[b0+i:b0+i+12]); 
        if a!=0xffffffff: vir[a]=names.get(b,hex(b))
    return D,loc,glo,vir
def triangles(hkx,N):      # every triangle in world feet
    D,loc,glo,vir=havok(hkx); TR=0x30; bad=Counter()
    u32=lambda a:struct.unpack('>I',D[a:a+4])[0]
    def mat(a): m=np.frombuffer(D[a:a+64],'>f4').reshape(4,4).astype(float); return m[:3,:3],m[3,:3]     # columns as rows: world = p @ R + t
    def mesh(a):
        if a+0x40>len(N):
            bad["far"]+=1; bad[hex(a)]+=1; return None
        if N[a]!=1 or N[a+2:a+4]!=b'\x80\xc1': return None
        nt=struct.unpack('>H',N[a+4:a+6])[0]; r=lambda o:a+o+struct.unpack('>i',N[a+o:a+o+4])[0]
        t=np.frombuffer(N[r(0x18):r(0x18)+4*nt],np.uint8).reshape(-1,4); n=int(t[:,:3].max())+1; p=np.frombuffer(N[r(0x10):r(0x10)+12*n],'>f4').reshape(-1,3).astype(float)
        return p[t[:,:3]]
    def shape(o,R,T,out,deep=0):
        c=vir.get(o); 
        if deep>12: bad['deep']+=1; return
        if c=='hkpMoppBvTreeShape': shape(glo[o+0x34],R,T,out,deep+1)
        elif c=='hkpExtendedMeshShape':
            n=u32(o+0xBC); e=loc[o+0xB8]
            for i in range(n):
                s=e+0x70*i; m=mesh(u32(s+0x10))
                if m is None: bad['mesh']+=1; continue
                out.append(m@R+T)
        elif c=='hkpTransformShape':
            g=[glo[k] for k in range(o,o+0x30) if k in glo]
            r,t=mat(o+TR); shape(g[0],r@R,t@R+T,out,deep+1)
        elif c=='hkpListShape':
            n=u32(o+0x1C); e=loc[o+0x18]
            for i in range(n):
                if e+16*i in glo: shape(glo[e+16*i],R,T,out,deep+1)
        elif c=='hkpConvexVerticesShape': bad['convex']+=1
        else: bad[c]+=1
    A=[]; sysm=[o for o in sorted(vir) if vir[o]=='hkpPhysicsSystem']
    for si,s in enumerate(sysm):
        n=u32(s+0xC); e=loc[s+8]
        for i in range(n):
            b=glo[e+4*i]; R,T=mat(b+0xF0); out=[]; shape(glo[b+0x10],R,T,out)
            A+=out
    A=np.concatenate(A).astype('f4'); print('   triangles',len(A),'not read:',dict(bad)); return A.astype(float)

# ---- the title's points and roads
def load(n):
    d=open(os.path.join(USR['pts'],n+'.pts'),'rb').read(); P=[]
    for i in range(len(d)//64):
        b=d[i*64:i*64+64]
        if b[16:18]==b'\xff\xff': break      # the end mark: the title counts the points before it
        x,y,z=struct.unpack('>3f',b[:12]); P.append(dict(i=i,x=x,y=y,z=z,ty=b[0x13],fl=struct.unpack('>H',b[0x14:0x16])[0],np=b[0x1f],pa=struct.unpack('>5h',b[0x20:0x2a])))
    return P
def edges(P):
    E=[]
    for p in P:
        for q in p['pa'][:p['np']]:
            if q<0 or q>=len(P): continue
            t=P[q]; back=p['i'] in t['pa'][:t['np']]
            if back and q<p['i']: continue
            E.append((p['i'],q,back))
    return E

# ---- where can a car stand
class Ground:
    def __init__(s,tri):
        s.t=tri; s.lo=tri[:,:,:2].min(1); s.hi=tri[:,:,:2].max(1); n=np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]); s.n=n; s.up=n[:,2]>1e-4*np.linalg.norm(n,axis=1); s.any=np.abs(n[:,2])>1e-6
        s.nz=n[:,2]/np.maximum(np.linalg.norm(n,axis=1),1e-9)
        s.cells={}; C=40
        for i in np.where(s.any)[0]:
            for cx in range(int(s.lo[i,0]//C),int(s.hi[i,0]//C)+1):
                for cy in range(int(s.lo[i,1]//C),int(s.hi[i,1]//C)+1): s.cells.setdefault((cx,cy),[]).append(i)
        s.cells={k:np.array(v) for k,v in s.cells.items()}; s.C=C
    def hits(s,x,y):      # heights of every surface seen from above at x y: (z, steepness)
        c=s.cells.get((int(x//s.C),int(y//s.C)))
        if c is None: return []
        c=c[(s.lo[c,0]<=x)&(s.hi[c,0]>=x)&(s.lo[c,1]<=y)&(s.hi[c,1]>=y)]
        if not len(c): return []
        a,b,d=s.t[c,0],s.t[c,1],s.t[c,2]; den=(b[:,0]-a[:,0])*(d[:,1]-a[:,1])-(d[:,0]-a[:,0])*(b[:,1]-a[:,1])
        u=((x-a[:,0])*(d[:,1]-a[:,1])-(d[:,0]-a[:,0])*(y-a[:,1]))/den; v=((b[:,0]-a[:,0])*(y-a[:,1])-(x-a[:,0])*(b[:,1]-a[:,1]))/den
        k=(u>=-1e-4)&(v>=-1e-4)&(u+v<=1.0001)&(den>0); z=a[:,2]+u*(b[:,2]-a[:,2])+v*(d[:,2]-a[:,2]); return sorted(zip(z[k],s.nz[c][k]),reverse=True)
MARGIN=30; W=10.0; BACK=22.0; FRONT=30.0
def overlap(t,lo,hi):     # which triangles (n x 3 x 3, in the box's own frame) touch the box
    lo=np.array(lo,float); hi=np.array(hi,float); k=(t.max(1)>lo).all(1)&(t.min(1)<hi).all(1); t=t[k]
    if not len(t): return 0
    c=(lo+hi)/2; h=(hi-lo)/2; v=t-c; e=v[:,[1,2,0]]-v; ok=np.ones(len(v),bool)
    n=np.cross(e[:,0],e[:,1]); ok&=np.abs((n*v[:,0]).sum(1))<=(np.abs(n)*h).sum(1)
    for i in range(3):
        for a in range(3):
            ax=np.zeros(3); ax[a]=1; x=np.cross(e[:,i],ax); p=(v*x[:,None]).sum(2); r=(np.abs(x)*h).sum(1); ok&=(p.min(1)<=r)&(p.max(1)>=-r)
    return int(ok.sum())
class Near:
    def __init__(s,tri,C=60):
        s.C=C; s.t=tri; lo=tri[:,:,:2].min(1)//C; hi=tri[:,:,:2].max(1)//C; d={}
        for i,(a,b,c,e) in enumerate(np.concatenate([lo,hi],1).astype(int)):
            for x in range(a,c+1):
                for y in range(b,e+1): d.setdefault((x,y),[]).append(i)
        s.d={k:np.array(v) for k,v in d.items()}; s.m={}
    def get(s,x,y,r):
        C=s.C; key=(int((x-r)//C),int((x+r)//C),int((y-r)//C),int((y+r)//C))
        if key not in s.m:
            if len(s.m)>40: s.m.clear()
            s.m[key]=s.t[np.unique(np.concatenate([np.zeros(0,int)]+[s.d[(a,b)] for a in range(key[0],key[1]+1) for b in range(key[2],key[3]+1) if (a,b) in s.d]))]
        t=s.m[key]; lo=t[:,:,:2].min(1); hi=t[:,:,:2].max(1); return t[(hi[:,0]>x-r)&(lo[:,0]<x+r)&(hi[:,1]>y-r)&(lo[:,1]<y+r)]
def look(G,N,x,y,z,v):     # what stands around a car at x y (z: the point's height) that looks along v: dict, or a word why not
    h=G.hits(x,y); near=[(q,s) for q,s in h if z-20<=q<=z+20]
    if not near: return 'no ground'
    gz,st=min(near,key=lambda q:abs(q[0]-z))
    if any(gz+.8<q<gz+22 for q,_ in h): return 'roof'
    if st<.94: return 'steep'
    if abs(gz-z)>6: return 'off ground'
    gf=[]
    for s in (-18,18,28):
        g=[q for q,_ in G.hits(x+v[0]*s,y+v[1]*s) if abs(q-gz)<abs(s)*.35+1.5]
        if not g: return 'hole along'
        gf.append(min(g,key=lambda q:abs(q-gz)))
    for s in (-9,9):
        if not [q for q,_ in G.hits(x-v[1]*s,y+v[0]*s) if abs(q-gz)<3]: return 'hole beside'
    sl=(gf[1]-gf[0])/36
    if abs(sl)>.22 or abs(gf[1]-gz-sl*18)>2.2: return 'slope'
    def own(r): t=N.get(x,y,r)-np.array([x,y,gz]); t=t[(t[:,:,2].max(1)>-60)&(t[:,:,2].min(1)<60)]; u=t[:,:,0]*v[0]+t[:,:,1]*v[1]; w=-t[:,:,0]*v[1]+t[:,:,1]*v[0]; return np.stack([u,w,t[:,:,2]-sl*u],2)
    t=own(40)
    if overlap(t,(-BACK,-W,2.6),(FRONT,W,15)): return 'blocked'
    side=W
    for s in (13,16,20,26):
        if overlap(t,(-BACK,-s,2.6),(FRONT,s,15)): break
        side=s
    ahead=FRONT; t=own(165)
    for s in range(40,161,10):
        if overlap(t,(s-10,-7,3.5),(s,7,12)): break
        ahead=s
    return dict(gz=gz,side=side,ahead=ahead,slope=sl)
def run(n,tri):
    P=load(n); E=edges(P); G=Ground(tri); N=Near(tri); res=[]
    for a,(x0,x1,y0,y1) in enumerate(AREAS[n]):
        flags=LESS_BAD.get((n,a),BAD)
        C=[]; why={}
        for i,j,b in E:
            A,B=P[i],P[j]
            if not b or (A['fl']|B['fl'])&flags or A['ty'] or B['ty']: continue
            pa=np.array([A['x'],A['y'],A['z']]); pb=np.array([B['x'],B['y'],B['z']]); L=np.linalg.norm(pb-pa)
            if L<24: continue
            for f in np.arange(12,L-12+.01,max(10,(L-24)/40)):
                p=pa+(pb-pa)*f/L; x,y=p[:2]
                if not (x0+MARGIN<x<x1-MARGIN and y0+MARGIN<y<y1-MARGIN): continue
                for d in (1,0):
                    v=(pb-pa) if d else (pa-pb); v=v[:2]/np.linalg.norm(v[:2]); r=look(G,N,x,y,p[2],v)
                    if isinstance(r,str): why[r]=why.get(r,0)+1; continue
                    fx,fy=x+v[0]*80,y+v[1]*80
                    C.append((x,y,r['gz'],p[2],j if d else i,math.atan2(v[1],v[0]),r['ahead'],r['side'],(x0<fx<x1)and(y0<fy<y1),i,j))
        c=np.array([q[:3] for q in C]); print(n,a,'candidates',len(C),'spots',len(np.unique(c[:,:2].round(1),axis=0)),why,flush=True); yield a,C
def pick(C,k=18,tries=60,seed=1):
    best={}
    for q in C:
        key=(round(q[0],1),round(q[1],1),round(q[2])); s=q[6]+(60 if q[8] else 0)+q[7]*2
        if key not in best or s>best[key][0]: best[key]=(s,q)
    Q=list(best.values()); good=[q for q in Q if q[1][6]>=80 and q[1][7]>=13 and q[1][8]]
    for part in (good,[q for q in Q if q[1][6]>=60],Q):
        if len(part)<k: continue
        m,s=spread(part,k,tries,seed)
        if m>=70: break
    return m,s
def spread(Q,k,tries,seed):
    X=np.array([q[1][:3] for q in Q]); w=np.array([q[0] for q in Q]); D=np.linalg.norm(X[:,None]-X[None],axis=2); rng=np.random.default_rng(seed); top=(0,None)
    def close(s): sub=D[np.ix_(s,s)].copy(); np.fill_diagonal(sub,1e9); return sub
    for t in range(tries):
        s=[int(rng.integers(len(X)))]; d=D[s[0]].copy()
        for _ in range(k-1): j=int(np.argmax(d+w*.02)); s.append(j); d=np.minimum(d,D[j])
        for _ in range(400):
            sub=close(s); m=sub.min(); i=int(np.argmin(sub.min(1))); moved=False
            for i in (i,int(np.argmin(sub[i]))):
                rest=s[:i]+s[i+1:]; e=D[rest].min(0); j=int(np.argmax(e))
                if e[j]>m+.01: s=rest+[j]; moved=True; break
            if not moved: break
        m=close(s).min()
        if m>top[0]: top=(m,list(s))
    return top[0],[Q[i][1] for i in top[1]]
def order(s,seed=3):      # one behind the other in the list: far from each other, the first drivers of a small room stand far apart
    X=np.array([q[:3] for q in s]); D=np.linalg.norm(X[:,None]-X[None],axis=2); n=len(s); W=[0,1.0,.7,.45,.3,.2]; rng=np.random.default_rng(seed); top=(-1,None)
    def val(o): return sum(w*min(D[o[i],o[(i+k)%n]] for i in range(n)) for k,w in enumerate(W) if k)
    for t in range(30):
        o=list(rng.permutation(n)); v=val(o)
        for _ in range(1500):
            a,b=rng.integers(n,size=2); o[a],o[b]=o[b],o[a]; u=val(o)
            if u>=v: v=u
            else: o[a],o[b]=o[b],o[a]
        if v>top[0]: top=(v,o[:])
    o=top[1]; return [s[i] for i in o],[min(D[o[i],o[(i+k)%n]] for i in range(n)) for k in (1,2,3)]

# ---- the header
def build(n,R):
    P=load(n); base=len(P); pts=[]; key={}; lists=[]; on={}
    for a in range(len(AREAS[n])):
        l=[]
        for q in R[(n,a)][1]:
            k=(round(q[0],1),round(q[1],1),round(q[2],1),q[4])
            if k not in key: key[k]=len(pts); pts.append(q); on.setdefault((q[8+1],q[8+2]),[]).append(key[k])
            l.append(base+key[k])
        lists.append(l)
    links={}; swap=[]
    for (i,j),K in on.items():
        A=np.array([P[i]['x'],P[i]['y'],P[i]['z']]); B=np.array([P[j]['x'],P[j]['y'],P[j]['z']]); d=(B-A)/np.linalg.norm(B-A)
        K=sorted(K,key=lambda k:float((np.array([pts[k][0],pts[k][1],pts[k][3]])-A)@d)); c=[i]+[base+k for k in K]+[j]
        for t in range(1,len(c)-1):
            k=c[t]-base; to=pts[k][4]; links[k]=(c[t+1],c[t-1]) if to==j else (c[t-1],c[t+1]); assert to in (i,j)
        swap+=[(i,j,c[1]),(j,i,c[-2])]
        gaps=[math.dist(pts[c[t]-base][:2],pts[c[t+1]-base][:2]) for t in range(1,len(c)-2)]
        if gaps and min(gaps)<12: print('close',n,i,j,min(gaps))
    return P,base,pts,links,swap,lists
def write(R,path):
    o=['/* Made by tools/cage_points.py out of the levels\' driving points and collision shapes: do not edit. ELECTRIC CAGE online, the places where a car starts and comes back: 18 an area, tm_cage_places.cpp puts them into the title\'s table. */','#pragma once','#include <cstdint>',
       'struct TmCagePoint { float x, y, z; uint16_t ahead /* the point it looks at */, behind; };','struct TmCageLink { uint16_t node, old, now; };      /* a road of the title that is cut by our points: node leads to `now`, no longer to `old` */','struct TmCageMap { uint32_t level, own /* the title\'s number of points */, points, links, areas; const TmCagePoint* point; const TmCageLink* link; const uint16_t (*place)[18]; };','']
    for n,lv in (('times',4),('park',7)):
        P,base,pts,links,swap,lists=build(n,R); print(n,base,'+',len(pts),'points',len(swap),'links')
        o.append('inline constexpr TmCagePoint TM_CAGE_POINT_%d[] = {'%lv); f=lambda v:'%.1ff'%(v+0.0 if abs(v)>.04 else 0)
        for a in range(0,len(pts),6): o.append('    '+' '.join('{ %s, %s, %s, %d, %d },'%(f(pts[k][0]),f(pts[k][1]),f(pts[k][2]),links[k][0],links[k][1]) for k in range(a,min(a+6,len(pts)))))
        o.append('};'); o.append('inline constexpr TmCageLink TM_CAGE_LINK_%d[] = {'%lv)
        for a in range(0,len(swap),12): o.append('    '+' '.join('{ %d, %d, %d },'%s for s in swap[a:a+12]))
        o.append('};'); o.append('inline constexpr uint16_t TM_CAGE_PLACE_%d[][18] = {'%lv)
        for l in lists: o.append('    { '+', '.join(map(str,l))+' },')
        o.append('};')
    o.append('inline constexpr TmCageMap TM_CAGE_MAP[] = {')
    for n,lv in (('times',4),('park',7)):
        P,base,pts,links,swap,lists=build(n,R); o.append('    { %d, %d, %d, %d, %d, TM_CAGE_POINT_%d, TM_CAGE_LINK_%d, TM_CAGE_PLACE_%d },'%(lv,base,len(pts),len(swap),len(lists),lv,lv,lv))
    o.append('};'); open(path,'w',encoding='utf-8',newline='\n').write('\n'.join(o)+'\n')

def draw(n,a,sel,name,tri,m=60):
    from PIL import Image,ImageDraw,ImageFont
    x0,x1,y0,y1=AREAS[n][a]; P=load(n); E=edges(P); X0,X1,Y0,Y1=x0-m,x1+m,y0-m,y1+m; k=min(1500/(X1-X0),1500/(Y1-Y0)); w,h=int((X1-X0)*k),int((Y1-Y0)*k)
    nrm=np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]); ln=np.maximum(np.linalg.norm(nrm,axis=1),1e-9); up=nrm[:,2]/ln
    q=(tri[:,:,0].max(1)>X0)&(tri[:,:,0].min(1)<X1)&(tri[:,:,1].max(1)>Y0)&(tri[:,:,1].min(1)<Y1); 
    # the height that counts at each spot: that of the nearest driving line
    S=[]
    for i,j,b in E:
        A,B=P[i],P[j]; L=max(1,math.dist((A['x'],A['y']),(B['x'],B['y'])))
        for f in np.linspace(0,1,int(L/15)+2): S.append((A['x']+(B['x']-A['x'])*f,A['y']+(B['y']-A['y'])*f,A['z']+(B['z']-A['z'])*f))
    from scipy.spatial import cKDTree
    S=np.array(S); T=cKDTree(S[:,:2]); gx,gy=np.meshgrid(np.arange(w),np.arange(h)); wx=X0+gx/k; wy=Y1-gy/k; _,ni=T.query(np.stack([wx.ravel(),wy.ravel()],1)); near=S[ni,2].reshape(h,w)
    Z=np.full((h,w),-1e9); C=np.zeros((h,w,3)); O=np.zeros((h,w),bool); idx=np.where(q)[0]
    for i in idx:
        t=tri[i]; px=(t[:,0]-X0)*k; py=(Y1-t[:,1])*k; a0,a1=max(0,int(px.min())),min(w-1,int(px.max())+1); b0,b1=max(0,int(py.min())),min(h-1,int(py.max())+1)
        if a0>a1 or b0>b1: continue
        lo,hi=t[:,2].min(),t[:,2].max()
        if abs(up[i])<.02:     # a wall seen from above: a line
            sub=near[b0:b1+1,a0:a1+1]; j=np.argmax([math.dist(t[u][:2],t[(u+1)%3][:2]) for u in range(3)]); p,r=t[j],t[(j+1)%3]; L=int(math.dist(p[:2],r[:2])*k)+1
            for f in np.linspace(0,1,L+1):
                x=int((p[0]+(r[0]-p[0])*f-X0)*k); y=int((Y1-(p[1]+(r[1]-p[1])*f))*k)
                if 0<=x<w and 0<=y<h and lo<near[y,x]+12 and hi>near[y,x]+3: O[y,x]=True
            continue
        if up[i]<=0: continue
        yy,xx=np.mgrid[b0:b1+1,a0:a1+1]; d=(px[1]-px[0])*(py[2]-py[0])-(px[2]-px[0])*(py[1]-py[0])
        if abs(d)<1e-9: continue
        u=((xx-px[0])*(py[2]-py[0])-(px[2]-px[0])*(yy-py[0]))/d; v=((px[1]-px[0])*(yy-py[0])-(xx-px[0])*(py[1]-py[0]))/d; z=t[0,2]+u*(t[1,2]-t[0,2])+v*(t[2,2]-t[0,2]); nb=near[b0:b1+1,a0:a1+1]
        ins=(u>=-.01)&(v>=-.01)&(u+v<=1.01)&(z<nb+16)&(z>Z[b0:b1+1,a0:a1+1]); s=Z[b0:b1+1,a0:a1+1]; s[ins]=z[ins]; c=C[b0:b1+1,a0:a1+1]; c[ins]=up[i]
    rel=Z-near; base=np.zeros((h,w,3)); lum=60+110*C[:,:,0]; ok=Z>-1e8; base[ok]=np.stack([lum,lum,lum],2)[ok]
    hi=ok&(rel>3); base[hi]=np.stack([lum*.75,lum*.45,lum*.4],2)[hi]; low=ok&(rel<-6); base[low]=np.stack([lum*.35,lum*.5,lum*.8],2)[low]; base[O]=(200,60,50)
    im=Image.fromarray(base.clip(0,255).astype('u1')); D=ImageDraw.Draw(im); at=lambda x,y:((x-X0)*k,(Y1-y)*k); F=ImageFont.truetype('C:/Windows/Fonts/arialbd.ttf',20); f2=ImageFont.truetype('C:/Windows/Fonts/arial.ttf',14)
    for i,j,b in E:
        A,B=P[i],P[j]; D.line([at(A['x'],A['y']),at(B['x'],B['y'])],fill=(90,170,90) if b else (120,120,60),width=1)
    p,q2=at(x0,y1),at(x1,y0); D.rectangle([p,q2],outline=(0,255,120),width=3)
    for c,s in enumerate(sel):
        x,y,z,an=s[0],s[1],s[2],s[5]; f=np.array([math.cos(an),math.sin(an)]); r=np.array([-f[1],f[0]]); o=np.array([x,y]); q3=[o+f*21+r*7,o+f*21-r*7,o-f*21-r*7,o-f*21+r*7]; D.polygon([at(*v) for v in q3],fill=(255,200,0),outline=(0,0,0)); D.polygon([at(*v) for v in (o+f*21,o+f*8+r*6,o+f*8-r*6)],fill=(200,0,0)); D.text((at(x,y)[0]+10,at(x,y)[1]+6),'%d'%c,font=F,fill=(255,255,255),stroke_width=2,stroke_fill=(0,0,0)); D.text((at(x,y)[0]+10,at(x,y)[1]+28),'%.0f'%z,font=f2,fill=(160,220,255),stroke_width=2,stroke_fill=(0,0,0))
    D.text((8,8),'%s area %d  %.0f x %.0f ft'%(n,a,x1-x0,y1-y0),font=F,fill=(255,255,255),stroke_width=2,stroke_fill=(0,0,0)); im.save(name,quality=88)

def select(n,C):      # area -> its 18
    used=[]; R={}
    for a in sorted(range(len(AREAS[n])),key=lambda a:len(C[a])):
        def free(q):      # areas overlap: two places on one road are 14 ft apart or are the same one
            for u in used:
                d=math.dist(q[:3],u[:3])
                if d<14 and not (d<.5 and q[4]==u[4]): return False
            return True
        for lim in (20,30,45):
            m,s=pick([q for q in C[a] if abs(q[2]-FLOOR[n][a])<lim and free(q)])
            if m>=60: break
        s,far=order(s); used+=s; R[a]=s; print('   ',n,a,'closest two %.0f ft'%m,'free ahead %.0f'%min(q[6] for q in s),'beside %.0f'%min(q[7] for q in s),'look into the area',sum(q[8] for q in s),'neighbours in the list',[round(x) for x in far],flush=True); assert m>=59.5
    return R
if __name__=='__main__':
    top,work=sys.argv[1:3]; USR={}; os.makedirs(work,exist_ok=True)
    for r,d,f in os.walk(top):      # the disc and its update beside it
        if 'times.pts' in f and ('pts' not in USR or 'PS3_GAME' in USR['pts']): USR['pts']=r      # the game plays with the points of its update 1.06, never with those of the disc alone
        if 'times.psarc' in f and os.path.basename(r)=='mplevels': USR['mplevels']=r
    R={}
    for n in ('times','park'):
        names,ents,read=open_psarc(os.path.join(USR['mplevels'],n+'.psarc')); get=lambda e:read([i for i,x in enumerate(names) if x.lower().endswith(e)][0]); print(n); tri=triangles(get('.hkx'),get('.ngp')); C=dict(run(n,tri)); S=select(n,C)
        for a,s in S.items(): R[(n,a)]=(0,s)
        if '--draw' in sys.argv:
            for a in S: draw(n,a,S[a],os.path.join(work,'%s_%d.jpg'%(n,a)),tri)
    write(R,os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','src','tm_cage_points.h') if '--write' in sys.argv else os.path.join(work,'tm_cage_points.h'))
