# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
# Convex hulls in plain Python (no numpy) and the game's own collision block ("Hd", in the .ngp) made from them. Used by hkx_car.py.
#   hull(points)            -> verts, tris (outward, counter-clockwise), planes (n, d with n.v + d = 0 on the face, <= 0 inside; coplanar triangles merged)
#   reduce(points, n)       -> at most n corner points of the hull, least volume lost, mirror pairs (x) removed together
#   hd_mesh(verts,tris,..)  -> bytes of a collision mesh node (type 1)
#   hd_block([...])         -> meshes + leaves + groups of an entry, self-relative, can be put at any 16-aligned place of a .ngp
#   hd_ray(block, at, a, b) -> what a weapon ray hits (same walk as the game: 0x64A730, 0x6459F0, 0x6448E0); for tests
import math,struct
def sub(a,b): return (a[0]-b[0],a[1]-b[1],a[2]-b[2])
def dot(a,b): return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]
def cross(a,b): return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
def norm(a):
    l=math.sqrt(dot(a,a)); return (a[0]/l,a[1]/l,a[2]/l) if l else (0.,0.,0.)
def plane(a,b,c):
    n=norm(cross(sub(b,a),sub(c,a))); return n+(-dot(n,a),)
def pdist(p,v): return p[0]*v[0]+p[1]*v[1]+p[2]*v[2]+p[3]
def raw_hull(P,eps=None):
    """incremental hull: list of triangles (indices into P)"""
    lo=[min(p[k] for p in P) for k in range(3)]; hi=[max(p[k] for p in P) for k in range(3)]
    size=max(hi[k]-lo[k] for k in range(3)); eps=eps or size*1e-6
    ext=[min(range(len(P)),key=lambda i:P[i][k]) for k in range(3)]+[max(range(len(P)),key=lambda i:P[i][k]) for k in range(3)]
    a,b=max(((i,j) for i in ext for j in ext),key=lambda q:math.dist(P[q[0]],P[q[1]]))
    ab=norm(sub(P[b],P[a])); c=max(range(len(P)),key=lambda i:math.dist(cross(sub(P[i],P[a]),ab),(0,0,0)))
    pl=plane(P[a],P[b],P[c]); d=max(range(len(P)),key=lambda i:abs(pdist(pl,P[i])))
    if abs(pdist(pl,P[d]))<=eps: raise ValueError('all points lie in one plane')
    if pdist(pl,P[d])>0: b,c=c,b
    F={}
    def add(i,j,k): F[(i,j,k)]=plane(P[i],P[j],P[k])
    add(a,b,c); add(a,c,d); add(c,b,d); add(b,a,d)
    order=sorted((i for i in range(len(P)) if i not in(a,b,c,d)),key=lambda i:-math.dist(P[i],[(lo[k]+hi[k])/2 for k in range(3)]))
    for i in order:
        v=P[i]; vis=[f for f,p in F.items() if pdist(p,v)>eps]
        if not vis: continue
        E=set()
        for f in vis:
            for e in((f[0],f[1]),(f[1],f[2]),(f[2],f[0])):
                if (e[1],e[0]) in E: E.discard((e[1],e[0]))
                else: E.add(e)
            del F[f]
        for x,y in E: add(x,y,i)
    return list(F)
