# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
# Changing and building car archives (pure Python, on top of ngp.py).   Notes: our notes section 14.   Self test: ngp_build.py test ["cars/*cars_*"]
#   import ngp, ngp_build as B
#   c=ngp.load('cars/cars_classic'); e=c.entry(914); B.remember(c)               # remember = keeps the start values of the instance data, call it before the tree is changed
#   m=B.retexture(c, material, {old picture: B.picture(c,'body_d.dds')}); g=B.shape(pos,nrm,uv,tri,tan,col); mesh=B.new_mesh(c,g,m); group['kids'].append(B.mesh_node(mesh)); ...
#   B.finish(c); print(B.lint(c)); c.save('out')                                       # finish: instance data, pass bits, unused objects away, tables.   Then hkx_car.py link, psarc_make.py
# All matrices: 16 numbers, row vectors (p' = p*M), last row = place. Lists: pos/nrm (x,y,z), tan (x,y,z,side), col (r,g,b,a 0..255), uv {8: [(u,v)..], 9: ..}, tri = flat list of corner numbers.
import sys,os,math,struct,array,collections,glob
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import ngp
from ngp import *
# ================================================================ objects and their order in the file
_R={}
for i,k in enumerate(('header','node lod record loclist skellist annot piece mat44 destruct action','clip skelhead','mesh','index skinverts skinweights','anim event pose bind skinbind parents slots','program','pass material','proglist','table','texture','colmesh col planes','template')):
    for q in k.split(): _R[q]=i
def region(b): return 4 if b.kind=='vertex' and b.f.get('position') else 13 if b.kind in('vertex','texdata') else _R.get(b.kind,1)
def insert(c,b):
    """Puts a new object into the file, behind the last one of its kind."""
    L=c.order.setdefault(b.area,[]); r=region(b); i=len(L)
    while i and region(L[i-1])>r: i-=1
    L.insert(i,b)
    for q in L[i+1:i+2]:
        if q.kind=='vertex': q.f['joined']=False
    return b
def new(c,kind,f,area='ngp'): b=Block(kind,area); b.f=f; return insert(c,b)
def parts_of(v,out):
    """All objects a value refers to."""
    if isinstance(v,Block): out.append(v)
    elif isinstance(v,Ref): out.append(v.b)
    elif isinstance(v,dict):
        for q in v.values(): parts_of(q,out)
    elif isinstance(v,(list,tuple)):
        for q in v:
            if q.__class__ not in(int,float): parts_of(q,out)
def reach(start):
    seen=set(); st=[start]
    while st:
        b=st.pop()
        if b in seen: continue
        seen.add(b); L=[]; parts_of(b.f,L); st+=L
    return seen
def sweep(c):
    """Throws away what nothing refers to any more. Returns how many objects."""
    T=c.head['table']; T.f['materials']=[m for m in T['materials'] if m in _used(c,'material')]; P=_used(c,'program',T['materials']); T['programs'].f['list']=[p for p in T['programs']['list'] if p in P]
    keep=reach(c.head); n=0
    for a,L in c.order.items():
        prev={b:L[i-1] if i else None for i,b in enumerate(L)}; K=[b for b in L if b in keep]; n+=len(L)-len(K)
        for i,b in enumerate(K):
            if b.kind=='vertex' and b.f.get('joined') and prev[b] is not (K[i-1] if i else None): b.f['joined']=False
        c.order[a]=K
    c.lost=[]; return n
def _used(c,kind,mats=None):
    seen=set(); st=[c.head['root']]+list(c.head['entries']) if mats is None else list(mats)
    while st:
        b=st.pop()
        if b is None or b in seen: continue
        seen.add(b); L=[]; parts_of(b.f,L); st+=[x for x in L if x.kind!='header']
    return {b for b in seen if b.kind==kind}
def register(c):
    """Materials and programs that meshes use but the tables do not list yet are added (the game prepares only what is in the tables)."""
    T=c.head['table']; M=T['materials']; P=T['programs']['list']; ms=set(M); ps=set(P)
    for a in list(c.order.values()):
        for b in a:
            if b.kind=='mesh' and b['material'] is not None and b['material'] not in ms: ms.add(b['material']); M.append(b['material'])
    for m in M:
        for p in m['pass']:
            if p is not None and p['program'] not in ps: ps.add(p['program']); P.append(p['program'])
    n=0; num={p:i for i,p in enumerate(P)}
    for m in M:
        for p in m['pass']:
            if p is not None and 'numbered' not in p: p.f['num']=n; p.f['prognum']=num[p['program']]; n+=1
def graft(c,b,memo=None):
    """Copies an object of another archive (or of this one) with everything it points to into c. memo {old: new} = what is to be used instead of a copy.
    Equal programs and equal pictures that are already there are used again."""
    memo={} if memo is None else memo
    if 'own' not in memo:
        own=memo['own']={}
        for a in c.order.values():
            for q in a:
                if q.kind in('program','texdata'): own.setdefault((q.kind,bytes(q['raw'])),q)
        for q in c.all('texture'): own.setdefault(_texkey(q),q)
    own=memo['own']; mine={x for a in c.order.values() for x in a}
    def cp(v):
        if isinstance(v,Block):
            if v.area in('share','ptb') and v.kind=='extern': return c.extern(v.area)
            if v in memo: return memo[v]
            k=(v.kind,bytes(v['raw'])) if v.kind=='program' else _texkey(v) if v.kind=='texture' else None
            if k is not None and k in own: memo[v]=own[k]; return own[k]
            n=Block(v.kind,v.area); memo[v]=n; n.f={a:cp(x) for a,x in v.f.items()}
            if v.kind=='vertex': n.f['joined']=False
            if v.kind=='material' and len(n.f['pass'])==6: n.f['pass'].append(None)
            return insert(c,n)
        if isinstance(v,Ref): return Ref(cp(v.b),v.o)
        if isinstance(v,dict): return {a:cp(x) for a,x in v.items()}
        if isinstance(v,list): return [cp(x) for x in v]
        if isinstance(v,tuple): return tuple(cp(x) for x in v) if any(isinstance(x,(Block,Ref,dict,list,tuple)) for x in v) else v
        return array.array(v.typecode,v) if isinstance(v,array.array) else v
    return cp(b)
def _texkey(t): d=t['data']; return ('texture',t['fmt'],t['w'],t['h'],t['mips'],t['cube'],('share',d.o) if isinstance(d,Ref) else bytes(d['raw']) if d is not None else None)
# ================================================================ meshes
def fifo45(I):
    """Vertices the chip transforms with a first-in-first-out cache of 45 (the second number of a mesh part)."""
    q=collections.deque(maxlen=45); s=set(); n=0
    for i in I:
        if i in s: continue
        n+=1
        if len(q)==45: s.discard(q[0])
        q.append(i); s.add(i)
    return n
def ub(v): return max(0,min(255,int(math.floor((v+1)*127.5+.5))))
def shape(pos,nrm,uv,tri,tan=None,col=None,pos2=None):
    """The form new_mesh takes. pos, nrm, tan, pos2: flat arrays (x,y,z,x,y,z..) or lists of tuples; uv: one list (attribute 8) or {8: .., 9: ..}; col: one colour for all or a list."""
    T=lambda a,k: a if a is None or len(a) and isinstance(a[0],(tuple,list)) else [tuple(a[i:i+k]) for i in range(0,len(a),k)]
    P=T(pos,3); n=len(P); C=[(0,255,255,255)]*n if col is None else [tuple(col)]*n if isinstance(col[0],int) and len(col)==4 and n!=4 else T(col,4)
    return {'n':n,'pos':P,'nrm':T(nrm,3),'tan':T(tan,4),'pos2':T(pos2,3),'col':C,'uv':{a:T(u,2) for a,u in (uv.items() if isinstance(uv,dict) else ((8,uv),))},'tri':list(tri),'w':None}
