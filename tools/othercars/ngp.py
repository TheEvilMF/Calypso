# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
# Twisted Metal (2012) model archives: .ngp + .ptr + .vram + contents.dat  <->  objects.   Notes: our notes
# Pure Python, no numpy. One description per structure is used for reading AND writing, so nothing can be read without being written back.
#   ngp.py list   <dir> [entry id]      what is in it (scene tree, meshes, materials, textures, clips, sizes)
#   ngp.py check  <dir> [more]          read, write everything anew, compare the four files byte for byte
#   ngp.py write  <dir> <out dir>       the four files written anew
# As a module: c=ngp.load(dir); e=c.entry(914); for i in ngp.instances(e): i['mesh'], i['matrix'] ...; c.save(outdir)
# Export (OBJ/JSON/DDS/PNG) and the numbers per car: ngp_export.py.   New meshes, textures, nodes, parts of other cars: ngp_build.py.   Picture of an export: ngp_render.py
import sys,os,struct,glob,array,collections
LE=sys.byteorder=='little'
class Block:
    """One piece of a file: kind (name of its description), f (its values), at (place in the original file)."""
    __slots__=('kind','f','at','size','area','ctx','gap','data','fix','new')
    def __init__(s,kind,area='ngp',at=None,ctx=None): s.kind=kind; s.area=area; s.at=at; s.ctx=ctx; s.f={}; s.size=0; s.gap=0; s.data=None; s.fix=None; s.new=None
    def __repr__(s): return '<%s %s:%s>'%(s.kind,s.area,'%X'%s.at if s.at is not None else 'new')
    def __getitem__(s,k): return s.f[k]
    def __setitem__(s,k,v): s.f[k]=v
    def __contains__(s,k): return k in s.f
    def get(s,k,d=None): return s.f.get(k,d)
class Ref:
    """Pointer into the middle of a block (or into another file: area 'share')."""
    __slots__=('b','o')
    def __init__(s,b,o=0): s.b=b; s.o=o
    def __repr__(s): return '%r+%X'%(s.b,s.o)
    def __eq__(s,x): return isinstance(x,Ref) and x.b is s.b and x.o==s.o
    def __hash__(s): return hash((id(s.b),s.o))