def hull(points,tol=5e-3):
    """corner points, triangles and merged planes. tol: how far (same unit as the points) a corner may be off a common plane"""
    P=[]; seen=set()
    for p in points:
        k=tuple(round(x,5) for x in p[:3])
        if k not in seen: seen.add(k); P.append(tuple(float(x) for x in p[:3]))
    for _ in range(20):
        T=raw_hull(P); edge={}
        for i,t in enumerate(T):
            for e in((t[0],t[1]),(t[1],t[2]),(t[2],t[0])): edge[e]=i
        N=[cross(sub(P[t[1]],P[t[0]]),sub(P[t[2]],P[t[0]])) for t in T]; done=[None]*len(T); faces=[]
        for s in sorted(range(len(T)),key=lambda i:-dot(N[i],N[i])):          # biggest triangle first; grow over neighbours that stay in its plane
            if done[s] is not None: continue
            g=[s]; done[s]=len(faces); pl=norm(N[s]); pl=pl+(-dot(pl,P[T[s][0]]),); q=[s]
            while q:
                i=q.pop(); t=T[i]
                for e in((t[1],t[0]),(t[2],t[1]),(t[0],t[2])):
                    j=edge.get(e)
                    if j is None or done[j] is not None: continue
                    if all(abs(pdist(pl,P[v]))<=tol for v in T[j]) and dot(norm(N[j]),pl)>0.9: done[j]=len(faces); g.append(j); q.append(j)
            faces.append(g)
        planes=[]; at={}
        for k,g in enumerate(faces):
            n=norm(tuple(sum(N[i][x] for i in g) for x in range(3))); planes.append(n+(-max(dot(n,p) for p in P),))
            for i in g:
                for v in T[i]: at.setdefault(v,set()).add(k)
        keep=sorted(v for v in at if len(at[v])>=3)                               # corners on fewer than 3 faces are inside a face or an edge
        if len(keep)==len(P) or len(keep)<4: break
        P=[P[v] for v in keep]
    return P,T,planes
def volume(P,T):
    o=P[0]; return sum(dot(sub(P[t[0]],o),cross(sub(P[t[1]],o),sub(P[t[2]],o))) for t in T)/6
def reduce(points,n,sym=True,tol=1e-2):
    V,T,_=hull(points,tol)
    if sym:
        V=V+[(-v[0],v[1],v[2]) for v in V]; V,T,_=hull(V,tol)
    P=list(V)
    while len(P)>n:
        T=raw_hull(P); link={}
        for t in T:
            for i in range(3): link.setdefault(t[i],set()).update((t[(i+1)%3],t[(i+2)%3]))
        P2=[]; best=None
        for i in range(len(P)):
            if i not in link: continue
            j=i
            if sym and abs(P[i][0])>1e-4:
                j=min(range(len(P)),key=lambda q:math.dist(P[q],(-P[i][0],P[i][1],P[i][2])))
                if j<i: continue
            loss=0
            for v in {i,j}:
                L=[P[q] for q in link[v] if q not in(i,j)]
                try: a=volume(L+[P[v]],raw_hull(L+[P[v]]))
                except ValueError: a=0
                try: b=volume(L,raw_hull(L))
                except (ValueError,IndexError): b=0
                loss+=a-b
            loss/=len({i,j})
            if best is None or loss<best[0]: best=(loss,{i,j})
        P=[p for i,p in enumerate(P) if i not in best[1]]
    if sym:                                                                         # exact mirror images
        Q=[]
        for p in P:
            if abs(p[0])<1e-4: Q.append((0.,p[1],p[2]))
            elif p[0]>0: Q+=[p,(-p[0],p[1],p[2])]
        P=Q
    return P