def tangents(g,set=8,turn=1.):
    """Tangents (x,y,z,side) from the UV set, for shapes that come without (side = +1 where normal x tangent points along growing v)."""
    P,N,U,I=g['pos'],g['nrm'],g['uv'][set],g['tri']; n=len(P); T=[[0.,0.,0.] for i in range(n)]; V=[[0.,0.,0.] for i in range(n)]
    for i in range(0,len(I)-2,3):
        a,b,c=I[i:i+3]; pa,pb,pc=P[a],P[b],P[c]; e=[y-x for x,y in zip(pa,pb)]; f=[y-x for x,y in zip(pa,pc)]; u1=U[b][0]-U[a][0]; v1=U[b][1]-U[a][1]; u2=U[c][0]-U[a][0]; v2=U[c][1]-U[a][1]; d=u1*v2-u2*v1
        if abs(d)<1e-14: continue
        s=1. if d>0 else -1.                                                                                  # weight = area in the picture x length: the usual sum of the triangles around
        t_=[(x*v2-y*v1)*s for x,y in zip(e,f)]; b_=[(y*u1-x*u2)*s for x,y in zip(e,f)]; lt=math.sqrt(sum(x*x for x in t_)) or 1.; lb=math.sqrt(sum(x*x for x in b_)) or 1.; A=math.sqrt(sum(x*x for x in (e[1]*f[2]-e[2]*f[1],e[2]*f[0]-e[0]*f[2],e[0]*f[1]-e[1]*f[0])))
        for v in (a,b,c):
            for k in range(3): T[v][k]+=t_[k]*A/lt; V[v][k]+=b_[k]*A/lb
    out=[]
    for q,b_,m in zip(T,V,N):
        k=sum(x*y for x,y in zip(q,m)); q=[x-k*y for x,y in zip(q,m)]; l=math.sqrt(sum(x*x for x in q))
        if l<1e-9: q=[-m[1],m[0],0.] if abs(m[2])<.9 else [0.,-m[2],m[1]]; l=math.sqrt(sum(x*x for x in q)) or 1.
        q=[x/l for x in q]; c=(m[1]*q[2]-m[2]*q[1],m[2]*q[0]-m[0]*q[2],m[0]*q[1]-m[1]*q[0]); out.append((q[0],q[1],q[2],turn if sum(x*y for x,y in zip(c,b_))>=0 else -turn))
    return out
def moved(g,M):
    """The shape moved by a matrix (turned, mirrored: corners are swapped then)."""
    r=dict(g); a=mul3=lambda v: (v[0]*M[0]+v[1]*M[4]+v[2]*M[8],v[0]*M[1]+v[1]*M[5]+v[2]*M[9],v[0]*M[2]+v[1]*M[6]+v[2]*M[10]); P=lambda v: tuple(x+t for x,t in zip(a(v),M[12:15]))
    def unit(v): l=math.sqrt(sum(x*x for x in v)) or 1.; return tuple(x/l for x in v)
    det=M[0]*(M[5]*M[10]-M[6]*M[9])-M[1]*(M[4]*M[10]-M[6]*M[8])+M[2]*(M[4]*M[9]-M[5]*M[8]); s=1. if det>0 else -1.
    r['pos']=[P(v) for v in g['pos']]; r['nrm']=[unit(a(v)) for v in g['nrm']] if g.get('nrm') else None
    if g.get('pos2'): r['pos2']=[P(v) for v in g['pos2']]
    if g.get('tan'): r['tan']=[unit(a(v))+(v[3]*s,) for v in g['tan']]
    if s<0: t=g['tri']; r['tri']=[x for i in range(0,len(t),3) for x in (t[i],t[i+2],t[i+1])]
    return r