class FormatError(Exception): pass
# ================================================================ the two directions
class RawF(int): pass                          # f32 bit pattern that Python can not keep as a float (signalling NaN)
class Rd:
    writing=False
    def __init__(s,arc,b): s.a=arc; s.b=b; s.g=arc.mem[b.area]; s.p=b.at; s.ver=arc.version
    def pos(s): return s.p-s.b.at
    def fail(s,t): raise FormatError('%s at %X +%X: %s'%(s.b.kind,s.b.at,s.p-s.b.at,t))
    def get(s,fmt): r=struct.unpack_from('>'+fmt,s.g,s.p); s.p+=struct.calcsize('>'+fmt); return r if len(r)!=1 else r[0]
    def v(s,d,name,fmt):
        p=s.p; r=s.get(fmt)
        if struct.pack('>'+fmt,*(r if isinstance(r,tuple) else (r,)))!=s.g[p:s.p]: s.a.odd.append(('nan',s.b.kind,p,name)); r=tuple(RawF(x) for x in struct.unpack_from('>%dI'%((s.p-p)//4),s.g,p)); r=r if len(r)>1 else r[0]
        d[name]=r; return r
    def const(s,fmt,val):
        r=s.get(fmt)
        if r!=val: s.fail('%s is %r, not %r'%(fmt,r,val))
    def zero(s,n):
        if any(s.g[s.p:s.p+n]): s.fail('%d zero bytes expected: %s'%(n,s.g[s.p:s.p+n].hex()))
        s.p+=n
    def raw(s,d,name,n): d[name]=bytes(s.g[s.p:s.p+n]); s.p+=n
    def arr(s,d,name,t,n):
        a=array.array(t); k=a.itemsize*n; a.frombytes(bytes(s.g[s.p:s.p+k])); s.p+=k
        if LE and a.itemsize>1: a.byteswap()
        d[name]=a; return a
    def count(s,d,name,fmt): return s.get(fmt)
    def items(s,d,name,n,fn):
        L=[]
        for i in range(n): x={}; fn(x); L.append(x)
        d[name]=L
    def derived(s,fmt,fn=None): return s.get(fmt)                                     # a value that follows from the others; written anew by fn(archive)
    def pad(s,al):
        n=-(s.p-s.b.at)%al
        if n: s.zero(n)
    def _t(s,at,kind,ctx,area='ngp'): return s.a.block(kind,at,ctx,area)
    def rel(s,d,name,kind,ctx=None):
        p=s.p; v=s.get('i'); d[name]=s._t(p+v,kind,ctx) if v else None; return d[name]
    def rels(s,d,name,kind,n,ctx=None):
        L=[]
        for i in range(n): p=s.p; v=s.get('i'); L.append(s._t(p+v,kind,ctx) if v else None)
        d[name]=L; return L
    def inner(s,off=0): p=s.p; v=s.get('i'); return p+v-s.b.at if v else 0             # relptr into the block itself
    def ptr(s,d,name,kind,ctx=None):                                                  # word in one of the lists of the .ptr
        p=s.p; v=s.get('I'); k=s.a.where.get(p)
        if k is None:
            if v: s.fail('pointer %X is not in the .ptr'%v)
            d[name]=None
        else:
            s.a.seen.add(p)
            if k in('share','ptb'): d[name]=Ref(s.a.extern(k),v)
            elif kind=='raw': d[name]=(k,v)
            else: d[name]=s._t(v,kind,ctx,k)
        return d[name]
class Wr:
    writing=True
    def __init__(s,arc,b): s.a=arc; s.b=b; s.o=bytearray(); s.fix=[]; s.ver=arc.version
    def pos(s): return len(s.o)
    def v(s,d,name,fmt):
        x=d[name]; t=x if isinstance(x,(tuple,list)) else (x,)
        if t and isinstance(t[0],RawF): s.o+=struct.pack('>%dI'%len(t),*t)
        else: s.o+=struct.pack('>'+fmt,*t)
        return x
    def const(s,fmt,val): s.o+=struct.pack('>'+fmt,*(val if isinstance(val,tuple) else (val,)))
    def zero(s,n): s.o+=bytes(n)
    def raw(s,d,name,n): s.o+=d[name]
    def arr(s,d,name,t,n):
        a=array.array(t,d[name])
        if LE and a.itemsize>1: a.byteswap()
        s.o+=a.tobytes(); return d[name]
    def count(s,d,name,fmt): n=len(d[name]); s.o+=struct.pack('>'+fmt,n); return n
    def items(s,d,name,n,fn):
        for x in d[name]: fn(x)
    def derived(s,fmt,fn=None): s.fix.append((len(s.o),fmt,fn,0)); s.o+=bytes(struct.calcsize('>'+fmt)); return 0
    def pad(s,al): s.o+=bytes(-len(s.o)%al)
    def _f(s,kind,x):
        if x is not None: s.fix.append((len(s.o),kind,x.b if isinstance(x,Ref) else x,x.o if isinstance(x,Ref) else 0))
        s.o+=bytes(4)
    def rel(s,d,name,kind,ctx=None): s._f('rel',d[name]); return d[name]
    def rels(s,d,name,kind,n,ctx=None):
        for x in d[name]: s._f('rel',x)
        return d[name]
    def inner(s,off=0): s.o+=struct.pack('>i',off-len(s.o) if off else 0); return off
    def ptr(s,d,name,kind,ctx=None): s._f('ptr',d[name]); return d[name]
# ================================================================ the structures.  relptr = s32 from its own address, 0 = none
V_MISSILE=0x4BBF4A94; V_SEMI=0x4D7943DC        # the two oldest exporter versions
a16=lambda x:(x+15)&~15
def k_header(s,d):
    s.const('4s',b'ps3\0'); s.v(d,'version','I'); s.v(d,'stamp','I'); s.inner(0x1c); s.rel(d,'table','table'); s.rel(d,'root','node'); s.zero(4)
    n=s.count(d,'entries','I'); s.rels(d,'entries','node',n); s.pad(16)
# ---- scene nodes: u8 type, u8 count, u8 flag, u8 0, u16 id, u16 id2
LISTS={1,2,3,5,9,0xb,0xd,0xe,0xf,0x11,0x1c}
NODE={1:'lod',2:'move',3:'skeleton',4:'entry',5:'joint',6:'mesh',7:'class',9:'group',0xa:'nodeA',0xb:'switch',0xd:'destruct',0xe:'matrix',0xf:'shared',0x10:'cull',0x11:'scale',0x12:'end',0x19:'light',0x1c:'count'}
def k_node(s,d):
    t=s.v(d,'t','B'); n=s.count(d,'kids','B') if t in LISTS else s.v(d,'n','B'); s.v(d,'fl','B'); s.zero(1); s.v(d,'id','H'); s.v(d,'id2','H')
    if t==1: s.v(d,'centre','3f'); s.v(d,'inst','H'); s.const('BB',(1,0)); s.rels(d,'kids','lod',n)        # level of detail
    elif t==2: s.v(d,'move','4f'); s.rels(d,'kids','node',n)
    elif t==3:                                                                                              # skeleton
        s.v(d,'inst','H'); s.v(d,'skel','H')
        if s.ver!=V_MISSILE: s.zero(4)
        s.rels(d,'kids','node',n)
    elif t==4:                                                                                              # entry = a model that can be placed in the world
        s.rel(d,'col','col'); s.rels(d,'kids','node',1); s.v(d,'sphere','4f'); s.v(d,'bits','H'); s.v(d,'inst','H'); s.rel(d,'annot','annot')
        s.rel(d,'skels','skellist'); s.rel(d,'template','template',s.b); s.rel(d,'locators','loclist'); s.zero(4)
    elif t==5: s.v(d,'matrix','H'); s.v(d,'visible','H'); s.v(d,'joint','H'); s.zero(2); s.rels(d,'kids','node',n)
    elif t==6: s.rel(d,'mesh','mesh'); s.v(d,'inst','H'); s.v(d,'skin','H'); s.v(d,'sphere','4f'); s.v(d,'box','16f')
    elif t==7: s.rels(d,'kids','node',1); s.v(d,'cls','H'); s.zero(2)                                       # which passes draw the things below
    elif t==9: s.rels(d,'kids','node',n)
    elif t==0xa: s.rels(d,'kids','node',1); s.rel(d,'aux','node'); n=s.count(d,'planes','I'); s.pad(16); s.planes(d,n)   # a volume: planes {normal, distance} (trailer, boss1)
    elif t==0xb: s.zero(2); s.v(d,'inst','H'); s.rels(d,'kids','node',n)                                    # switch: byte in the instance data = child
    elif t==0xd: s.v(d,'inst','I'); s.rel(d,'info','destruct',n); s.rels(d,'kids','node',n)                 # state of a destructible thing = child
    elif t==0xe: s.v(d,'matrix','12f'); s.rels(d,'kids','node',n)
    elif t==0xf: s.v(d,'delta','i'); s.rels(d,'kids','node',n)                                              # a branch used again: its instance data lies delta further on
    elif t==0x10: s.zero(4); s.rels(d,'kids','node',1); s.v(d,'sphere','4f')
    elif t==0x11: s.v(d,'scale','4f'); s.v(d,'move','4f'); s.rels(d,'kids','node',n)
    elif t==0x12: pass
    elif t==0x19:                                                                                           # light: cone 0 = point light
        s.v(d,'shadow','I'); s.tex(d,'texture'); s.zero(12); s.v(d,'range','f'); s.v(d,'colour','3f'); s.v(d,'cone','f')
        if d['cone']: s.v(d,'dir','4f')                                                                     # dir[3] = inner cone
    elif t==0x1c: s.v(d,'b8','B'); s.zero(1); s.v(d,'inst','H'); s.rels(d,'kids','node',n)                  # like the switch, with a u16 in the instance data
    else: s.fail('node type %X'%t)
    if n==0 and t==5: s.zero(4)                                # there is always room for one child
def k_lod(s,d): s.v(d,'near','f'); s.v(d,'far','f'); s.zero(4); s.rel(d,'child','node')
def k_skellist(s,d):
    n=s.count(d,'ids','H'); s.zero(2)
    def one(x): s.v(x,'id','H'); s.zero(2); s.v(x,'at','I')
    s.items(d,'ids',n,one)
def k_loclist(s,d): n=s.count(d,'loc','H'); s.zero(2); s.rels(d,'loc','record',n)
def k_annot(s,d):                                                                                           # {node, the record that belongs to it}; only boss2 922 and hsemi 999
    n=s.count(d,'links','H'); s.zero(2)
    def one(x): s.rel(x,'node','node'); s.rel(x,'rec','record')
    s.items(d,'links',n,one)
def k_record(s,d):                                                                                          # locator 15, skeleton link 17, collision link 13
    t=s.v(d,'t','B')
    if t==0x15:
        n=s.count(d,'path','B'); s.zero(2); s.v(d,'id','H'); s.v(d,'id2','H')
        if s.writing:
            for x in d['path']: s.const('I',x) if isinstance(x,int) else s._f('rel',x)
        else:
            L=[]; prev=None
            for i in range(n):
                q={}
                if prev in (0xb,0xd,1): s.v(q,'x','I'); prev=None
                else: s.rel(q,'x','node'); prev=s.g[q['x'].at] if q['x'] else None
                L.append(q['x'])
            d['path']=L
    elif t==0x17: s.zero(3); s.v(d,'id','H'); s.zero(2); s.v(d,'inst','I')
    elif t==0x13: s.zero(3); s.v(d,'id','H'); s.v(d,'id2','H'); s.zero(4); s.rel(d,'col','col')
    elif t==0x14:                                                                                           # settings of a scene (only ui.ngp): numbers without or with a name
        s.zero(11); s.v(d,'id','I')
        def one(x):
            if s.writing:
                if x['name'] is not None: s.const('3B',(2,1,len(x['name'])+2)); s.o+=x['name']+b'\0'
                s.const('2B',(1,x['k'])); s.pad(4); s.arr(x,'v','f',x['k'])
            else:
                q=s.get('B')
                if q==0: return False
                x['name']=None
                if q==2:
                    if s.get('B')!=1: s.fail('named value')
                    m=s.get('B')-2; x['name']=bytes(s.g[s.p:s.p+m]); s.p+=m+1; q=s.get('B')
                if q!=1: s.fail('value type %X'%q)
                x['k']=s.get('B'); s.pad(4); s.arr(x,'v','f',x['k'])
            return True
        if s.writing:
            for x in d['set']: one(x)
            s.zero(1)
        else:
            L=[]
            while True:
                x={}
                if not one(x): break
                L.append(x)
            d['set']=L
        s.pad(4)
    else: s.fail('record type %X'%t)
# ---- destruction
def k_destruct(s,d):
    s.zero(9); s.v(d,'health','B'); s.zero(6)
    def one(x): s.v(x,'below','H'); s.v(x,'bodies','H'); s.rel(x,'action','action')
    s.items(d,'states',s.b.ctx,one)
def k_action(s,d):
    t=s.v(d,'t','H'); s.zero(2); s.v(d,'delay','f')
    if t==1: n=s.count(d,'list','I'); s.rels(d,'list','action',n)
    elif t==3:
        s.v(d,'v8','f'); s.v(d,'hC','H'); s.v(d,'bE','2B'); n=s.count(d,'pieces','B'); s.v(d,'b11','7B'); s.v(d,'w18','6I')
        def one(x): s.v(x,'dir','4b'); s.v(x,'pos','3f'); s.rel(x,'piece','piece')
        s.items(d,'pieces',n,one)
    else: s.fail('action type %d'%t)
def k_piece(s,d): s.rel(d,'entry','node'); s.rel(d,'box','mat44'); s.v(d,'w','7I')
def k_mat44(s,d): s.v(d,'m','16f')
# ---- meshes
def k_mesh(s,d):
    if s.ver<=V_SEMI: fl=s.v(d,'flags','I'); s.rel(d,'material','material'); s.v(d,'bias','3f'); s.v(d,'scale','f')
    else: s.v(d,'bias','3f'); s.v(d,'scale','f'); fl=s.v(d,'flags','I'); s.rel(d,'material','material')
    if fl&0xff!=2: s.const('I',8); s.zero(4)
    else:
        s.const('I',0x28); nb=nv=wt=ws=0
        if not s.writing: nb,nv,wt=struct.unpack_from('>HHB',s.g,s.b.at+0x30); ws=struct.unpack_from('>I',s.g,s.b.at+0x2c)[0]
        s.rel(d,'bind','skinbind',nb); s.rel(d,'weights','skinweights',ws); s.rel(d,'skinverts','skinverts',nv*{2:16,3:20}.get(wt,0)); s.zero(4)
        s.v(d,'wsize','I'); s.v(d,'bones','H'); s.v(d,'nskin','H'); s.v(d,'wtype','B'); s.zero(1); s.v(d,'mask','H'); s.zero(8)
    ni=s.v(d,'nidx','I'); s.v(d,'n2','I'); nv=s.v(d,'nverts','H'); ns=s.count(d,'streams','B')
    if s.writing: s.const('B',1 if d['index'].area=='ngp' else 0)
    else: s.get('B')
    s.ptr(d,'index','index',ni)
    def one(x):
        s.v(x,'attr','H'); s.v(x,'type','H'); s.v(x,'stride','B'); s.v(x,'comps','B')
        if s.writing: s.const('B',1 if x['data'].b.area=='ngp' else 0)
        else: s.get('B')
        s.zero(1); s.ptr(x,'data','raw')
    s.items(d,'streams',ns,one)
    if not s.writing: s.a.vertices(d['streams'],nv)
def k_index(s,d): s.arr(d,'i','H',s.b.ctx)
def k_vertex(s,d): s.raw(d,'raw',s.b.ctx); d.setdefault('position',False); d.setdefault('joined',False)                                                                   # interleaved streams of one or more meshes
def k_skinbind(s,d): s.arr(d,'m','f',16*(s.b.ctx or 0))
def k_skinweights(s,d): s.raw(d,'raw',s.b.ctx)
def k_skinverts(s,d): s.raw(d,'raw',s.b.ctx)
# ---- materials
def k_table(s,d):
    if s.writing: n=len(d['programs']['list']); s.const('H',n)
    else: n=s.get('H')
    m=s.count(d,'materials','H'); s.rel(d,'programs','proglist',n); s.rels(d,'materials','material',m)
def k_proglist(s,d): s.rels(d,'list','program',s.b.ctx)
def k_material(s,d): s.v(d,'mask','H'); s.zero(2); s.rels(d,'pass','pass',7 if s.ver>V_SEMI else 6)
def k_program(s,d):
    s.v(d,'nglobal','B'); s.v(d,'ninst','B'); s.v(d,'ndyn','B'); s.v(d,'nmat','B'); s.v(d,'state','I'); n=s.v(d,'size','H'); s.v(d,'vp','H'); s.v(d,'fp','H'); s.v(d,'params','H'); s.raw(d,'raw',n-16)
def k_pass(s,d):
    p=s.rel(d,'program','program'); s.v(d,'num','H'); s.v(d,'prognum','H'); s.v(d,'attrs','H'); s.zero(2); n=s.v(d,'size','H'); do=s.v(d,'data','H')
    def one(x): s.v(x,'index','H'); s.v(x,'kind','B'); s.v(x,'src','B'); s.v(x,'at','H'); s.zero(2)
    s.items(d,'params',s.g[p.at+2]+s.g[p.at+3] if not s.writing else 0,one)
    # the data: textures {relptr record, u32 0, u32 sampler} and constants
    if s.writing: L=d['values']; s.zero(do-s.pos())
    else:
        s.zero(do-s.pos()); P=[x for x in d['params'] if x['src']==0]; ends=sorted(set(x['at'] for x in P)|{n-do})
        L=[{'at':a,'kind':k,'end':min(e for e in ends if e>a)} for a,k in sorted(set((x['at'],x['kind']) for x in P))]; d['values']=L
        if not L and n>do: L.append({'at':0,'kind':1,'end':n-do})
        elif L and L[0]['at']: L.insert(0,{'at':0,'kind':0,'end':L[0]['at']})                                  # texture without a parameter: set by the game
    for x in L:
        m=0
        if x['kind']==0: s.tex(x,'texture'); s.ptr(x,'ptb','ptb'); s.v(x,'sampler','I'); m=12
        if s.writing: k=len(x['v'])
        else:
            k=(x['end']-x['at']-m)//4; x['v']=()
            if (x['end']-x['at']-m)%4 or k<0: s.fail('value of %d bytes'%(x['end']-x['at']))
        if k: s.v(x,'v','%df'%k)
        if k==1 and not s.writing: x['v']=(x['v'],)
def k_texture(s,d):
    """CellGcmTexture (0x18) + 8 zero bytes. Textures of the archive with more than one level are pairs: the full one and the same without its
    largest level; the one that has no data in the files has address 0 (normally the second; the first if the large level is streamed: fodder, trailer)."""
    texrec(s,d,1)
    if s.writing: half=d['half']
    else: q=s.g[s.p:s.p+32]; half=d['half']={} if q[:0x14]==twin(d)[:0x14] or q[:0x12]==twin(d)[:0x12] and q[0x13]==0 else None
    if half is not None: texrec(s,half,0)
def texrec(s,d,full):
    s.v(d,'fmt','B'); s.v(d,'mips','B'); s.v(d,'dim','B'); s.v(d,'cube','B'); s.v(d,'remap','I'); s.v(d,'w','H'); s.v(d,'h','H'); s.v(d,'d','H')
    if s.writing: x=d['data']; s.const('B',1 if x is not None and (x.b if isinstance(x,Ref) else x).area=='ngp' else 0)
    else: s.get('B')
    s.zero(1); s.v(d,'pitch','I'); s.ptr(d,'data','texdata',texsize(d)); s.zero(8)
def twin(d): return struct.pack('>BBBBIHHHBBI',d['fmt'],max(1,d['mips']-1),d['dim'],d['cube'],d['remap'],max(1,d['w']>>1),max(1,d['h']>>1),0,0,0,0)
def _tex_r(s,d,name):
    p=s.p; v=s.get('i')
    if not v: d[name]=None; return None
    half=s.g[p+v+0xc:p+v+0xe]==b'\0\0'                                                                       # depth 0: second record of a pair
    b=s.a.block('texture',p+v-(0x20 if half else 0)); d[name]=Ref(b,0x20) if half else b; return d[name]
def _planes(s,d,n):
    def one(x): s.v(x,'p','4f')
    s.items(d,'planes',n,one)
Rd.planes=Wr.planes=_planes
Rd.tex=_tex_r; Wr.tex=lambda s,d,name: s._f('rel',d[name])
def k_texdata(s,d): s.raw(d,'raw',s.b.ctx)
def k_unknown(s,d): s.raw(d,'raw',s.b.ctx)
# ---- skeletons and clips
def k_skelhead(s,d):
    four=('pose','bind','parents','slots')
    if s.writing:
        s.count(d,'clips','H'); nj=len(d['parents']['parent'])
        for k in four: s.derived('H',lambda a,k=k: len(d[k].data))
        s.const('HH',(nj*0x80,(nj+1)*0x40)); s.v(d,'skel','H')
        for k in four: s.rel(d,k,k)
        s.zero(4); s.rels(d,'clips','clip',0)
    else:
        n=s.get('H'); s.get('4H'); a,b=s.get('HH'); nj=a//0x80
        if b!=(nj+1)*0x40 or a%0x80: s.fail('joint count')
        s.v(d,'skel','H'); p=s.p+8; q=p+s.a.i32(p); ns=struct.unpack_from('>H',s.g,q+2)[0]-4*nj
        for k in four: s.rel(d,k,k,(nj,ns))
        s.zero(4); s.rels(d,'clips','clip',n)
def k_pose(s,d): nj,ns=s.b.ctx or (0,0); s.arr(d,'move','f',4*nj); s.arr(d,'scalar','f',ns); s.arr(d,'turn','h',3*nj); s.pad(16)
def k_bind(s,d): nj=s.b.ctx[0] if not s.writing else len(d['m'])//32; s.const('H',2*nj); s.zero(14); s.arr(d,'m','f',32*nj)
def k_parents(s,d): nj=s.b.ctx[0] if not s.writing else len(d['parent']); s.const('H',nj); s.v(d,'nchan','H'); s.v(d,'mask','4H'); s.arr(d,'parent','H',nj); s.pad(16)
def k_slots(s,d): a=s.count(d,'matrix','H'); b=s.count(d,'scalar','H'); s.arr(d,'matrix','H',a); s.arr(d,'scalar','H',b); s.pad(16)
def animoffs(d): a=(8+2*sum(len(d[k]) for k in ('sf','ss','af','as'))+3)&~3; return a,a16(a+4*len(d['f'])+2*len(d['s']))
def k_clip(s,d):
    s.v(d,'id','H'); n=s.v(d,'nframes','H'); hs=s.derived('H',lambda a: animoffs(d['anim'])[1]); w=s.v(d,'stride','H'); s.zero(1); ne=s.count(d,'events','B'); s.v(d,'flags','H'); s.v(d,'speed','f'); s.v(d,'length','f')
    if s.writing: o1,o2=animoffs(d['anim']); s.rel(d,'anim','anim'); s._f('rel',Ref(d['anim'],o1)); s._f('rel',Ref(d['anim'],o2))
    else:
        s.rel(d,'anim','anim',(n,w)); p=s.p; o1=p+s.get('i')-d['anim'].at; p=s.p; o2=p+s.get('i')-d['anim'].at
        s.a.later.append((s.b,d['anim'],o1,o2,hs))
    if not s.writing: d['events']=[{} for i in range(ne)]
    for x in d['events']: s.v(x,'frame','H')
    s.pad(4)
    for x in d['events']: s.rel(x,'what','event')
def k_anim(s,d):
    n=[s.count(d,k,'H') for k in ('sf','ss','af','as')]
    for k,m in zip(('sf','ss','af','as'),n): s.arr(d,k,'H',m)                                               # offsets in the pose: still f32, still s16, moving f32, moving s16
    s.pad(4); s.arr(d,'f','f',n[0]); s.arr(d,'s','h',n[1]); s.pad(16)
    if s.writing:
        for f,h in d['frames']: s.arr({'x':f},'x','f',0); s.arr({'x':h},'x','h',0); s.pad(16)
    else:
        L=[]; d['frames']=L; o=s.pos()
        for i in range(s.b.ctx[0]):
            x={}; s.arr(x,'f','f',n[2]); s.arr(x,'h','h',n[3]); s.pad(16); L.append((x['f'],x['h']))
        if s.pos()-o!=s.b.ctx[0]*s.b.ctx[1]: s.fail('frame size: %d frames x %d, %s'%(s.b.ctx+(n,)))
    s.pad(16)
def k_event(s,d):                                                                                           # {u16 number of changes, u16 offset in the pose, f32 new value, s32 -1}
    n=struct.unpack_from('>H',s.g,s.p)[0] if not s.writing else len(d['set'])
    def one(x): s.const('H',n); s.v(x,'at','H'); s.v(x,'value','f'); s.const('i',-1)
    s.items(d,'set',n,one); s.pad(16)
# ---- instance data: what every copy of the entry gets for itself (order = first visit of the tree, see instance_items)
ITEM={'lod':(0x20,4),'switch':(1,1),'destruct':(0x20,4),'count':(2,2),'skel':(0,16)}                     # size (destruct: 10 + 8 per state, all cars have 2), alignment
HOLDS={1:'lod',0xb:'switch',0xd:'destruct',0x1c:'count',3:'skel'}
def itemsize(k,n,head=None): return 0x10+8*len(n['kids']) if k=='destruct' else a16(0x20+0x40*len(head['slots']['matrix'])+4*len(head['slots']['scalar'])) if k=='skel' else ITEM[k][0]
def k_template(s,d):
    if s.writing:
        for x in d['items']:
            if x['at']<len(s.o): raise FormatError('%s at %X overlaps what lies before it'%(x['k'],x['at']))
            s.zero(x['at']-len(s.o))
            if x['k']=='skel': k_skelinst(s,x)
            else: s.o+=x['raw']
    else: s.a.templates.append(s.b); s.p+=s.b.ctx['inst']
def k_skelinst(s,x):
    s.zero(4); s.v(x,'id','H'); s.zero(2); s.inner(s.pos()+0x18); s.rel(x,'head','skelhead'); s.zero(16); nm=ns=0
    if not s.writing: q=x['head'].at+0x1c; nm,ns=struct.unpack_from('>HH',s.g,q+s.a.i32(q))
    s.arr(x,'m','f',16*nm); s.arr(x,'v','f',ns); s.pad(16)
# ---- the game's own collision (weapons), see also hkx.md
def k_col(s,d):
    t=s.v(d,'t','B')
    if t==3: n=s.count(d,'kids','B'); m=s.count(d,'kids2','B'); s.zero(1); s.rels(d,'kids','col',n); s.rels(d,'kids2','col',m)
    elif t==4:
        s.v(d,'b1','B'); s.v(d,'cx','h'); s.v(d,'cy','h'); s.v(d,'b6','B'); n=s.count(d,'path','B'); s.v(d,'cz','h'); s.v(d,'hA','H'); s.v(d,'mask','H'); s.v(d,'half','3H'); s.zero(4); s.v(d,'num','H'); s.v(d,'hnd','H')
        if s.writing: s.rels(d,'path','',n)
        else:
            L=[]
            for i in range(n): q={}; b=s.g[s.p+s.a.i32(s.p)]; s.rel(q,'x',('colmesh' if b==1 else 'col') if i==n-1 else 'record' if b in(0x13,0x15,0x17) else 'node'); L.append(q['x'])
            d['path']=L
    elif t==2:                                                                                              # hull made of planes (hsemi 999, boss2 only)
        s.zero(1); s.v(d,'id','H'); s.zero(4); s.inner(0x30); n=s.g[s.b.at+0x30] if not s.writing else (len(d['planes']['p'])//4); s.rel(d,'planes','planes',n)
        P=lambda o: s._f('rel',Ref(d['planes'],16*n+o)) if s.writing else s.get('i')
        s.inner(0x38); P(0); P(4); s.inner(0x34); P(0); s.inner(0x3c); P(4); P(8); s.const('B',n); s.zero(15)
    else: s.fail('collision node %d'%t)
def k_planes(s,d): s.arr(d,'p','f',4*(s.b.ctx or 0)); s.v(d,'a','I'); s.v(d,'b','f')
def k_colmesh(s,d):
    s.const('B',1); s.v(d,'bits','B'); s.v(d,'b2','B'); fl=s.v(d,'b3','B'); st=fl>>4
    if s.writing: nt=len(d['tri'])//4; s.const('H',nt)
    else: nt=s.get('H')
    s.v(d,'w6','H'); nm=s.count(d,'mats','H'); s.zero(2); size=s.derived('I',lambda a: a16(len(s.o))); nn=pt=pv=pm=nv=0
    if s.writing: nn=len(d['tree']); pt=a16(0x40+8*nn); pv=a16(pt+4*nt); pm=pv+4*len(d['vert'])
    pv=s.inner(pv); pm=s.inner(pm); pt=s.inner(pt); s.zero(4); s.v(d,'bias','4i'); s.zero(16)
    if not s.writing and fl&3:
        nn=1; i=0
        while i<nn:
            q=struct.unpack_from('>H',s.g,s.b.at+0x46+8*i)[0]; i+=1
            if not q&0x800: nn=max(nn,(q&0x7ff)+(q>>12))
    s.items(d,'tree',nn,lambda x: (s.v(x,'box','6b'),s.v(x,'w','H'))); s.pad(16)
    if s.pos()!=pt: s.fail('triangles at %X'%pt)
    s.arr(d,'tri','B',4*nt); s.pad(16)
    if s.pos()!=pv: s.fail('points at %X'%pv)
    if not s.writing: nv=1+max(max(d['tri'][4*i:4*i+3]) for i in range(nt))
    s.arr(d,'vert','f',nv*st//4)
    if s.pos()!=pm: s.fail('materials at %X'%pm)
    s.items(d,'mats',nm,lambda x: s.v(x,'w','2I'))
    if not s.writing and a16(s.pos())!=size: s.fail('size %X'%size)
KIND={k[2:]:v for k,v in list(globals().items()) if k.startswith('k_')}
# ================================================================ textures: sizes
BC={0x86:8,0x87:16,0x88:16}; BPP={0x81:1,0x82:2,0x83:2,0x84:2,0x85:4,0x8b:2,0x8e:4,0x8c:8,0x9e:4}
FMT={0x81:'B8',0x82:'A1R5G5B5',0x83:'A4R4G4B4',0x84:'R5G6B5',0x85:'A8R8G8B8',0x86:'DXT1',0x87:'DXT3',0x88:'DXT5',0x8b:'G8B8',0x9e:'D8R8G8B8'}
def levels(d):
    f=d['fmt']&0x9f; L=[]
    for m in range(d['mips']):
        w=max(1,d['w']>>m); h=max(1,d['h']>>m); z=max(1,d['d']>>m) if d['dim']==3 else 1
        if f in BC: n=((w+3)//4)*((h+3)//4)*BC[f]*z
        elif f in BPP: n=(d['pitch'] if d['fmt']&0x20 else w*BPP[f])*h*z
        else: raise FormatError('texture format %02X'%d['fmt'])
        L.append((w,h,n))
    return L
def texsize(d):
    one=sum(n for w,h,n in levels(d)); return one if not d['cube'] else 6*((one+127)&~127)
# ================================================================ the archive
A16={'mat44','material','mesh','pass','texture','colmesh','skinbind','skinverts','skinweights','pose','bind','parents','slots','anim','event','action','planes'}
def start(b,prev,at,root=None):
    """Address of block b when the block before it (prev) ends at address at: the alignment rules of the exporter."""
    k=b.kind; t=b.f.get('t'); al=4; ph=0; q=prev.kind if prev else ''
    if k=='node': al,ph={1:(16,8),2:(16,8),0x11:(16,8),9:(4,0),0xb:(4,0),0xf:(4,0),0x12:(16,0) if q=='destruct' or prev is root is not None else (4,0),0x1c:(4,0),0xd:(4,0),3:(8,0),5:(8,0)}.get(t,(16,0))
    elif k in A16: al=16
    elif k in('index','program','texdata','header'): al=128
    elif k=='vertex':
        if b.f['joined']: return at                                                                         # goes on in the buffer of the block before it
        al=16 if b.f['position'] else 128
    elif k in('annot','loclist'): al,ph=16,8
    elif k=='template': al=max(ITEM[x['k']][1] for x in b['items'])
    elif k=='clip' and q not in('clip','skelhead') or k=='piece' and q not in('piece','destruct') or k=='col' and q=='colmesh': al=16
    elif k=='col' and t==2: al=8
    elif k=='record' and t==0x15: at+=4                                                                     # an empty word goes before it
    return at+(-(at+ph))%al
class Archive:
    def __init__(s): s.mem={}; s.map={}; s.todo=[]; s.where={}; s.seen=set(); s.odd=[]; s.errors=[]; s.templates=[]; s.later=[]; s.ext={}; s.blocks=[]; s.version=0; s.names=[]; s.pos=set()
    # ---- reading
    def i32(s,p): return struct.unpack_from('>i',s.mem['ngp'],p)[0]
    def block(s,kind,at,ctx=None,area='ngp'):
        k=(area,at,kind); b=s.map.get(k)
        if b is None: b=Block(kind,area,at,ctx); s.map[k]=b; s.todo.append(b)
        elif kind in('vertex','index','texdata') and ctx!=b.ctx:
            s.odd.append(('size',kind,area,at,b.ctx,ctx))
            if ctx>b.ctx: b.ctx=ctx; s.todo.append(b)
        return b
    def extern(s,k):
        if k not in s.ext: s.ext[k]=Block('extern',k,0)
        return s.ext[k]
    def vertices(s,streams,nv):
        used=[]
        for x in sorted(streams,key=lambda x:x['data']):
            k,o=x['data']
            for u in used:
                if u[0]==k and u[2]==x['stride'] and u[1]<=o<u[1]+u[2]: x['data']=Ref(u[3],o-u[1]); break
            else: b=s.block('vertex',o,x['stride']*nv,k); used.append((k,o,x['stride'],b)); x['data']=Ref(b,0)
            if x['attr']==0: s.pos.add(b)
    def parse(s):
        s.head=s.block('header',0); s.run()
        for t in s.templates: s.template(t)
        s.run(); s.orphans()
        for c,a,o1,o2,hs in s.later:
            if (o1,o2)!=animoffs(a) or hs!=o2: s.errors.append('clip at %X: offsets %X %X %X, expected %s'%(c.at,o1,o2,hs,animoffs(a)))
        s.arrange()
    def orphans(s):
        """Things no pointer leads to: class nodes behind entries, meshes that were dropped. Found by the gaps they leave."""
        g=s.mem['ngp']; s.lost=[]
        for turn in range(20):
            B=sorted((b for b in s.map.values() if b.area=='ngp'),key=lambda b:(b.at,b.size)); at=0; prev=None; new=0
            for b in B:
                if b.at>at and any(g[at:b.at]):
                    q=at
                    while not any(g[q:q+4]): q+=4
                    k=None
                    if prev.kind=='node' and g[q]==7: k='node'
                    elif prev.kind=='mesh': k='mesh'; q=(at+15)&~15
                    elif prev.kind=='texture': k='texture'
                    if k and (('ngp',q,k) not in s.map): s.lost.append(s.block(k,q)); new=1
                if b.at+b.size>=at: at=b.at+b.size; prev=b
            if not new: break
            s.run()
    def arrange(s):
        """Blocks in file order; b.gap = zero bytes in front of a block that the rules do not explain (few, 4..12 bytes)."""
        s.order={}; s.tail={}; s.unknown=[]
        for area in ('ngp','vram'):
            B=sorted((b for b in s.map.values() if b.area==area),key=lambda b:(b.at,b.size)); g=s.mem[area]; at=0x80 if area=='vram' else 0; prev=None; L=[]
            for b in B:
                if b.kind=='vertex': b.f['position']=b in s.pos; b.f['joined']=b.at==at and b.at%128!=0 and b not in s.pos
                if b.at>at and any(g[at:b.at]): u=Block('unknown',area,at,b.at-at); u.f['raw']=g[at:b.at]; u.size=b.at-at; L.append(u); s.unknown.append(u); at=b.at; prev=u
                w=start(b,prev,at,s.head['root']); b.gap=b.at-w; L.append(b); at=b.at+b.size; prev=b
                if b.gap<0: s.errors.append('%r overlaps the block before it (%d)'%(b,b.gap))
            if any(g[at:]): u=Block('unknown',area,at,len(g)-at); u.f['raw']=g[at:]; u.size=len(g)-at; L.append(u); s.unknown.append(u); at=len(g)
            s.tail[area]=len(g)-at; s.order[area]=L
    def run(s):
        while s.todo:
            b=s.todo.pop(); r=Rd(s,b); b.f={}
            try:
                if not 0<=b.at<len(s.mem[b.area]): raise FormatError('outside of the file')
                KIND[b.kind](r,b.f); b.size=r.p-b.at
            except (FormatError,struct.error,IndexError,ValueError,TypeError,KeyError) as e: s.errors.append('%s %s:%X: %s'%(b.kind,b.area,b.at,e or repr(e))); b.size=0
    def template(s,b):
        r=Rd(s,b); L=[]; b.f['items']=L
        for k,at,node in instance_items(b.ctx,b):
            r.p=b.at+at; x={'k':k,'at':at}
            if k=='skel':
                try: k_skelinst(SubRd(s,b,at),x)
                except (FormatError,struct.error) as e: s.errors.append('skeleton instance %X+%X: %s'%(b.at,at,e)); continue
            else: r.raw(x,'raw',itemsize(k,node))
            L.append(x)
    # ---- writing
    def build(s):
        """The four files as bytes: {'ngp','vram','ptr','contents'}; every address, size and list is computed anew."""
        out={}; lists={k:[] for k in ('ngp','vram','ptb','share')}
        for area in ('ngp','vram'):
            for b in s.order[area]: w=Wr(s,b); KIND[b.kind](w,b.f); b.data=w.o; b.fix=w.fix
            at=0x80 if area=='vram' else 0; prev=None
            for b in s.order[area]: b.new=start(b,prev,at,s.head['root'])+b.gap; at=b.new+len(b.data); prev=b
            out[area]=bytearray(at+s.tail[area])
        out['vram'][0:16]=struct.pack('>4I',s.head['stamp'],0,0,0); out['vram'][16:16+len(VTEXT)]=VTEXT
        # order in the lists of the .ptr: textures of the materials, then the meshes (they lie in the order of their first use by the nodes as those lie in the file); the texture of
        # a light comes where the light stands among the nodes; ptb list: by target
        tex=lambda x: x.b if isinstance(x,Ref) else x
        used={tex(v['texture']) for b in s.order['ngp'] if b.kind=='pass' for v in b['values'] if v['kind']==0}; light={}; last=0
        for n in s.order['ngp']:
            if n.kind!='node': continue
            if n['t']==6: last=max(last,n['mesh'].new+len(n['mesh'].data)-1)
            elif n['t']==0x19 and n['texture'] is not None and tex(n['texture']) not in used: light.setdefault(tex(n['texture']),last)
        def key(b,o,x,off): return (off,b.new+o) if x.area=='ptb' else (1,b.new+o) if b.kind!='texture' else (1,light[b]) if b in light else (0,b.new+o)
        for area in ('ngp','vram'):
            for b in s.order[area]:
                D=b.data
                for o,kind,x,off in b.fix:
                    if kind=='rel':
                        if x.new is None: raise FormatError('%r points to %r, which is not in the file'%(b,x))
                        struct.pack_into('>i',D,o,x.new+off-b.new-o)
                    elif kind=='ptr': struct.pack_into('>I',D,o,off+(x.new if x.kind!='extern' else 0)); lists[x.area].append((key(b,o,x,off),b.new+o))
                    else: struct.pack_into('>'+kind,D,o,x(s))
                out[area][b.new:b.new+len(D)]=D
        h=struct.pack('>6I',s.head['stamp'],len(lists['share']),len(lists['ptb']),len(lists['vram']),len(lists['ngp']),0)
        for k in ('ngp','vram','ptb','share'): L=[p for q,p in sorted(lists[k])]; h+=struct.pack('>%dI'%len(L),*L)
        out['ptr']=h; c=b''
        for e in s.names:
            n=len(out[e['ext']]) if e['ext'] in out else len(s.mem[e['ext']]) if e['ext'] in s.mem else e['size']; c+=struct.pack('<20s8sIIQ',e['name'].encode(),e['ext'].encode(),0,n,e['time'])
        out['contents']=c; return out
    def save(s,d):
        """Writes the archive into a folder. Files this module does not understand (.hkx .ptb .dram) are copied; property 2 of the bodies in the .hkx holds
        addresses of collision leafs of the .ngp and must be corrected when those move: moved() gives the list."""
        os.makedirs(d,exist_ok=True); out=s.build()
        for e in s.names: open(os.path.join(d,e['name']+'.'+e['ext']),'wb').write(out.get(e['ext']) or s.mem[e['ext']])
        open(os.path.join(d,'contents.dat'),'wb').write(out['contents'])
    def moved(s): return {b.at:b.new for b in s.order['ngp'] if b.kind=='col' and b.at is not None and b.at!=b.new}
    # ---- finding things
    def entry(s,id):
        for e in s.head['entries']:
            if e['id']==id: return e
    def all(s,kind): return [b for a in ('ngp','vram') for b in s.order[a] if b.kind==kind]
VTEXT=b"This space intentionally left blank ('cause we have to pad to 8 quadwords)"
class SubRd(Rd):
    def __init__(s,arc,b,off): Rd.__init__(s,arc,b); s.p=b.at+off; s.base=b.at+off
    def pos(s): return s.p-s.b.at
def walk(node,base=0,path=()):
    """Every node below (and including) this one in the order of the file format, a shared branch once per use: (node, instance base, parents)."""
    st=[(node,base,())]
    while st:
        n,b,p=st.pop(); yield n,b,p
        if n['t']==0xf: b+=n['delta']
        q=p+(n,)
        for k in reversed(n['kids'] if n['t']!=6 and 'kids' in n else ()):
            if k is None: continue
            if k.kind=='lod': k=k['child']
            if k is not None: st.append((k,b,q))
def instance_items(entry,tmpl=None):
    """What the instance data of an entry consists of: (kind, offset, node), first visit first."""
    L=[]; sk={x['at']:x['id'] for x in (entry['skels']['ids'] if entry['skels'] else ())}; seen=set()
    for n,b,p in walk(entry):
        t=n['t']
        if t==1: k='lod',b+n['inst']
        elif t==0xb: k='switch',b+n['inst']
        elif t==0xd: k='destruct',b+n['inst']
        elif t==0x1c: k='count',b+n['inst']
        elif t==3: k='skel',b+n['inst']-0x20
        else: continue
        if k not in seen: seen.add(k); L.append((k[0],k[1],n))
    return L
# ================================================================ geometry: matrices are 16 floats, row vectors (p' = p*M), rows = images of x, y, z, then the place
IDENT=(1.,0.,0.,0.,0.,1.,0.,0.,0.,0.,1.,0.,0.,0.,0.,1.)
def mul(a,b): return tuple(a[i]*b[j]+a[i+1]*b[4+j]+a[i+2]*b[8+j]+a[i+3]*b[12+j] for i in (0,4,8,12) for j in range(4))
def turn(x,y,z,xyz):
    """angles of a pose (radians): X then Y then Z, or (bit of the joint in parents.mask clear) Z then X then Y"""
    import math
    cx,sx,cy,sy,cz,sz=math.cos(x),math.sin(x),math.cos(y),math.sin(y),math.cos(z),math.sin(z)
    X=(1,0,0,0,0,cx,sx,0,0,-sx,cx,0,0,0,0,1); Y=(cy,0,-sy,0,0,1,0,0,sy,0,cy,0,0,0,0,1); Z=(cz,sz,0,0,-sz,cz,0,0,0,0,1,0,0,0,0,1)
    return mul(mul(X,Y),Z) if xyz else mul(mul(Z,X),Y)
def pose(head,moves=()):
    """The numbers of a pose: (move [x,y,z,size per joint], scalars, turn [s16 x3 per joint]). moves = [(clip number or clip object, phase 0..1)] put on the default pose one after the other; None = rest pose (all joints as in the bind matrices)."""
    P=head['pose']; mv=list(P['move']); sc=list(P['scalar']); tu=list(P['turn']); nm=len(mv); ns=len(sc)
    if moves is None: return [0.,0.,0.,1.]*(nm//4),sc,[0]*len(tu)                                     # rest pose: nothing turned or moved
    def put(o,v):
        if o<4*nm: mv[o//4]=v
        elif o<4*(nm+ns): sc[o//4-nm]=v
        else: tu[(o-4*(nm+ns))//2]=v
    for num,phase in moves:
        c=num if isinstance(num,Block) else next((c for c in head['clips'] if c is not None and c['id']==num),None)
        if c is None: continue
        A=c['anim']; n=c['nframes']; x=phase*(n-1); k=max(0,min(int(x),n-2)); x-=k; (f0,h0),(f1,h1)=A['frames'][k],A['frames'][min(k+1,n-1)]
        for o,v in zip(A['sf'],A['f']): put(o,v)
        for o,v in zip(A['ss'],A['s']): put(o,v)
        for o,u,v in zip(A['af'],f0,f1): put(o,u+(v-u)*x)
        for o,u,v in zip(A['as'],h0,h1): put(o,(u+((((v-u+32768)&65535)-32768)*int(x*32768)>>15)+32768&65535)-32768)                 # the short way round, 15 bits of the fraction, rounded down (0x67B540)
    return mv,sc,tu
def pose_matrices(head,moves=()):
    """Matrix of every slot of a skeleton: size*(inverse bind * turn * rest place) + move, times the matrix of the parent. (equal to the game's own code 0x67B7A0 / 0x67B540 for every clip of every car: ngp_game.py anim)"""
    import math
    mv,sc,tu=pose(head,moves); par=head['parents']; B=head['bind']['m']; W=[IDENT]
    for i in range(len(par['parent'])):
        r=[v*math.pi/32768 for v in tu[3*i:3*i+3]]; xyz=i>=64 or par['mask'][i>>4]>>(i&15)&1
        m=mul(mul(tuple(B[32*i:32*i+16]),turn(*r,xyz)),tuple(B[32*i+16:32*i+32])); z=mv[4*i+3]; m=[v*z for v in m]                    # w too: the shift of a moved parent is multiplied by the size of the child (0x67B7A0)
        for k in range(3): m[12+k]+=mv[4*i+k]
        W.append(mul(m,W[par['parent'][i]]))
    return [W[j][:15]+(1.,) for j in head['slots']['matrix']],sc                    # the game leaves the size in [15]; its readers (drawing 0x3BF850, locators 0x3C9C08) take 1 there
def instances(entry,moves=(),hidden=True):
    """Every place where a mesh is drawn: dict(node, mesh, matrix, bits [pass bits of all masks on the way: 1 picture, 2 sun shadow, 0x10 second depth map], lod [(node,index,near,far)],
    switch [(node,child)], joint (number or None), shown (False: hidden joint, or a switch/destructible branch that is not the state in the file), skin (matrices of a skinned mesh: bone k = slot k of the skeleton), bound (the joint in whose space the sphere and box of a skinned mesh are), path)."""
    T=entry['template']; items={x['at']:x for x in T['items']} if T else {}; poses={}; out=[]
    def go(n,m,base,q):
        if n is None: return
        t=n['t']; q=dict(q,path=q['path']+(n,)); K=n['kids'] if t!=6 and 'kids' in n else ()
        if t==6: out.append(dict(q,node=n,mesh=n['mesh'],matrix=m,skin=q['mats'] if n['mesh']['flags']&0xff==2 else None, bound=q['mats'][n['skin']//0x40] if n['skin']!=0xffff and q['mats'] else None)); return
        if t==1:
            for i,k in enumerate(K):
                if k is not None: go(k['child'],m,base,dict(q,lod=q['lod']+[(n,i,k['near'],k['far'])]))
            return
        if t in(0xb,0xd,0x1c):
            x=items.get(base+n['inst']); st=0 if x is None or t==0xd else x['raw'][-1]
            for i,k in enumerate(K): go(k,m,base,dict(q,switch=q['switch']+[(n,i)],shown=q['shown'] and (i==st or t==0x1c)))
            return
        if t==2: m=mul(IDENT[:12]+tuple(n['move'][:3])+(1.,),m)
        elif t==0xe: v=n['matrix']; m=mul((v[0],v[1],v[2],0.,v[3],v[4],v[5],0.,v[6],v[7],v[8],0.,v[9],v[10],v[11],1.),m)
        elif t==0x11: a=n['scale']; b=n['move']; m=mul((a[0],0.,0.,0.,0.,a[1],0.,0.,0.,0.,a[2],0.,b[0],b[1],b[2],1.),m)
        elif t==7: q['bits']=q['bits']&n['cls']
        elif t==0xf: base+=n['delta']
        elif t==3:
            at=base+n['inst']-0x20
            if at not in poses: poses[at]=pose_matrices(items[at]['head'],moves) if at in items else ([],[])
            q['mats'],q['vis']=poses[at]
        elif t==5:
            if n['matrix']!=0xffff: m=mul(q['mats'][n['matrix']//0x40],m); q['joint']=n['joint']
            if n['visible']!=0xffff and abs(q['vis'][(n['visible']-0x40*len(q['mats']))//4])<1e-6: q['shown']=False
        for k in K: go(k,m,base,q)
    go(entry,IDENT,0,dict(path=(),bits=0xffff,lod=[],switch=[],joint=None,shown=True,mats=[],vis=[]))
    return out if hidden else [x for x in out if x['shown']]
def where(entry,node,moves=()):
    """The matrix that holds for what hangs below a node (first way to it). moves=None: rest pose. A mesh given in car space hangs there right after moving it by the inverse."""
    T=entry['template']; items={x['at']:x for x in T['items']} if T else {}
    for n,base,p in walk(entry):
        if n is not node: continue
        m=IDENT; mats=[]; base=0
        for q in p+(n,):
            t=q['t']
            if t==2: m=mul(IDENT[:12]+tuple(q['move'][:3])+(1.,),m)
            elif t==0xe: v=q['matrix']; m=mul((v[0],v[1],v[2],0.,v[3],v[4],v[5],0.,v[6],v[7],v[8],0.,v[9],v[10],v[11],1.),m)
            elif t==0x11: a=q['scale']; b=q['move']; m=mul((a[0],0.,0.,0.,0.,a[1],0.,0.,0.,0.,a[2],0.,b[0],b[1],b[2],1.),m)
            elif t==0xf: base+=q['delta']
            elif t==3: mats=pose_matrices(items[base+q['inst']-0x20]['head'],moves)[0]
            elif t==5 and q['matrix']!=0xffff: m=mul(mats[q['matrix']//0x40],m)
        return m
ATTR={0:'pos',12:'pos2',2:'nrm',3:'col',4:'col2'}                                                          # 8.. = uv sets, then the tangent (UB4) on the next number; 12 = second position when s16x3 (tangent then 13)
def mesh_data(m,skin=None):
    """A mesh as lists: tri (corner numbers), pos, pos2 (crushed shape), nrm, tan (x,y,z,sign), col (r,g,b,a 0..255), uv {attribute: [(u,v)]}, w (skinned: [(bone, weight)..] per vertex)"""
    n=m['nverts']; r={'n':n,'uv':{},'w':None}; i=m['index']['i']; r['tri']=list(i[:m['nidx']]); b=m['bias']; k=m['scale']
    for x in m['streams']:
        B=x['data'].b['raw']; o=x['data'].o; st=x['stride']; a=x['attr']; e=n*st+o
        if x['type']==5: s=struct.Struct('>3h'); v=[s.unpack_from(B,p) for p in range(o,e,st)]; v=[(X*k+b[0],Y*k+b[1],Z*k+b[2]) for X,Y,Z in v]
        elif x['type']==3: s=struct.Struct('>%de'%x['comps']); v=[s.unpack_from(B,p) for p in range(o,e,st)]
        elif x['type']==4: v=[tuple(B[p:p+x['comps']]) for p in range(o,e,st)]
        else: raise FormatError('vertex type %d'%x['type'])
        if a in ATTR and (a!=12 or x['type']==5): r[ATTR[a]]=[tuple(c/127.5-1 for c in q) for q in v] if a==2 else v
        elif x['type']==4: r['tan']=[(q[0]/127.5-1,q[1]/127.5-1,q[2]/127.5-1,1. if q[3]>127 else -1.) for q in v]
        else: r['uv'][a]=v
    if m['flags']&0xff==2:
        w=m['weights']['raw']; S=m['skinverts']['raw']; st={2:16,3:20}[m['wtype']]; p=0; W=[]; P=[]; N=[]; T=[]
        for j in range(m['nskin']):
            c=w[p]; ws=list(w[p+1:p+c]); W.append([(z,y/255.) for z,y in zip(w[p+c:p+2*c],ws+[255-sum(ws)])]); p+=2*c; q=S[st*j:st*j+st]
            P.append(struct.unpack_from('>3f',q)); N.append(tuple(v/127.5-1 for v in q[12:15]))
            if st==20: T.append(tuple(v/127.5-1 for v in q[16:19])+(1. if q[19]>127 else -1.,))
        if skin:
            bi=m['bind']['m']; M=[mul(tuple(bi[16*j:16*j+16]),skin[j]) for j in range(m['bones'])]
            def go(v,ws,place): s=[sum(f*(v[0]*M[z][c]+v[1]*M[z][4+c]+v[2]*M[z][8+c]+place*M[z][12+c]) for z,f in ws) for c in range(3)]; return tuple(s)
            P=[go(v,q,1) for v,q in zip(P,W)]; N=[go(v,q,0) for v,q in zip(N,W)]; T=[go(v,q,0)+(v[3],) for v,q in zip(T,W)]
        r['pos']=P; r['nrm']=N; r['w']=W
        if T: r['tan']=T
    return r
def load(d):
    c=Archive(); c.dir=d; b=open(os.path.join(d,'contents.dat'),'rb').read()
    if len(b)%0x2c: raise FormatError('contents.dat')
    for i in range(0,len(b),0x2c):
        nm=b[i:i+0x14].split(b'\0')[0].decode(); ex=b[i+0x14:i+0x1c].split(b'\0')[0].decode(); z,sz,t=struct.unpack_from('<IIQ',b,i+0x1c); c.names.append(dict(name=nm,ext=ex,size=sz,time=t,raw=b[i:i+0x1c]))
        if z: raise FormatError('contents.dat: +1C')
        c.mem[ex]=open(os.path.join(d,nm+'.'+ex),'rb').read()
        if len(c.mem[ex])!=sz: c.odd.append(('contents size',ex,sz,len(c.mem[ex])))
    p=c.mem['ptr']; h=struct.unpack_from('>6I',p,0); L=struct.unpack_from('>%dI'%((len(p)-24)//4),p,24); c.stamp=h[0]
    if h[5]: raise FormatError('imports')
    k=0; c.lists={}
    for nm,n in (('ngp',h[4]),('vram',h[3]),('ptb',h[2]),('share',h[1])):
        c.lists[nm]=L[k:k+n]
        for x in L[k:k+n]: c.where[x]=nm
        k+=n
    if 4*k+24!=len(p): raise FormatError('.ptr length')
    c.version=struct.unpack_from('>I',c.mem['ngp'],4)[0]; c.parse(); return c
def check(dirs):
    tot=collections.Counter()
    for d in dirs:
        c=load(d); o=c.build(); nm=os.path.basename(os.path.normpath(d)); res=[]
        c.mem['contents']=open(os.path.join(d,'contents.dat'),'rb').read()
        for k in ('ngp','ptr','vram','contents'):
            x,y=bytes(o[k]),c.mem[k]; tot['files']+=1
            if x!=y: q=next((i for i in range(min(len(x),len(y))) if x[i]!=y[i]),min(len(x),len(y))); res.append('%s DIFFERENT from %X on (length %d, original %d)'%(k,q,len(x),len(y)))
            else: tot['files equal']+=1; tot['bytes equal']+=len(x)
        u=sum(b.size for b in c.unknown); g=[b for a in c.order.values() for b in a if b.gap]; tot['blocks']+=sum(len(a) for a in c.order.values()); tot['unknown bytes']+=u; tot['odd gaps']+=len(g); tot['lost blocks']+=len(c.lost)
        bad=[x for x in instance_check(c)]
        print('%-16s %s  blocks %5d  not understood %d bytes  odd gaps %d  without a user %d%s'%(nm,'ALL FOUR EQUAL' if not res else '; '.join(res),sum(len(a) for a in c.order.values()),u,len(g),len(c.lost),''.join('  !! '+e for e in (c.errors+c.odd+bad)[:4])))
    print(dict(tot))
def instance_layout(entry,heads=None):
    """Where the exporter puts the instance data: ([(kind, node, offset, number of the visit, offset by the file)], {F node: distance}, size). Order = walk of the tree. An F node whose branch
    was walked before gets the distance between the first item of the branch then and the counter now, rounded up to the alignment of the branch; its offset + distance = the place.
    heads: {node 3: skeleton}, default = the ones of the present template."""
    L=[]; D={}; first={}; visits={}; at=0; T={x['at']:x for x in entry['template']['items']} if entry['template'] else {}
    def go(n,base,old):
        nonlocal at
        t=n['t']; k=HOLDS.get(t)
        if k:
            real=n['inst']+old-(0x20 if k=='skel' else 0); h=(heads[n] if heads and n in heads else T[real]['head']) if k=='skel' else None
            o=first[n]+base if n in first else at+-at%ITEM[k][1]; first.setdefault(n,o); L.append((k,n,o,visits.get(n,0),real)); visits[n]=visits.get(n,0)+1; at=max(at,o+itemsize(k,n,h))
        if t==0xf:
            if n not in D:
                I=[m for m,b,p in walk(n['kids'][0]) if m['t'] in HOLDS]; D[n]=0
                if I and I[0] in first: al=max(ITEM[HOLDS[m['t']]][1] for m in I); d=at-first[I[0]]; D[n]=d+-d%al
            base+=D[n]; old+=n['delta']
        for z in (n['kids'] if t!=6 and 'kids' in n else ()):
            if z is not None and z.kind=='lod': z=z['child']
            if z is not None: go(z,base,old)
    go(entry,0,0); return L,D,at
def instance_check(c):
    """The instance data by the rules must be what the file has (place = offset of the node + distances of the F nodes above it)."""
    for e in c.head['entries']:
        if not e['template']: continue
        L,D,size=instance_layout(e); bad=[x for x in L if x[2]!=x[4]]
        for k,n,o,v,real in bad[:3]: yield 'instance %d: %s of %r at %X, not %X'%(e['id'],k,n,real,o)
        if not bad and size!=e['inst']: yield 'instance %d: size %X, not %X'%(e['id'],e['inst'],size)
def listing(c,only=None):
    """Text: what is in the archive."""
    out=[]; P=out.append; K=collections.Counter(b.kind for a in c.order.values() for b in a); by=collections.Counter()
    for a in c.order.values():
        for b in a: by[b.kind]+=b.size
    P('%s   version %08X stamp %08X   files %s'%(os.path.basename(os.path.normpath(c.dir)),c.version,c.head['stamp'],', '.join('%s.%s %d'%(e['name'],e['ext'],e['size']) for e in c.names)))
    P('blocks: '+', '.join('%s %d (%d B)'%(k,n,by[k]) for k,n in K.most_common()))
    mats=c.all('material'); mi={m:i for i,m in enumerate(mats)}; tex=c.all('texture'); ti={t:i for i,t in enumerate(tex)}
    fr=lambda L,k=2: ' '.join(('%.*f'%(k,v)).rstrip('0').rstrip('.') or '0' for v in L)
    def tree(n,ind,seen):
        t=n['t']; s='  '*ind+NODE.get(t,'%X'%t)
        if t in(4,6,9,0xb,0xd,0xe,2,0x1c) and (n['id'] or n['id2']): s+=' id %d%s'%(n['id'],'/%d'%n['id2'] if n['id2'] else '')
        if t==6: m=n['mesh']; s+=' @%X mesh @%X kind %d%s material %s  %d triangles %d vertices attributes %s'%(n.at or 0,m.at or 0,m['flags']&255,' decal %d'%(m['flags']>>8) if m['flags']>>8 else '',mi.get(m['material'],'none'),m['nidx']//3,m['nverts'],','.join('%d'%x['attr'] for x in m['streams']))
        elif t==1: s+=' '+' | '.join('%g-%g'%(k['near'],k['far']) for k in n['kids'] if k)
        elif t in(2,0xe): s+=' (%s)'%fr((n['move'] if t==2 else n['matrix'][9:])[:3])
        elif t==0x11: s+=' x(%s) (%s)'%(fr(n['scale'][:3]),fr(n['move'][:3]))
        elif t==5: s+=' %d slot %s'%(n['joint'],n['matrix']//64 if n['matrix']!=0xffff else '-')
        elif t==7: s+=' passes %X'%n['cls']
        elif t==4: s+=' passes %X  instance data %X  sphere (%s)'%(n['bits'],n['inst'],fr(n['sphere']))
        elif t==0xf: s+=' instance data +%X'%n['delta']
        if n in seen and t!=0x12: P(s+'  (again)'); return
        seen.add(n); P(s)
        for k in (n['kids'] if t!=6 and 'kids' in n else ()):
            k=k['child'] if k is not None and k.kind=='lod' else k
            if k is not None: tree(k,ind+1,seen)
    for e in c.head['entries']:
        if only is not None and e['id']!=only: continue
        N=[n for n,b,p in walk(e)]; M=[n['mesh'] for n in N if n['t']==6]
        P('entry %d @%X passes %X: %d nodes, %d meshes, %d triangles, sphere (%s), instance data %X, locators %s'%(e['id'],e.at or 0,e['bits'],len(N),len(M),sum(m['nidx'] for m in M)//3,fr(e['sphere']),e['inst'],' '.join('%d'%r['id']+('/%d'%r['id2'] if r['t']==0x15 and r['id2'] else '') for r in e['locators']['loc']) if e['locators'] else 'none'))
        if only is not None:
            tree(e,1,set())
            for x in (e['template']['items'] if e['template'] else ()):
                if x['k']=='skel': h=x['head']; P('  skeleton %d: %d joints, %d matrices, %d visibility numbers, clips %s'%(x['id'],len(h['parents']['parent']),len(x['m'])//16,len(x['v']),' '.join('%d(%d)'%(q['id'],q['nframes']) for q in h['clips'] if q is not None)))
    if only is None:
        for i,m in enumerate(mats): P('material %d @%X mask %s textures %s'%(i,m.at or 0,format(m['mask'],'07b'),sorted({str(ti.get(v['texture'].b if isinstance(v['texture'],Ref) else v['texture'],'-')) for p in m['pass'] if p is not None for v in p['values'] if v['kind']==0 and v['texture'] is not None},key=lambda s:(len(s),s))))
        for i,t in enumerate(tex): P('texture %d @%X %s %dx%d%s %d levels in %s'%(i,t.at or 0,FMT.get(t['fmt']&0x9f),t['w'],t['h'],' cube' if t['cube'] else '',t['mips'],repr(t['data']) if t['data'] is not None else '-'))
    return '\n'.join(out)
if __name__=='__main__':
    A=sys.argv[1:]
    if A and A[0]=='check': check([d for x in A[1:] for d in sorted(glob.glob(x))])
    elif A and A[0]=='write': load(A[1]).save(A[2])
    elif A and A[0]=='list': print(listing(load(A[1]),int(A[2]) if len(A)>2 else None))
    else: print(__doc__ or open(__file__,encoding='utf8').read().split('import sys')[0])