# --- the game's own collision ------------------------------------------------------------------------------------------------------------------------------
def hd_mesh(V,T,material=0x5b,limit=8):
    """collision mesh node: header 0x40, tree of 8-byte nodes, triangles {u8 a,b,c, material index}, points f32x3, materials {FFFFFFFF, id}"""
    assert len(V)<=256 and len(T)<=2047
    lo=[min(v[k] for v in V) for k in range(3)]; hi=[max(v[k] for v in V) for k in range(3)]
    for bits in range(0,8):                                                        # finest scale at which everything fits a signed byte
        sc=2.0**(7-bits); bias=[int(round((lo[k]+hi[k]))*sc/2) for k in range(3)]
        if all(math.floor(lo[k]*sc-bias[k])>-126 and math.ceil(hi[k]*sc-bias[k])<126 for k in range(3)): break
    else: raise ValueError('bigger than 126 units')
    box=lambda ts:([math.floor(min(V[i][k] for t in ts for i in T[t][:3])*sc-bias[k]) for k in range(3)],[math.ceil(max(V[i][k] for t in ts for i in T[t][:3])*sc-bias[k]) for k in range(3)])
    nodes=[None]; order=[]; q=[(0,list(range(len(T))))]
    while q:                                                                       # breadth first, both children next to each other
        i,ts=q.pop(0); b=box(ts)
        if len(ts)<=limit and i: nodes[i]=(b,len(ts),True,len(order)); order+=ts; continue
        ce=lambda t,k:sum(V[j][k] for j in T[t][:3]); best=None
        for k in range(3):                                                         # split where the two boxes are smallest (surface x count)
            s=sorted(ts,key=lambda t:ce(t,k))
            for m in range(max(1,len(s)//4),len(s)-len(s)//4):
                c=0
                for part in(s[:m],s[m:]):
                    x,y=box(part); e=[y[j]-x[j] for j in range(3)]; c+=(e[0]*e[1]+e[1]*e[2]+e[2]*e[0])*len(part)
                if best is None or c<best[0]: best=(c,s[:m],s[m:])
        n=len(nodes); nodes+=[None,None]; nodes[i]=(b,2,False,n); q+=[(n,best[1]),(n+1,best[2])]
    a16=lambda x:(x+15)&~15
    pt=a16(0x40+8*len(nodes)); pv=a16(pt+4*len(T)); pm=pv+12*len(V); size=a16(pm+8); o=bytearray(size)
    struct.pack_into('>4B2H2H4I',o,0,1,bits,0x80,0xC1,len(T),0,1,0,size,pv-0x10,pm-0x14,pt-0x18); struct.pack_into('>4i',o,0x20,*bias,0)
    for i,(b,c,leaf,f) in enumerate(nodes): struct.pack_into('>6bH',o,0x40+8*i,*b[0],*b[1],c<<12|(0x800 if leaf else 0)|f)
    for i,t in enumerate(order): o[pt+4*i:pt+4*i+4]=bytes(T[t][:3])+b'\0'
    for i,v in enumerate(V): struct.pack_into('>3f',o,pv+12*i,*v)
    struct.pack_into('>2I',o,pm,0xffffffff,material); return bytes(o)
def hd_leaf(V,number,mask,mesh_rel):
    c=[];h=[]
    for k in range(3):
        a=math.floor(min(v[k] for v in V)*16-1e-3); b=math.ceil(max(v[k] for v in V)*16+1e-3)
        if (b-a)&1: b+=1
        c.append((a+b)//2); h.append((b-a)//2)
    o=bytearray(0x20); u=[x&0xffffff for x in c]
    o[0]=4; o[1:4]=u[0].to_bytes(3,'big'); o[4:6]=(u[1]&0xffff).to_bytes(2,'big'); o[6]=u[1]>>16; o[7]=1; o[8:10]=(u[2]&0xffff).to_bytes(2,'big'); o[10]=u[2]>>16
    struct.pack_into('>4HI2Hi',o,0xc,mask,*h,0,number,0xffff,mesh_rel); return bytes(o)
MASK={49:0x3c,50:0x2c,971:0}
def hd_block(parts):
    """parts: [(number, [(verts,tris),...], material, mask or None)] = one entry of the .ngp each.
    returns bytes, {number: (offset of the group = target of entry+8, [offsets of the leaves = property 2 of the .hkx body])}"""
    o=bytearray(); me=[]
    for num,hs,mat,mask in parts:
        l=[]
        for V,T in hs:
            while len(o)%16: o.append(0)
            l.append(len(o)); o+=hd_mesh(V,T,mat)
        me.append(l)
    R={}
    while len(o)%16: o.append(0)
    for (num,hs,mat,mask),l in zip(parts,me):
        lv=[]; mask=MASK.get(num,0x3e) if mask is None else mask
        for (V,T),m in zip(hs,l): lv.append(len(o)); o+=hd_leaf(V,num,mask,m-(len(o)+0x1c))
        g=len(o); o+=struct.pack('>4B',3,len(lv),0,0)
        for x in lv: o+=struct.pack('>i',x-len(o))
        R[num]=(g,lv)
    while len(o)%16: o.append(0)
    return bytes(o),R
def hd_ray(B,at,p,q,mask=0):
    """nearest hit (t 0..1, number, material, triangle) of the segment p-q with the collision node at offset 'at' of the bytes B"""
    best=[None]; tests=[0]
    s32=lambda a:struct.unpack_from('>i',B,a)[0]; rel=lambda a:a+s32(a)
    def node(a):
        t=B[a]
        if t==3:
            for i in range(B[a+1]): node(rel(a+4+4*i))
        elif t==4:
            m=int.from_bytes(B[a+12:a+14],'big')
            if mask and not mask&m: return
            s24=lambda x:x-(1<<24) if x>>23 else x
            c=[s24(int.from_bytes(B[a+1:a+4],'big'))/16,s24(B[a+6]<<16|int.from_bytes(B[a+4:a+6],'big'))/16,s24(B[a+10]<<16|int.from_bytes(B[a+8:a+10],'big'))/16]; h=[x/16 for x in struct.unpack_from('>3H',B,a+14)]
            if slab(p,q,[c[k]-h[k] for k in range(3)],[c[k]+h[k] for k in range(3)]): mesh(rel(a+0x1c+4*(B[a+7]-1)),int.from_bytes(B[a+0x18:a+0x1a],'big'))
    def slab(p,q,lo,hi):
        t0,t1=0.,1.
        for k in range(3):
            d=q[k]-p[k]
            if abs(d)<1e-12:
                if not lo[k]<=p[k]<=hi[k]: return False
                continue
            x,y=(lo[k]-p[k])/d,(hi[k]-p[k])/d; t0=max(t0,min(x,y)); t1=min(t1,max(x,y))
        return t0<=t1
    def mesh(a,num):
        sc=2.0**(7-B[a+1]); bias=struct.unpack_from('>3i',B,a+0x20); pv,pm,pt=rel(a+0x10),rel(a+0x14),rel(a+0x18); st=B[a+3]>>4
        lo=[min(p[k],q[k])*sc-bias[k]-1 for k in range(3)]; hi=[max(p[k],q[k])*sc-bias[k]+1 for k in range(3)]
        def walk(i):                                                                 # like the game: overlap of the box of the segment, not the segment itself
            v=struct.unpack_from('>6bH',B,a+0x40+8*i)
            if any(v[k]>hi[k] or v[k+3]<lo[k] for k in range(3)): return
            f=v[6]&0x7ff; c=v[6]>>12
            if v[6]&0x800:
                for t in range(f,f+c): tri(t)
            else:
                for j in range(f,f+c): walk(j)
        def tri(t):
            tests[0]+=1; x=B[pt+4*t:pt+4*t+4]; A=[struct.unpack_from('>3f',B,pv+st*x[k]) for k in range(3)]
            d=sub(q,p); e1,e2=sub(A[1],A[0]),sub(A[2],A[0]); n=cross(e1,e2); k=-dot(n,d)
            if k<=1e-12: return                                                       # seen from behind
            s=sub(p,A[0]); w=dot(n,s)/k
            if not 0<=w<=1: return
            m=cross(s,d); u=dot(e2,m)/k; v=-dot(e1,m)/k                                # barycentric
            if u<-1e-9 or v<-1e-9 or u+v>1+1e-9: return
            if best[0] is None or w<best[0][0]: best[0]=(w,num,struct.unpack_from('>I',B,pm+8*x[3]+4)[0],t)
        if B[a+3]&3: walk(0)
        else:
            for t in range(int.from_bytes(B[a+4:a+6],'big')): tri(t)
    node(at); return best[0],tests[0]