def cut(g,keep):
    """Only the triangles whose number is in keep (a set or a function of the number), without unused vertices."""
    t=g['tri']; K=[i for i in range(len(t)//3) if (keep(i) if callable(keep) else i in keep)]; no={}; T=[]
    for i in K:
        for v in t[3*i:3*i+3]: T.append(no.setdefault(v,len(no)))
    L=list(no); f=lambda a: [a[v] for v in L] if a else a; r=dict(g,tri=T,n=len(L)); r['uv']={a:f(u) for a,u in g['uv'].items()}
    for k in ('pos','nrm','tan','col','pos2'): r[k]=f(g.get(k))
    return r
def split(g,cuts):
    """Edges of a shape divided: cuts = {(a,b) with a<b: [(share of the way from a to b, place, crushed place or None), ..]}. Every triangle at such an edge is divided too; everything else of the new corners lies between a and b."""
    if not cuts: return g
    r=dict(g); L={k:list(g[k]) for k in ('pos','nrm','tan','pos2','col') if g.get(k)}; U={k:list(v) for k,v in g['uv'].items()}; W=list(g['w']) if g.get('w') else None; made={}
    mix=lambda u,v,t: tuple(x+(y-x)*t for x,y in zip(u,v))
    def unit(v): l=math.sqrt(sum(x*x for x in v[:3])) or 1.; return tuple(x/l for x in v[:3])
    for (a,b),q in cuts.items():
        for t,p,p2 in sorted(q):
            made.setdefault((a,b),[]).append(len(L['pos'])); L['pos'].append(tuple(p))
            if 'nrm' in L: L['nrm'].append(unit(mix(L['nrm'][a],L['nrm'][b],t)))
            if 'tan' in L: L['tan'].append(unit(mix(L['tan'][a],L['tan'][b],t))+(L['tan'][a][3],))
            if 'pos2' in L: L['pos2'].append(tuple(p2 or mix(L['pos2'][a],L['pos2'][b],t)))
            L['col'].append(tuple(int(x+.5) for x in mix(L['col'][a],L['col'][b],t)))
            for u in U.values(): u.append(mix(u[a],u[b],t))
            if W: W.append(W[a])
    T=[]
    def tri(a,b,c,ab,bc,ca):
        while not ab and (bc or ca): a,b,c,ab,bc,ca=b,c,a,bc,ca,ab
        if not ab: T.extend((a,b,c)); return
        k=len(ab)//2; tri(a,ab[k],c,ab[:k],[],ca); tri(ab[k],b,c,ab[k+1:],bc,[])
    on=lambda a,b: made.get((a,b),[]) if a<b else made.get((b,a),[])[::-1]
    for i in range(0,len(g['tri']),3): a,b,c=g['tri'][i:i+3]; tri(a,b,c,on(a,b),on(b,c),on(c,a))
    r.update(L,uv=U,tri=T,n=len(L['pos']),w=W); return r
def close_gaps(shapes,tol=.012,near=.006):
    """Points of one sheet that lie on an open edge of another (or the same) sheet without dividing it: dots of the background shine through there. Divides the edge at every such point.  shapes = {name: shape} of ONE thing (all its materials); -> the same with divided edges, number of cuts.
    tol = a point so near to the edge (ft) counts; the edge is bent to it.  near = corners of two open edges so near to each other become one."""
    shapes=type(shapes)(shapes); key=lambda p: tuple(int(math.floor(x*500+.5)) for x in p); E={}; at={}
    for n,g in shapes.items():
        P=g['pos']; K=[key(p) for p in P]
        for i,k in enumerate(K): at.setdefault(k,(P[i],g['pos2'][i] if g.get('pos2') else None))
        for i in range(0,len(g['tri']),3):
            t=g['tri'][i:i+3]
            for a,b in ((t[0],t[1]),(t[1],t[2]),(t[2],t[0])):
                if K[a]!=K[b]: E.setdefault((min(K[a],K[b]),max(K[a],K[b])),[]).append((n,min(a,b),max(a,b)))
    free=[(k,v[0]) for k,v in E.items() if len(v)==1]; pts={q for k,v in free for q in k}; size=.25; grid={}; same={}
    for q in sorted(pts):                                                                                    # corners of two sheets a hair apart: the file counts in 1/128 ft, they could land in two different places
        c=tuple(int(math.floor(x/size)) for x in at[q][0]); o=next((o for dx in (0,-1,1) for dy in (0,-1,1) for dz in (0,-1,1) for o in grid.get((c[0]+dx,c[1]+dy,c[2]+dz),()) if max(abs(u-v) for u,v in zip(at[q][0],at[o][0]))<near),None)
        if o is None: grid.setdefault(c,[]).append(q)
        else: same[q]=o
    if same:
        for n,g in shapes.items():
            K=[key(p) for p in g['pos']]; g=shapes[n]=dict(g,pos=[at[same[k]][0] if k in same else p for k,p in zip(K,g['pos'])])
            if g.get('pos2'): g['pos2']=[at[same[k]][1] or p if k in same else p for k,p in zip(K,g['pos2'])]
        free=[((same.get(k[0],k[0]),same.get(k[1],k[1])),v) for k,v in free]
    cuts={n:{} for n in shapes}; count=0
    for (k0,k1),(n,a,b) in free:
        g=shapes[n]; p,q=g['pos'][a],g['pos'][b]; d=[y-x for x,y in zip(p,q)]; l=math.sqrt(sum(x*x for x in d)); lo=[int(math.floor((min(x,y)-tol)/size)) for x,y in zip(p,q)]; hi=[int(math.floor((max(x,y)+tol)/size)) for x,y in zip(p,q)]
        if l<3*tol: continue
        for x in range(lo[0],hi[0]+1):
            for y in range(lo[1],hi[1]+1):
                for z in range(lo[2],hi[2]+1):
                    for v in grid.get((x,y,z),()):
                        if v in (k0,k1): continue
                        w,w2=at[v]; t=sum((c-e)*f for c,e,f in zip(w,p,d))/(l*l)
                        if t*l<1.5*tol or (1-t)*l<1.5*tol or math.sqrt(sum((c-e-f*t)**2 for c,e,f in zip(w,p,d)))>tol: continue
                        cuts[n].setdefault((a,b),[]).append((t,w,w2)); count+=1
    return type(shapes)((n,split(g,cuts[n])) for n,g in shapes.items()),(count,len(same))
def rounder(g,centre,outer=.8,least=10.):
    """Wheel, tyre or rim (turns about x through centre): every edge that runs along a ring in the outer part (from outer x the largest radius on) and spans more than least degrees is divided in its middle, the new corner lies on the circle."""
    P=g['pos']; R=[math.hypot(p[1]-centre[1],p[2]-centre[2]) for p in P]; m=max(R)*outer; cuts={}
    for i in range(0,len(g['tri']),3):
        t=g['tri'][i:i+3]
        for a,b in ((t[0],t[1]),(t[1],t[2]),(t[2],t[0])):
            if a>b: a,b=b,a
            if (a,b) in cuts or min(R[a],R[b])<m or abs(R[a]-R[b])>.02*R[a] or abs(P[a][0]-P[b][0])>.02*R[a]: continue
            u,v=[math.atan2(P[k][2]-centre[2],P[k][1]-centre[1]) for k in (a,b)]; d=(v-u+math.pi)%(2*math.pi)-math.pi
            if not math.radians(least)<abs(d)<math.radians(60.): continue
            r=(R[a]+R[b])/2; w=u+d/2; cuts[a,b]=[(.5,((P[a][0]+P[b][0])/2,centre[1]+r*math.cos(w),centre[2]+r*math.sin(w)),None)]
    return split(g,cuts)
def soup(g):
    """Every triangle gets its own corners (the form of all shipped meshes with a crushed shape)."""
    t=g['tri']; f=lambda a: [a[v] for v in t] if a else a; r=dict(g,tri=list(range(len(t))),n=len(t)); r['uv']={a:f(u) for a,u in g['uv'].items()}
    for k in ('pos','nrm','tan','col','pos2'): r[k]=f(g.get(k))
    return r
def encode(g,tan_attr=None,bias=None):
    """(bias, bytes of the position buffer, bytes of the attribute buffer, description of the streams) by the exporter's rules (ngp.md 5)."""
    P=g['pos']; Q=g.get('pos2'); n=len(P); A=P+Q if Q else P
    if bias is None: bias=tuple(2.*math.floor(min(p[k] for p in A)/2)+256. for k in range(3))
    q=lambda p: [max(-32768,min(32767,int(math.floor((p[k]-bias[k])*128+.5)))) for k in range(3)]
    b1=b''.join(struct.pack('>6h',*q(p),*q(r)) for p,r in zip(P,Q)) if Q else b''.join(struct.pack('>3h',*q(p)) for p in P); S1=[(0,5,3,0)]+([(12,5,3,6)] if Q else []); s1=12 if Q else 6
    S=[(3,4,4,0)]; o=4; col=g.get('col') or [(0,255,255,255)]*n; cols=[[bytes(int(x) for x in c) for c in col]]
    if g.get('col2'): S.append((4,4,4,o)); o+=4; cols.append([bytes(int(x) for x in c) for c in g['col2']])
    if g.get('nrm'): S.append((2,4,3,o)); o+=3; cols.append([bytes(ub(x) for x in v) for v in g['nrm']])
    if g.get('tan') and tan_attr: S.append((tan_attr,4,4,o)); o+=4; cols.append([bytes((ub(v[0]),ub(v[1]),ub(v[2]),255 if v[3]>0 else 0)) for v in g['tan']])
    pad=-o%4; o+=pad
    if pad: cols.append([bytes(pad)]*n)
    for a in sorted(g['uv']): S.append((a,3,2,o)); o+=4; cols.append([struct.pack('>2e',*u) for u in g['uv'][a]])
    return bias,s1,b1,S1,o,b''.join(b''.join(x) for x in zip(*cols)),S
def wants(m):
    """Set of the vertex attributes a material needs (all passes)."""
    k=0
    for p in m['pass']: k|=p['attrs'] if p is not None else 0
    return {a for a in range(16) if k>>a&1}
TAN={}                                                                                                  # {bytes of a program: attribute number of the tangent or None}
def learn(c):
    """Notes for every program of an archive which attribute its meshes carry the tangent in. Call it for the archive a material is copied from with graft()."""
    for q in c.all('mesh'):
        if q['material'] is None or q['flags']&0xff==2: continue
        t=next((x['attr'] for x in q['streams'] if x['type']==4 and x['attr']>=8),None)
        for p in q['material']['pass']:
            if p is not None: TAN.setdefault(bytes(p['program']['raw']),t)
    c._learnt=True
def tangent_attribute(c,m):
    """The attribute number the material wants the tangent in: as in the meshes that use the same program."""
    if m is None: return None
    if not getattr(c,'_learnt',False): learn(c)
    for p in m['pass']:
        if p is not None and bytes(p['program']['raw']) in TAN: return TAN[bytes(p['program']['raw'])]
    raise FormatError('no mesh uses a program of this material: learn(source archive) or give tan_attr')
def new_mesh(c,g,material,tan_attr='ask',where='vram',decal=0,crush=True,bias=None):
    """A new rigid mesh object. g = shape(..) or ngp.mesh_data(mesh). Missing UV sets of the material are filled with set 8. where = file of the attribute buffer."""
    if len(g['pos'])>65535: raise FormatError('%d vertices, at most 65535 (largest in the game: 19863 in the cars, 40014 in ui.ngp)'%len(g['pos']))
    if tan_attr=='ask': tan_attr=tangent_attribute(c,material)
    g=dict(g); need=wants(material) if material is not None else set()
    if material is not None:
        U=dict(g['uv']);
        for a in need:
            if a>=8 and a!=12 and a!=tan_attr and a not in U: U[a]=U[8]
        g['uv']={a:u for a,u in U.items() if a in need or a==8}
        if tan_attr and not g.get('tan'): raise FormatError('the material needs a tangent (attribute %d)'%tan_attr)
    if not crush or 12 not in need and material is not None: g['pos2']=None
    bias,s1,b1,S1,s2,b2,S2=encode(g,tan_attr if material is not None else None,bias); D=lambda b,s,st: [dict(attr=a,type=t,stride=s,comps=k,data=Ref(b,o)) for a,t,k,o in st]
    I=array.array('H',g['tri']); ix=Block('index'); ix.f={'i':I}; v1=Block('vertex'); v1.f={'raw':b1,'position':True,'joined':False}; insert(c,ix); insert(c,v1); st=D(v1,s1,S1)
    if material is not None: v2=Block('vertex',where); v2.f={'raw':b2,'position':False,'joined':False}; insert(c,v2); st+=D(v2,s2,S2)
    return new(c,'mesh',dict(bias=bias,scale=1/128,flags=(7 if g.get('pos2') else 1)|decal<<8,material=material,nidx=len(I),n2=fifo45(I),nverts=len(g['pos']),index=ix,streams=st))
def other_material(c,mesh,material):
    """A second mesh object on the same points and triangles (nothing is stored twice) with another material of the same kind (same program)."""
    return new(c,'mesh',dict(mesh.f,material=material))
def box_of(P):
    """(sphere, 4x4 box) of points, box along the axes."""
    lo=[min(p[k] for p in P) for k in range(3)]; hi=[max(p[k] for p in P) for k in range(3)]; m=[(a+b)/2 for a,b in zip(lo,hi)]; h=[(b-a)/2+.004 for a,b in zip(lo,hi)]
    return (m[0],m[1],m[2],math.sqrt(sum(x*x for x in h))),(h[0],0.,0.,0.,0.,h[1],0.,0.,0.,0.,h[2],0.,m[0],m[1],m[2],1.)
# ================================================================ pictures and materials
def dds(path):
    """(width, height, levels, format number, cube, data) of a DDS file with DXT1/DXT5."""
    b=open(path,'rb').read()
    if b[:4]!=b'DDS ': raise FormatError(path+': no DDS file')
    h,w=struct.unpack_from('<2I',b,12); m=max(1,struct.unpack_from('<I',b,28)[0]); f={b'DXT1':0x86,b'DXT5':0x88}[b[84:88]]; cube=int(struct.unpack_from('<I',b,112)[0]&0x200!=0); return w,h,m,f,cube,b[128:]
def new_picture(c,w,h,mips,fmt,data,area='vram',cube=0):
    """Texture record + data. Pictures of this archive only (for the shared bank: shared_picture)."""
    f=dict(fmt=fmt,mips=mips,dim=2,cube=cube,remap=0xaae4,w=w,h=h,d=1,data=None,pitch=0,half=None); n=texsize(f)
    if len(data)<n: raise FormatError('picture %dx%d with %d levels needs %d bytes, has %d'%(w,h,mips,n,len(data)))
    d=Block('texdata',area); d.f={'raw':bytes(data[:n])}; insert(c,d); f['data']=d
    if mips>1: f['half']=dict(fmt=fmt,mips=mips-1,dim=2,cube=cube,remap=0xaae4,w=max(1,w>>1),h=max(1,h>>1),d=0,data=None,pitch=0)
    return new(c,'texture',f)
def rtt(path):
    """The same six values of a .rtt file of the game (paint files, t_*.rtt of paint_texs.py): 128 byte header, then the levels as in a DDS file."""
    b=open(path,'rb').read(); u,f,z,rm,w,h,d,m,dim=struct.unpack_from('>I2B4H2B',b,0)
    if f not in(6,8) or u!=0x80000000|len(b)-4: raise FormatError(path+': no .rtt file with DXT1/DXT5')
    return w,h,m,0x80|f,int(dim==6),b[128:]
def picture(c,path,area='vram',skip=0):
    """A .dds or .rtt file as a picture of the archive, without its first `skip` levels (rcars/: 1 = half size)."""
    w,h,m,f,q,d=(rtt if path.lower().endswith('.rtt') else dds)(path); b=8 if f&0xdf==0x86 else 16
    if skip and (q or m<=skip): raise FormatError('%s: %d levels can not be left out'%(path,skip))
    for i in range(skip): d=d[((w+3)//4)*((h+3)//4)*b:]; w=max(1,w>>1); h=max(1,h>>1); m-=1
    return new_picture(c,w,h,m,f,d,area,q)
def flat_picture(c,rgba,size=8):
    """One colour everywhere, DXT5 (r,g,b,a 0..255): (255,127,255,127) = normal map without relief."""
    r,g,b,a=rgba; k=(r>>3)<<11|(g>>2)<<5|b>>3; B=bytes((a,a))+bytes(6)+struct.pack('<HHI',k,k,0); n=0; s=size; L=0
    while True:
        n+=((s+3)//4)**2; L+=1
        if s==1: break
        s>>=1
    return new_picture(c,size,size,L,0x88,B*n)
def smaller(c,t,n=1):
    """The same picture without its n largest levels (half, quarter .. size): what rcars/ needs."""
    w,h,b=t['w'],t['h'],8 if t['fmt']&0xdf==0x86 else 16; o=0
    if t['cube'] or isinstance(t['data'],Ref) or t['mips']<=n: raise FormatError('%r can not be made smaller'%t)
    for i in range(n): o+=((w+3)//4)*((h+3)//4)*b; w=max(1,w>>1); h=max(1,h>>1)
    return new_picture(c,w,h,t['mips']-n,t['fmt'],t['data']['raw'][o:],t['data'].area)
def swap(c,change):
    """Puts other pictures into ALL materials of the archive: {old texture object: new one}."""
    n=0
    for m in c.head['table']['materials']:
        for p in m['pass']:
            for v in (p['values'] if p is not None else ()):
                t=v['texture'] if v['kind']==0 else None; k=t.b if isinstance(t,Ref) else t
                if k in change: v['texture']=Ref(change[k],t.o) if isinstance(t,Ref) and change[k]['half'] else change[k]; n+=1
    return n
def shared_picture(c,off):
    """Texture record for a picture of globals/texshare.stt (offset as in ngp.md / models.md): the record of a mesh in the archive that uses it, or a new one."""
    for t in c.all('texture'):
        if isinstance(t['data'],Ref) and t['data'].b.area=='share' and t['data'].o==off: return t
    raise FormatError('no material of this archive uses the shared picture %X: take the record from another archive with graft()'%off)
def pictures(m):
    """{texture object: [(pass, unit, uv attribute or None)]} of a material."""
    r=collections.OrderedDict()
    for i,p in enumerate(m['pass']):
        if p is None: continue
        at={v['at']:v for v in p['values']}
        for x in p['params']:
            v=at.get(x['at'])
            if x['src']==0 and x['kind']==0 and v is not None and v['texture'] is not None: t=v['texture']; r.setdefault(t.b if isinstance(t,Ref) else t,[]).append((i,x['index']>>1))
    return r
def retexture(c,m,change,numbers=None):
    """A copy of a material with other pictures: change = {old texture object: new one}. numbers = {(pass, index of the parameter): (..)} = other constants. The programs stay shared."""
    memo={p['program']:p['program'] for p in m['pass'] if p is not None}
    for t in pictures(m): memo[t]=change.get(t,t)
    memo['own']={}; r=graft(c,m,memo)
    for (i,x),v in (numbers or {}).items():
        p=r['pass'][i]; a=next(q['at'] for q in p['params'] if q['index']==x and q['kind']==1); q=next(q for q in p['values'] if q['at']==a); q['v']=tuple(v)+tuple(q['v'][len(v):])
    return r
def template(c,S,at,units,numbers=None):
    """A material for c after the pattern of the one at address `at` (hex as in paint.md 6.3b) of archive S (may be c itself): same programs and parameter lists.
    units = {picture unit of the match pass (3): texture object of c, or None = the pattern's own picture is copied/used again}; every unit must be named. numbers = {k: value or (..)} = the k-th number of the parameter list (0 = exponent), in all passes.
    Texture objects of c for pictures of the shared bank: bank(c,S,offset)."""
    m=next(b for b in S.all('material') if b.at==at); own={}; change={}; learn(S)
    q=m['pass'][3] or m['pass'][0]; val={v['at']:v for v in q['values']}
    for x in q['params']:
        if x['kind']!=0 or x['src']!=0: continue
        t=val[x['at']]['texture']; t=t.b if isinstance(t,Ref) else t; u=x['index']>>1
        if u not in units: raise FormatError('material %X: unit %d is not named'%(at,u))
        if units[u] is not None: change.setdefault(t,{})[u]=units[u]
    memo={} if S is not c else {p['program']:p['program'] for p in m['pass'] if p is not None}
    if S is c: memo['own']={}; memo.update({t:t for t in pictures(m)})
    r=graft(c,m,memo); back={memo[t]:t for t in pictures(m) if t in memo}                              # then the pictures one by one: two units may show the same one
    for p in r['pass']:
        if p is None: continue
        at_={v['at']:v for v in p['values']}; k=0
        for x in p['params']:
            v=at_.get(x['at'])
            if x['kind']==0 and x['src']==0 and v is not None and v['texture'] is not None:
                t=v['texture']; b=t.b if isinstance(t,Ref) else t; o=back.get(b,b)
                if o in change:
                    d=change[o]; n=d.get(x['index']>>1) if p is r['pass'][3] or len(d)>1 and x['index']>>1 in d else None
                    n=n or next(iter(d.values())); v['texture']=Ref(n,t.o) if isinstance(t,Ref) and n['half'] else n
            elif x['kind']==1 and x['src']==0 and v is not None:
                if numbers and k in numbers:
                    w=numbers[k]; w=tuple(w) if isinstance(w,(tuple,list)) else (w,)
                    if len(w)>len(v['v']): raise FormatError('material %X: number %d has %d values, not %d'%(at,k,len(v['v']),len(w)))
                    v['v']=w+tuple(v['v'][len(w):])
                k+=1
    return r
def bank(c,S,off):
    """Texture object of c for the picture at `off` of the shared bank (always in the memory of the game, nothing is copied); S = an archive that uses it."""
    for t in c.all('texture'):
        if isinstance(t['data'],Ref) and t['data'].b.area=='share' and t['data'].o==off: return t
    return graft(c,shared_picture(S,off))
# ================================================================ the tree
def node(c,t,kids=(),id=0,id2=0,fl=0,**f):
    d=dict(t=t,fl=fl,id=id,id2=id2); d.update(f);
    if t not in LISTS: d['n']=1 if t in(4,0xa) else 0
    if t not in(6,0x12,0x19): d['kids']=list(kids)
    return new(c,'node',d)
def mesh_node(c,mesh,id=0,points=None):
    s,b=box_of(points or mesh_data(mesh)['pos']); return node(c,6,id=id,mesh=mesh,inst=0,skin=0xffff,sphere=s,box=b)
def group(c,kids,id=0): return node(c,9,kids,id)
def mask(c,bits,kid): return node(c,7,[kid],cls=bits)
def place(c,xyz,kids,id=0): return node(c,2,kids,id,move=(xyz[0],xyz[1],xyz[2],1.))
def matrix_node(c,m,kids,id=0,id2=0): return node(c,0xe,kids,id,id2,matrix=tuple(m[i] for i in (0,1,2,4,5,6,8,9,10,12,13,14)))
def lod(c,levels,centre=(0.,0.,0.)):
    """levels = [(near, far, node), ..]"""
    return node(c,1,[new(c,'lod',dict(near=float(a),far=float(b),child=n)) for a,b,n in levels],centre=tuple(centre),inst=0)
def switch(c,kids,id=0): return node(c,0xb,kids,id,inst=0)
def end(c): return node(c,0x12)
def entry(c,kid,id=0,bits=1,sphere=None):
    """A new object of the header's list (type 4): class numbers like 49, or 0 for loose parts. Without sphere: around its meshes."""
    e=node(c,4,[kid],id,col=None,sphere=sphere or (0.,0.,0.,1.),bits=bits,inst=0,annot=None,skels=None,template=None,locators=None); c.head['entries'].append(e)
    if sphere is None: fit_sphere(e,grow=0.)
    return e
def debris(c,d,parts):
    """New list of loose parts for a destruct node (its last state's action). parts = [(entry, centre in car space, half sizes or 4x4 box, turn (x,y,z,w) as -127..127)]. Old parts nobody uses any more fall out in finish()."""
    a=next(s['action'] for s in d['info']['states'] if s['action'] is not None and 'pieces' in s['action'].f); old={z['piece']['entry'] for z in a['pieces']}; L=[]
    for e,C,H,q in parts:
        m=tuple(H) if len(H)==16 else (H[0],0.,0.,0.,0.,H[1],0.,0.,0.,0.,H[2],0.,C[0],C[1],C[2],1.); bx=new(c,'mat44',{'m':m}); L.append({'dir':tuple(q or (0,0,0,127)),'pos':tuple(C),'piece':new(c,'piece',dict(entry=e,box=bx,w=(0,)*7))})
    a.f['pieces']=L; used={z['piece']['entry'] for e in c.head['entries'] for n,b,p in walk(e) if n['t']==0xd for s in n['info']['states'] if s['action'] is not None for z in s['action'].f.get('pieces') or ()}
    c.head['entries'][:]=[e for e in c.head['entries'] if e not in old or e in used]; return a
def parents(top):
    """{node: [parents]} below an entry."""
    r=collections.defaultdict(list)
    for n in {n for n,b,p in walk(top)}:
        for k in (n['kids'] if n['t']!=6 and 'kids' in n else ()):
            k=k['child'] if k is not None and k.kind=='lod' else k
            if k is not None: r[k].append(n)
    return r
def set_kid(n,old,new_):
    for i,k in enumerate(n['kids']):
        if k is old: n['kids'][i]=new_
        elif k is not None and k.kind=='lod' and k['child'] is old: k['child']=new_
def locator(c,e,id,m,parent=None,id2=0):
    """Adds or moves a locator of an entry: matrix m in car space, below parent (a node on the way from the entry; None = the entry's first group). Returns its matrix node."""
    par=parents(e); top=parent or e['kids'][0]
    if top['t'] not in LISTS: raise FormatError('locator: the parent must be a node with a list of children')
    n=matrix_node(c,m,[]); top['kids'].append(n); way=[n]; k=top
    while k is not e: way.append(k); k=par[k][0]
    way.append(e); way.reverse(); P=[]
    for a,b in zip(way[:-1],way[1:]):
        P.append(a)
        if a['t'] in(0xb,0xd,1): P.append(next(i for i,x in enumerate(a['kids']) if x is b or x is not None and x.kind=='lod' and x['child'] is b))
    r=new(c,'record',dict(t=0x15,path=P[1:]+[n] if _short(e) else P+[n],id=id,id2=id2))
    if e['locators'] is None: e['locators']=new(c,'loclist',{'loc':[]})
    L=e['locators']['loc']; L[:]=[x for x in L if not (x['t']==0x15 and x['id']==id and x['id2']==id2)]+[r]; return n
def _short(e):
    """Do the paths of this entry's locators begin with the entry itself?"""
    for r in (e['locators']['loc'] if e['locators'] else ()):
        if r['t']==0x15 and r['path']: return r['path'][0] is not e
    return True
# ================================================================ helpers for whole cars (used by a tool of ours)
class Npz:
    """A numpy .npz file without numpy: z['name'] = flat list row by row, z.rows('name',3) = list of tuples, 'name' in z."""
    def __init__(s,path): import zipfile; s.z=zipfile.ZipFile(path); s.n={x[:-4] for x in s.z.namelist()}; s.got={}
    def __contains__(s,k): return k in s.n
    def __getitem__(s,k):
        if k in s.got: return s.got[k]
        import re
        b=s.z.read(k+'.npy'); n,o=(struct.unpack_from('<H',b,8)[0],10) if b[6]==1 else (struct.unpack_from('<I',b,8)[0],12); h=b[o:o+n].decode('latin1')
        t=re.search(r"'descr': '([^']+)'",h).group(1); w=[int(x) for x in re.search(r"'shape': \(([^)]*)\)",h).group(1).split(',') if x.strip()]
        a=array.array({'<f4':'f','<f8':'d','<i4':'i','<u4':'I','<i8':'q','<u2':'H','<i2':'h','|u1':'B'}[t]); a.frombytes(b[o+n:])
        if "'fortran_order': True" in h and len(w)==2: r,q=w; a=[a[j*r+i] for i in range(r) for j in range(q)]
        s.got[k]=r=list(a); return r
    def rows(s,k,n): a=s[k]; return [tuple(a[i:i+n]) for i in range(0,len(a),n)]
def join(L):
    """One shape out of several. A shape without crushed form keeps its own there, a missing UV set is filled with set 8."""
    L=[g for g in L if g['tri']]; two=any(g.get('pos2') for g in L); U=sorted({a for g in L for a in g['uv']}); r=dict(n=0,pos=[],nrm=[],tan=[],col=[],pos2=[] if two else None,uv={a:[] for a in U},tri=[],w=None)
    for g in L:
        n=len(r['pos']); r['tri']+=[i+n for i in g['tri']]; r['pos']+=g['pos']; r['col']+=g['col']
        for k in ('nrm','tan'): r[k]=r[k]+g[k] if r[k] is not None and g.get(k) else None
        if two: r['pos2']+=g.get('pos2') or g['pos']
        for a in U: r['uv'][a]+=g['uv'].get(a) or g['uv'][8]
    r['n']=len(r['pos']); return r
def under(e,parent,g):
    """A shape given in car space, moved into the space of a node (joints at rest): ready to be hung below it."""
    M=where(e,parent,None); return g if max(abs(a-b) for a,b in zip(M,IDENT))<1e-6 else moved(g,inv(M))
def joints_below(n):
    """Numbers of the joints in a branch of the tree."""
    return {q['joint'] for q,b,p in walk(n) if q['t']==5}
def shift_joint(h,j,by):
    """Moves a joint with everything that hangs on it (and its clips) by a vector (space of its parent; root = car space)."""
    k=h['pose']['move'][4*j+3] or 1.
    for a in range(3): h['bind']['m'][32*j+28+a]+=by[a]/k
def at_rest(h,j):
    """No movement and no turn of joint j in the default pose."""
    h['pose']['move'][4*j:4*j+4]=array.array('f',(0.,0.,0.,1.)); h['pose']['turn'][3*j:3*j+3]=array.array('h',(0,0,0))
def aim_joint(h,j,xyz,x,y,z):
    """Turning point and own axes of joint j (three unit rows in car space): a turn of the joint is then a turn about these axes. For joints without meshes yet."""
    m=h['bind']['m']; N=(*x,0.,*y,0.,*z,0.,*xyz,1.); m[32*j:32*j+16]=array.array('f',inv(N)); m[32*j+16:32*j+32]=array.array('f',N)
def hull(P,rings=26,sides=28,gap=.22,axis=.35):
    """A smooth closed skin round points (x,y,z) of a car: the shield. Long axis y at the height `axis`; u runs round (top = .5), v from tail to nose, as in the shields of the game."""
    y0,y1=min(p[1] for p in P),max(p[1] for p in P); T=2*math.pi; r=[[0.]*sides for i in range(rings)]; f=(y1-y0)/(rings-1)
    for x,y,z in P:
        a=math.atan2(x,z-axis); d=math.hypot(x,z-axis); i=int((y-y0)/f+.5); k=int(a/T*sides+sides+.5)%sides
        if d>r[i][k]: r[i][k]=d
    grow=lambda r: [[max(r[max(0,min(rings-1,i+u))][(k+w)%sides] for u in(-1,0,1) for w in(-1,0,1)) for k in range(sides)] for i in range(rings)]
    soft=lambda r: [[sum(r[max(0,min(rings-1,i+u))][(k+w)%sides]*(2-abs(u))*(2-abs(w)) for u in(-1,0,1) for w in(-1,0,1))/16 for k in range(sides)] for i in range(rings)]
    r=soft(soft(grow(r))); S=[(y0-gap,[v*.55 for v in r[0]])]+[(y0+i*f,[v+gap for v in r[i]]) for i in range(rings)]+[(y1+gap,[v*.55 for v in r[-1]])]; pos=[]; uv=[]; tri=[]; lo,hi=y0-gap-.05,y1+gap+.05
    for y,q in S:
        for k in range(sides+1): a=(k/sides-.5)*T; d=q[(k+sides//2)%sides]; pos.append((d*math.sin(a),y,axis+d*math.cos(a))); uv.append((k/sides,(y-lo)/(hi-lo)))
    n=sides+1
    for i in range(len(S)-1):
        for k in range(sides): a,b,c_,d=i*n+k,i*n+k+1,(i+1)*n+k,(i+1)*n+k+1; tri+=[a,b,c_,b,d,c_]
    for y,row,turn in ((lo,0,1),(hi,len(S)-1,0)):
        for k in range(sides): m=len(pos); pos.append((0.,y,axis)); uv.append(((k+.5)/sides,(y-lo)/(hi-lo))); a,b=row*n+k,row*n+k+1; tri+=[m,b,a] if turn else [m,a,b]
    N={}; key=lambda p: tuple(round(v,4) for v in p)
    for t in range(0,len(tri),3):
        a,b,c_=(pos[v] for v in tri[t:t+3]); e=[v-w for v,w in zip(b,a)]; f_=[v-w for v,w in zip(c_,a)]; m=(e[1]*f_[2]-e[2]*f_[1],e[2]*f_[0]-e[0]*f_[2],e[0]*f_[1]-e[1]*f_[0])
        for p in (a,b,c_): q=N.setdefault(key(p),[0.,0.,0.]); q[0]+=m[0]; q[1]+=m[1]; q[2]+=m[2]
    nrm=[]
    for p in pos: q=N[key(p)]; l=math.sqrt(sum(v*v for v in q)) or 1.; nrm.append(tuple(v/l for v in q))
    g=shape(pos,nrm,{8:uv,9:list(uv)},tri,None,(255,0,0,0))
    if sum(nrm[v][0]*pos[v][0] for v in range(len(pos)))<0: g['tri']=[x for i in range(0,len(tri),3) for x in (tri[i],tri[i+2],tri[i+1])]; g['nrm']=[tuple(-v for v in q) for q in nrm]
    return g
# ================================================================ instance data
def _items(e):
    """Nodes with instance data in the order of the walk: (kind, node, number of the visit)."""
    seen=collections.Counter()
    for n,b,p in walk(e):
        k=HOLDS.get(n['t'])
        if k: yield k,n,seen[n],b; seen[n]+=1
def remember(c):
    """Call before the first change: keeps the start values (switch bytes, matrices, visibility) of all entries with their nodes."""
    c._start={}
    for e in c.head['entries']:
        if not e['template']: continue
        at={x['at']:x for x in e['template']['items']}; c._start[e]={(n,k):at[b+n['inst']-(0x20 if q=='skel' else 0)] for q,n,k,b in _items(e)}
def layout(c,e):
    """Offsets of all instance data of an entry anew, its template, skeleton list and size (rules: ngp.instance_layout). Start values come from remember(); new nodes start with zeros / rest matrices."""
    old=getattr(c,'_start',{}).get(e,{}); T={x['at']:x for x in e['template']['items']} if e['template'] else {}; now={}; heads={}
    for k,n,v,b in _items(e):
        x=old.get((n,v)) or T.get(b+(n['inst'] or 0)-(0x20 if k=='skel' else 0)); x=x if x is not None and x['k']==k and (k!='skel' or x['id']==n['id']) else None
        if k=='skel':
            h=x['head'] if x else n.f.get('head')
            if h is None: raise FormatError('%r is a new skeleton node: put its skeleton into n.f["head"]'%n)
            heads[n]=h
            if x is None: x={'k':k,'id':n['id'],'head':h,'m':array.array('f',IDENT*len(h['slots']['matrix'])),'v':array.array('f',[1.]*len(h['slots']['scalar']))}
        elif x is None or len(x['raw'])!=itemsize(k,n): x={'k':k,'raw':bytes(itemsize(k,n))}
        now[(n,v)]=x
    L,D,size=instance_layout(e,heads); items=[]; moved_={}
    for k,n,o,v,real in L:
        x=dict(now[(n,v)])
        if k=='skel' and 'at' in x: moved_[x['at']]=o
        x['at']=o; items.append(x)
        if v==0: n['inst']=o+(0x20 if k=='skel' else 0)
    for n,d in D.items(): n['delta']=d
    e['inst']=size
    if size>0xffff: raise FormatError('instance data %X is too large'%size)
    for a,b in zip(items,items[1:]):
        if a['at']>=b['at']: raise FormatError('entry %d: %s at %X behind %s at %X (a node is used twice without an F node)'%(e['id'],b['k'],b['at'],a['k'],a['at']))
    if items:
        if e['template'] is None: e['template']=Block('template'); insert(c,e['template'])
        e['template'].f['items']=items
    else: e['template']=None
    sk=[x for x in items if x['k']=='skel']
    if sk:
        if e['skels'] is None: e['skels']=new(c,'skellist',{'ids':[]})
        e['skels'].f['ids']=[{'id':x['id'],'at':x['at']} for x in sk]
    else: e['skels']=None
    for a in ('locators','annot'):
        for r in ((e[a]['loc'] if a=='locators' else [x['rec'] for x in e[a]['links']]) if e[a] else ()):
            if r is not None and r['t']==0x17: r['inst']=moved_.get(r['inst'],r['inst'])
    return size
def renumber(c,old,new_):
    """Another car number: class, its skeleton (node, instance data, links) and its collision leafs. The .hkx needs the same number (hkx_car.py new, "type"). finish() afterwards."""
    e=c.entry(old); n=0
    if e is None or c.entry(new_) is not None: raise FormatError('renumber %d -> %d'%(old,new_))
    e['id']=new_
    for q in {q for q,b,p in walk(e) if q['t']==3 and q['id']==old}: q['id']=new_; n+=1
    for x in list(getattr(c,'_start',{}).get(e,{}).values())+(e['template']['items'] if e['template'] else []):
        if x['k']=='skel' and x['id']==old: x['id']=new_
    for a in ('locators','annot'):
        for r in ((e[a]['loc'] if a=='locators' else [x['rec'] for x in e[a]['links']]) if e[a] else ()):
            if r is not None and r['t']==0x17 and r['id']==old: r['id']=new_
    for b in (reach(e['col']) if e['col'] is not None else ()):
        if b.kind=='col' and b['t']==4 and b['num']==old: b['num']=new_
    return n
def pass_bits(e):
    b=0
    for x in instances(e): b|=x['bits']&0xff
    return b if b!=0xff else 1
def fit_sphere(e,more=(),grow=.02,moves=(),spheres=()):
    """Bounding sphere of an entry around everything it draws near by, plus the points in more and the spheres (x,y,z,r) of its hull (weapons test this sphere first)."""
    P=list(more)
    for x in instances(e,moves,False):
        s,b=x['node']['sphere'],x['node']['box']; M=x['matrix']
        for i in range(8):
            v=[b[12+k]+sum((1 if i>>a&1 else -1)*b[4*a+k] for a in range(3)) for k in range(3)]; P.append(tuple(v[0]*M[k]+v[1]*M[4+k]+v[2]*M[8+k]+M[12+k] for k in range(3)))
    s,b=box_of(P); m=s[:3]; e['sphere']=(m[0],m[1],m[2],max([math.dist(m,p)+grow for p in P]+[math.dist(m,q[:3])+q[3] for q in spheres])); return e['sphere']
def collision(c,path):
    """Puts the collision block of `hkx_car.py new` (x_collision.bin + .json next to it) into the archive, one group per entry number. Returns {entry number: sphere of its hull} for fit_sphere."""
    import json
    J=json.load(open(path+'.json')); a=Archive(); a.mem={'ngp':open(path,'rb').read(),'vram':b''}; a.version=c.version; G={int(k):a.block('col',v['group']) for k,v in J['entries'].items()}; a.run()
    if a.errors: raise FormatError('%s: %s'%(path,a.errors[:3]))
    for i,b in G.items():
        e=c.entry(i)
        if e is None: raise FormatError('no entry %d for a collision group of %s'%(i,path))
        e['col']=graft(c,b,{'own':{}})
    return {int(k):v['sphere_of_the_hull'] for k,v in J['entries'].items()}
def hkx(c,path=None):
    """The .hkx of the archive (or another one: path) tied to the present addresses of the collision leafs. LAST step before save()."""
    import hkx_car as K
    H=K.load(open(path,'rb').read() if path else c.mem['hkx']); r=K.link(H,bytes(c.build()['ngp'])); c.mem['hkx']=bytes(K.save(H)); return r
def finish(c,stamp=None):
    """After all changes: tables, instance data of every entry, pass bits, unused objects away. Returns text."""
    register(c); n=sweep(c); old={}; t=[]
    for e in c.head['entries']:
        a=e['inst']; b=layout(c,e); w=pass_bits(e) if any(True for x in instances(e)) else e['bits']
        if a!=b: t.append('entry %d: instance data %X -> %X'%(e['id'],a,b))
        if w&~e['bits']: t.append('entry %d: pass bits %X -> %X'%(e['id'],e['bits'],w|e['bits'])); e['bits']|=w
    if stamp: c.head['stamp']=stamp
    return '%d unused objects dropped; %s'%(n,'; '.join(t) or 'instance data as before')
# ================================================================ skeletons and clips
def inv(M):
    """inverse of a matrix without shear (turn, place, size)"""
    a=[M[0:3],M[4:7],M[8:11]]; d=a[0][0]*(a[1][1]*a[2][2]-a[1][2]*a[2][1])-a[0][1]*(a[1][0]*a[2][2]-a[1][2]*a[2][0])+a[0][2]*(a[1][0]*a[2][1]-a[1][1]*a[2][0]); k=lambda i,j: a[i%3][j%3]*a[(i+1)%3][(j+1)%3]-a[i%3][(j+1)%3]*a[(i+1)%3][j%3]
    r=[[k(j+1,i+1)/d for j in range(3)] for i in range(3)]; t=M[12:15]; return (r[0][0],r[0][1],r[0][2],0.,r[1][0],r[1][1],r[1][2],0.,r[2][0],r[2][1],r[2][2],0.,-sum(t[q]*r[q][0] for q in range(3)),-sum(t[q]*r[q][1] for q in range(3)),-sum(t[q]*r[q][2] for q in range(3)),1.)
def pivot(h,j): return tuple(h['bind']['m'][32*j+28:32*j+31])
def set_pivot(h,j,xyz):
    """Moves the turning point of joint j to a place in car space. Meshes below it stay where they are (joint at rest = no movement)."""
    m=h['bind']['m']; I,R=tuple(m[32*j:32*j+16]),tuple(m[32*j+16:32*j+32]); K=mul(I,R); N=R[:12]+(xyz[0],xyz[1],xyz[2],1.); m[32*j:32*j+16]=array.array('f',mul(K,inv(N))); m[32*j+16:32*j+32]=array.array('f',N)
def own_pivot(h,j,xyz):
    """Like set_pivot, for meshes given in car space: joint at rest = no movement at all, whatever the donor's own mesh needed (his wheels are drawn from a turned mesh). The turning axes of the joint stay."""
    m=h['bind']['m']; R=tuple(m[32*j+16:32*j+32]); N=R[:12]+(xyz[0],xyz[1],xyz[2],1.); m[32*j:32*j+16]=array.array('f',inv(N)); m[32*j+16:32*j+32]=array.array('f',N)
def shift(h,dj,ds,nj,ns):
    """All offsets into the pose after dj joints / ds visibility numbers were appended (nj, ns = numbers before)."""
    f=lambda o: o if o<16*nj else o+16*dj if o<16*nj+4*ns else o+16*dj+4*ds
    h['slots'].f['scalar']=array.array('H',[f(o) for o in h['slots']['scalar']]); done=set()
    for q in h['clips']:
        if q is None: continue
        a=q['anim']
        if a not in done:
            done.add(a)
            for k in ('sf','ss','af','as'): a.f[k]=array.array('H',[f(o) for o in a[k]])
        for v in q['events']:
            if v['what'] is not None and v['what'] not in done:
                done.add(v['what'])
                for x in v['what']['set']: x['at']=f(x['at'])
def add_joint(c,h,parent,xyz=(0.,0.,0.),matrix=True,visible=False):
    """Appends a joint (parent = its 0-based number, None = root) with its turning point in car space. Returns (joint, matrix slot | None, number of the visibility value | None).
    Clips, events, parents and slots follow; the visibility offsets of the joint nodes of this skeleton are corrected; call finish() afterwards."""
    nj=len(h['parents']['parent']); ns=len(h['pose']['scalar']); nm=len(h['slots']['matrix']); shift(h,1,1 if visible else 0,nj,ns); P=h['pose']
    P['move'].extend((0.,0.,0.,1.)); P['turn'].extend((0,0,0)); h['bind']['m'].extend(IDENT[:12]+(-xyz[0],-xyz[1],-xyz[2],1.)); h['bind']['m'].extend(IDENT[:12]+(xyz[0],xyz[1],xyz[2],1.)); q=h['parents']; q['parent'].append(0 if parent is None else parent+1)
    if nj<64: b=list(q['mask']); b[nj>>4]|=1<<(nj&15); q['mask']=tuple(b)
    if visible: P['scalar'].append(1.); h['slots']['scalar'].append(16*(nj+1)+4*ns)
    q['nchan']=4*(nj+1)+len(P['scalar']); sl=None
    if matrix: sl=nm; h['slots']['matrix'].append(nj+1)
    _more(c,h,matrix,visible); return nj,sl,(ns if visible else None)
def add_slot(c,h,j):
    """A matrix slot for a joint that has none (needed as soon as a mesh hangs on it). Returns its number."""
    h['slots']['matrix'].append(j+1); _more(c,h,True,False); return len(h['slots']['matrix'])-1
def _more(c,h,matrix,visible):
    """The instance data of a skeleton gets one more matrix and/or visibility value: start values, and everything that points behind the matrices. Joint nodes must hang in the tree at this moment."""
    for e in c.head['entries']:
        for x in (e['template']['items'] if e['template'] else ()):
            if x['k']=='skel' and x['head'] is h:
                if matrix: x['m'].extend(IDENT)
                if visible: x['v'].append(1.)
        for st in getattr(c,'_start',{}).get(e,{}).values():
            if st['k']=='skel' and st['head'] is h and not any(st is x for x in (e['template']['items'] if e['template'] else ())):
                if matrix: st['m'].extend(IDENT)
                if visible: st['v'].append(1.)
        if matrix:
            for n in {n for n,b,p in walk(e) if n['t']==5 and any(q['t']==3 and _head(c,e,q) is h for q in p)}:
                if n['visible']!=0xffff: n['visible']+=0x40
    if matrix:                                                                                            # numbers a material takes from the instance (source 2: colour of the shield, clip 601) lie behind the matrices as well
        for x in {id(x):x for m in c.all('material') for p in m['pass'] if p is not None for x in p['params'] if x['src']==2}.values(): x['at']+=0x40
def _head(c,e,n):
    for q,m,k,b in _items(e):
        if m is n: return next((x['head'] for x in e['template']['items'] if x['at']==b+n['inst']-0x20),None)
def joint_node(c,h,j,kids,slot=None,vis=None): return node(c,5,kids,matrix=0xffff if slot is None else slot*0x40,visible=0xffff if vis is None else len(h['slots']['matrix'])*0x40+4*vis,joint=j)
def new_clip(c,h,id,frames,channels,loop=False,auto=False,events=()):
    """channels = {('move',joint,0..3) | ('see',number) | ('turn',joint,0..2): one value or one per frame}: moves in feet (3 = size), turns in degrees. frames at 30 per second.
    events = [(frame, {number of the visibility value: 0/1})]. An existing clip with this number is replaced."""
    nj=len(h['parents']['parent']); ns=len(h['pose']['scalar']); off=lambda k: 16*k[1]+4*k[2] if k[0]=='move' else 16*nj+4*k[1] if k[0]=='see' else 16*nj+4*ns+6*k[1]+2*k[2]
    s16=lambda v: (int(round(v/180*32768))+32768&65535)-32768; A=dict(sf=[],ss=[],af=[],f=[],s=[]); A['as']=[]; mf=[]; ms=[]
    for k,v in sorted(channels.items(),key=lambda q:off(q[0])):
        t=k[0]=='turn'; v=[v]*frames if isinstance(v,(int,float)) else list(v)
        if len(v)!=frames: raise FormatError('clip %d: %r has %d values, not %d'%(id,k,len(v),frames))
        if t: v=[s16(x) for x in v]
        if min(v)==max(v): (A['ss'] if t else A['sf']).append(off(k)); (A['s'] if t else A['f']).append(v[0])
        else: (A['as'] if t else A['af']).append(off(k)); (ms if t else mf).append(v)
    for k in ('sf','ss','af','as'): A[k]=array.array('H',A[k])
    A['f']=array.array('f',A['f']); A['s']=array.array('h',A['s']); A['frames']=[(array.array('f',[v[i] for v in mf]),array.array('h',[v[i] for v in ms])) for i in range(frames)]
    a=new(c,'anim',A); ev=[{'frame':f,'what':new(c,'event',{'set':[{'at':16*nj+4*k,'value':float(x)} for k,x in sorted(d.items())]})} for f,d in events]
    q=new(c,'clip',dict(id=id,nframes=frames,stride=a16(4*len(mf)+2*len(ms)),flags=(1 if loop else 0)|(0x100 if auto else 0),speed=.5,length=2.*(frames-1),anim=a,events=ev))
    h['clips'][:]=sorted([x for x in h['clips'] if x is not None and x['id']!=id]+[q],key=lambda x:x['id']); return q
# ================================================================ checking
LIMIT={'cars':(3300000,7339000),'rcars':(1110000,2620000)}
def lint(c,folder=None,hkx=0):
    """Everything that is known to be needed; list of texts, empty = nothing found."""
    out=[]; P=out.append; o=c.build(); T=c.head['table']; mats=set(T['materials']); progs=set(T['programs']['list']); inorder={b for a in c.order.values() for b in a}
    for b in reach(c.head):
        if b.kind!='extern' and b not in inorder: P('%r is used but not in the file'%b)
    ids=collections.Counter(e['id'] for e in c.head['entries'] if e['id'])
    for i,n in ids.items():
        if n>1 and i not in(49,): P('entry number %d exists %d times'%(i,n))
    for m in c.all('mesh'):
        if m['nidx']%3 or m['nidx']!=len(m['index']['i']) or max(m['index']['i'],default=-1)>=m['nverts']: P('%r: indices'%m)
        for x in m['streams']:
            if len(x['data'].b['raw'])<x['stride']*m['nverts']: P('%r: attribute %d is too short'%(m,x['attr']))
        if m['material'] is None: continue
        if m['material'] not in mats: P('%r: material is not in the table'%m)
        lack=wants(m['material'])-{x['attr'] for x in m['streams']}-{12}
        if m['flags']&0xff==2: lack-={0,2,m['mask']>>8,m['mask']&255}
        if lack: P('%r: the material wants attributes %s, the mesh has none'%(m,sorted(lack)))
        if m['material']['pass'][0] is None: P('%r: material without pass 0'%m)
        for p in m['material']['pass']:
            if p is not None and p['program'] not in progs: P('%r: program is not in the table'%m)
    for e in c.head['entries']:
        if e['id'] and e['id'] not in(971,) and e['bits']&pass_bits(e)!=pass_bits(e): P('entry %d: pass bits %X, needed %X'%(e['id'],e['bits'],pass_bits(e)))
        for n,b,p in walk(e):
            if len([q for q in p if q['t'] in(2,5,0xe,0x11)])>30: P('entry %d: more than 30 matrices above each other'%e['id']); break
            if n['t']==6 and n['mesh']['material'] is None and not any(q['t']==7 and not q['cls']&1 for q in p): P('entry %d: %r without a material is drawn in the picture'%(e['id'],n))
        for x in instances(e,(),False):
            s=x['node']['sphere']; M=x['matrix']; q=[s[0]*M[k]+s[1]*M[4+k]+s[2]*M[8+k]+M[12+k] for k in range(3)]
            if not x['lod'] and x['bits']&1 and math.dist(q,e['sphere'][:3])-s[3]>e['sphere'][3]: P('entry %d: %r lies outside of the sphere of the entry'%(e['id'],x['node']))
    for t in instance_check(c): P(t)
    for t in c.all('texture'):
        if t['data'] is not None and not isinstance(t['data'],Ref) and len(t['data']['raw'])!=texsize(t): P('%r: size of the picture data'%t)
        if t['w']&(t['w']-1) or t['h']&(t['h']-1): P('%r: %dx%d is no power of two'%(t,t['w'],t['h']))
    if folder:
        a,b=LIMIT[folder]; n,v=len(o['ngp'])+hkx,len(o['vram'])
        if n>a: P('.ngp + .hkx %d, at most %d'%(n,a))
        if v>b: P('.vram %d, at most %d'%(v,b))
    return out
# ================================================================ self test
def test(dirs):
    """1 every rigid mesh is taken apart into lists and made again: same bytes?  2 instance data of every entry made again: same numbers?  3 lint on the shipped files."""
    C=collections.Counter(); bad=[]; lints=collections.Counter()
    for d in dirs:
        c=ngp.load(d); nm=os.path.basename(os.path.normpath(d))
        if c.version<=V_SEMI: C['old versions left out']+=1; continue
        for m in c.all('mesh'):
            if m['flags']&0xff==2: C['skinned (not made)']+=1; continue
            g=mesh_data(m); t=[x['attr'] for x in m['streams'] if x['type']==4 and x['attr']>=8]; full=len(m['streams'])>1+('pos2' in g)
            bias,s1,b1,S1,s2,b2,S2=encode(g,t[0] if t else None); C['meshes']+=1
            if bias!=m['bias']: bias,s1,b1,S1,s2,b2,S2=encode(g,t[0] if t else None,m['bias']); C['bias differs (corner on an even number)']+=1
            S=[(x['attr'],x['type'],x['comps'],x['data'].o) for x in m['streams']]; B=[]
            for x in m['streams']:
                if x['data'].b not in B: B.append(x['data'].b)
            ok=B[0]['raw']==b1 and S[:len(S1)]==S1 and (not full or B[1]['raw']==b2 and S[len(S1):]==S2 and m['streams'][-1]['stride']==s2) and fifo45(m['index']['i'])==m['n2']; C['meshes with the same bytes']+=ok
            if not ok: bad.append((nm,hex(m.at)))
            if m['material'] is not None: C['tangent attribute right']+=tangent_attribute(c,m['material'])==(t[0] if t else None); C['meshes with material']+=1
        before=c.build(); remember(c);
        for e in c.head['entries']: layout(c,e)
        after=c.build(); C['archives']+=1; C['archives the same after layout()']+=all(before[k]==after[k] for k in before)
        for t in lint(c): lints[t.split(':')[0] if t.startswith('instance') else ' '.join(w for w in t.split() if not any(ch.isdigit() for ch in w))[:90]]+=1
    print(dict(C)); print('not the same:',bad[:10]); print('lint on shipped files:',lints.most_common(20))
if __name__=='__main__':
    A=sys.argv[1:]
    if A[:1]==['test']: test([d for x in (A[1:] or [os.path.join(os.path.dirname(os.path.abspath(__file__)),'../x/*cars_*')]) for d in sorted(glob.glob(x))])
    elif A[:1]==['lint']: [print(t) for t in lint(ngp.load(A[1]),A[2] if len(A)>2 else None) or ['nothing found']]
    else: print(open(__file__,encoding='utf8').read().split('import sys')[0])
