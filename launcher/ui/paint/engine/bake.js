// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// Bake: document -> what the game loads. Two slices (UV handedness) of colour (BC7: rgb + gloss for the game's own shader in alpha) and finish (BC7: rough, metal, coat, effect), all mips.
// One slice is composed at a time (memory), BC7 blocks (mode 6) are made by the graphics card, the page never waits for it (fences).
import * as G from './gl.js'; import { SEEN } from './shaders.js';

// keep this shader plain: loops without early ends and no searches inside, else the Windows shader compiler needs seconds (measured: 0.4 s like this, 4-11 s otherwise)
export const BC_HEAD = SEEN + `
precision highp usampler2D;uniform sampler2DArray uC,uF,uE;uniform sampler2D uB;uniform int uL,uWhat,uOwn;uniform float uLf;layout(location=0) out uvec4 o;
// what 0 = colour as stored + gloss for the game's own shader; 1 = rough, metal, coat (uC = fin) + effect (uF = eff). Where the car's own part is left as it is, its own numbers are written back (uB; also those above 188, which nobody can see brighter)
// 2, 3 = the second and the third colour of pearl and colour shift (uC = film), as they are seen
vec4 texel(ivec2 p,vec2 s){if(uWhat>1){vec4 q=texelFetch(uC,ivec3(p,uWhat-2),uL);return vec4(q.rgb/max(q.a,.004),1.);}vec4 c=texelFetch(uC,ivec3(p,0),uL),f=textureLod(uF,vec3((vec2(p)+.5)*s,0.),uLf);if(uWhat==1)return vec4(c.rgb,f.r);vec3 e=textureLod(uE,vec3((vec2(p)+.5)*s,0.),uLf).rgb;float r=min((f.r-e.b)/max(1.-e.b,.004),1.),g=(1.-r)*(1.-r)*.85+.35*f.b/max(1.-e.b,.004)+.25*f.g*(1.-r)/max(1.-e.b,.004);vec3 k=stored(c.rgb);if(uOwn==1){vec3 b=textureLod(uB,(vec2(p)+.5)*s,0.).rgb,q=abs(seen(b)-c.rgb);k=mix(k,b,step(.985,f.r)*step(max(q.r,max(q.g,q.b)),.0065));}return vec4(k,clamp(mix(clamp(g,.02,1.),e.g/max(e.b,.004),e.b),0.,1.));}`;
const BC7_FS = BC_HEAD + `
void quant(vec4 e,out vec4 q,out float p){vec4 a=clamp(floor(e*.5+.5),0.,127.),b=clamp(floor((e-1.)*.5+.5),0.,127.);vec4 da=e-a*2.,db=e-b*2.-1.;bool k=dot(db,db)<dot(da,da);q=k?b:a;p=k?1.:0.;}
void main(){ivec2 b=ivec2(gl_FragCoord.xy)*4,m=textureSize(uC,uL).xy;vec2 is=1./vec2(m);m-=1;vec4 px[16];vec4 mean=vec4(0.);
 for(int i=0;i<16;i++){px[i]=floor(texel(min(b+ivec2(i&3,i>>2),m),is)*255.+.5);mean+=px[i];}mean/=16.;
 mat4 c=mat4(0.);for(int i=0;i<16;i++){vec4 d=px[i]-mean;c+=outerProduct(d,d);}
 vec4 ax=vec4(c[0].x,c[1].y,c[2].z,c[3].w);for(int k=0;k<6;k++){vec4 n=c*ax;ax=n/max(max(max(abs(n.x),abs(n.y)),max(abs(n.z),abs(n.w))),1e-6);}                    // main axis of the 16 colours
 float len=dot(ax,ax);ax*=len>1e-6?inversesqrt(len):0.;float lo=0.,hi=0.;for(int i=0;i<16;i++){float t=dot(px[i]-mean,ax);lo=min(lo,t);hi=max(hi,t);}
 vec4 e0=clamp(mean+ax*lo,0.,255.),e1=clamp(mean+ax*hi,0.,255.),B0,B1;float P0,P1,best=1e18;uvec2 I=uvec2(0u);
 for(int pass=0;pass<2;pass++){vec4 q0,q1;float p0,p1;quant(e0,q0,p0);quant(e1,q1,p1);vec4 v0=q0*2.+p0,v1=q1*2.+p1,d=v1-v0;float dd=15./max(dot(d,d),1e-6),aa=0.,ab=0.,bb=0.,err=0.;vec4 sa=vec4(0.),sb=vec4(0.);uvec2 J=uvec2(0u);
  for(int i=0;i<16;i++){vec4 x=px[i];float k=clamp(floor(dot(x-v0,d)*dd+.5),0.,15.),w=floor((k*64.+7.)/15.);vec4 g=floor(((64.-w)*v0+w*v1+32.)/64.)-x;err+=dot(g,g);w/=64.;float u=1.-w;aa+=u*u;ab+=u*w;bb+=w*w;sa+=u*x;sb+=w*x;uint z=uint(k)<<uint(4*(i&7));if(i<8)J.x|=z;else J.y|=z;}   // (k*64+7)/15 = the weights of BC7
  if(err<best){best=err;B0=q0;B1=q1;P0=p0;P1=p1;I=J;}float det=aa*bb-ab*ab,iv=abs(det)>1e-4?1./det:0.;if(iv!=0.){e0=clamp((bb*sa-ab*sb)*iv,0.,255.);e1=clamp((aa*sb-ab*sa)*iv,0.,255.);}}              // second pass: least squares ends
 uvec4 a=uvec4(B0),z=uvec4(B1);uint pa=uint(P0),pz=uint(P1);if((I.x&8u)!=0u){uvec4 t=a;a=z;z=t;uint p=pa;pa=pz;pz=p;I=~I;}                                              // the first index has 3 bits only
 o=uvec4(64u|a.r<<7|z.r<<14|a.g<<21|z.g<<28,z.g>>4|a.b<<3|z.b<<10|a.a<<17|z.a<<24|pa<<31,pz|(I.x&7u)<<1|(I.x&0xFFFFFFF0u),I.y);}`;
// BC3 / DXT5: what the game itself reads (one sheet of 1024, both sides the same). rgb from c0 to c1 in 4 steps, gloss from a0 to a1 in 8
const BC3_FS = BC_HEAD + `
uint pack(vec3 c){uvec3 q=uvec3(clamp(floor(c*vec3(31.,63.,31.)/255.+.5),vec3(0.),vec3(31.,63.,31.)));return q.r<<11|q.g<<5|q.b;}
vec3 unpack(uint v){uvec3 q=uvec3(v>>11,(v>>5)&63u,v&31u);return vec3(q.r<<3|q.r>>2,q.g<<2|q.g>>4,q.b<<3|q.b>>2);}
void main(){ivec2 b=ivec2(gl_FragCoord.xy)*4,m=textureSize(uC,uL).xy;vec2 is=1./vec2(m);m-=1;vec4 px[16];vec3 mean=vec3(0.);float amin=255.,amax=0.;
 for(int i=0;i<16;i++){px[i]=floor(texel(min(b+ivec2(i&3,i>>2),m),is)*255.+.5);mean+=px[i].rgb;amin=min(amin,px[i].a);amax=max(amax,px[i].a);}mean/=16.;
 mat3 c=mat3(0.);for(int i=0;i<16;i++){vec3 d=px[i].rgb-mean;c+=outerProduct(d,d);}
 vec3 ax=vec3(c[0].x,c[1].y,c[2].z);for(int k=0;k<6;k++){vec3 n=c*ax;ax=n/max(max(abs(n.x),max(abs(n.y),abs(n.z))),1e-6);}
 float len=dot(ax,ax);ax*=len>1e-6?inversesqrt(len):0.;float lo=0.,hi=0.;for(int i=0;i<16;i++){float t=dot(px[i].rgb-mean,ax);lo=min(lo,t);hi=max(hi,t);}
 float in_=(hi-lo)/24.;vec3 e0=clamp(mean+ax*(hi-in_),0.,255.),e1=clamp(mean+ax*(lo+in_),0.,255.);uint C0=0u,C1=0u,I=0u;float best=1e18;
 for(int pass=0;pass<3;pass++){uint p0=pack(e0),p1=pack(e1);vec3 v0=unpack(p0),v1=unpack(p1),d=v1-v0;float dd=3./max(dot(d,d),1e-6),aa=0.,ab=0.,bb=0.,err=0.;vec3 sa=vec3(0.),sb=vec3(0.);uint J=0u;
  for(int i=0;i<16;i++){vec3 x=px[i].rgb;float k=clamp(floor(dot(x-v0,d)*dd+.5),0.,3.),w=k/3.;vec3 g=mix(v0,v1,w)-x;err+=dot(g,g);float u=1.-w;aa+=u*u;ab+=u*w;bb+=w*w;sa+=u*x;sb+=w*x;uint z=uint(k);J|=(z==0u?0u:z==3u?1u:z+1u)<<uint(2*i);}
  if(err<best){best=err;C0=p0;C1=p1;I=J;}float det=aa*bb-ab*ab,iv=abs(det)>1e-4?1./det:0.;if(iv!=0.){e0=clamp((bb*sa-ab*sb)*iv,0.,255.);e1=clamp((aa*sb-ab*sa)*iv,0.,255.);}}
 if(C0<C1){uint t=C0;C0=C1;C1=t;I^=0x55555555u;}else if(C0==C1)I=0u;                                       // c0 > c1 always: four colours on every reader
 uint A=uint(amax),Z=uint(amin),L=0u,H=0u;float r=7./max(amax-amin,1e-6);for(int i=0;i<16;i++){uint t=uint(clamp(floor((amax-px[i].a)*r+.5),0.,7.)),q=amax==amin?0u:t==0u?0u:t==7u?1u:t+1u;int k=3*i;if(k<32)L|=q<<uint(k);if(k>=32)H|=q<<uint(k-32);if(k==30)H|=q>>2;}
 o=uvec4(A|Z<<8|L<<16,L>>16|H<<16,C0|C1<<16,I);}`;
// texels without any paint: take the nearest coarser level that has some (levels hold premultiplied averages). Drawn with "only where alpha is 0"
const FILL_FS = `in vec2 vUv;uniform sampler2DArray uA,uB;uniform int uTwo,uLay;uniform float uLast;layout(location=0) out vec4 o;layout(location=1) out vec4 q;
vec4 up(sampler2DArray t){vec4 c=vec4(0.);for(float l=1.;l<=uLast;l++){c=textureLod(t,vec3(vUv,float(uLay)),l);if(c.a>.02)break;}return c.a>0.?c/c.a:vec4(.5,.5,.5,1.);}
void main(){o=up(uA);q=uTwo==1?up(uB):vec4(0.);}`;

export const bytes = (res, L = Math.log2(res) + 1) => { let n = 0; for (let l = 0; l < L; l++) n += Math.max(1, (res >> l) + 3 >> 2) ** 2 * 16; return n; };
export class Baker {
  constructor(e, was) { this.e = e; this.gl = e.gl; if (was) for (const k of ['p', 'p3', 'pf', 'w3', 'wp', 'wf', 'netCopy']) this[k] = was[k]; }          // was = the baker of the car before: its programs go on
  warm() { this.w3 ||= this.p3 ? null : G.start(this.gl, G.FULL, BC3_FS); this.wp ||= this.p ? null : G.start(this.gl, G.FULL, BC7_FS); this.wf ||= this.pf ? null : G.start(this.gl, G.FULL, FILL_FS); }
  program() { this.pf = this.pf || G.program(this.gl, G.FULL, FILL_FS, 'fill', this.wf); return this.p || (this.p = G.program(this.gl, G.FULL, BC7_FS, 'bc7', this.wp)); }
  async fence() { const gl = this.gl, s = gl.fenceSync(gl.SYNC_GPU_COMMANDS_COMPLETE, 0); gl.flush(); for (;;) { const r = gl.clientWaitSync(s, 0, 0); if (r === gl.ALREADY_SIGNALED || r === gl.CONDITION_SATISFIED) break; if (r === gl.WAIT_FAILED) throw new Error('graphics card lost'); await new Promise(f => setTimeout(f, 1)); } gl.deleteSync(s); }
  // sheet of one slice, composed: fill the holes, all mips
  fill(sh) { const gl = this.gl; this.program(); this.e.mips(sh); gl.disable(gl.DEPTH_TEST); gl.disable(gl.CULL_FACE); gl.enable(gl.BLEND); gl.blendEquation(gl.FUNC_ADD); gl.blendFunc(gl.ONE_MINUS_DST_ALPHA, gl.ONE);
    const two = sh.look && sh.look.mode === 2;
    for (const [l, k = 0] of [[[sh.col]], [[sh.fin, sh.eff]], ...(two ? [[[sh.film]], [[sh.film], 1]] : [])]) { for (const t of l) { gl.bindTexture(t.target, t.t); gl.texParameteri(t.target, gl.TEXTURE_BASE_LEVEL, 1); } const f = G.fbo(gl, l.map(tex => ({ tex, layer: k }))); G.target(gl, f); G.use(gl, this.pf, { uA: l[0], uB: l[1] || l[0], uTwo: l.length - 1, uLay: k, uLast: l[0].levels - 1 }); G.full(gl); gl.deleteFramebuffer(f.f); for (const t of l) { gl.bindTexture(t.target, t.t); gl.texParameteri(t.target, gl.TEXTURE_BASE_LEVEL, 0); } }
    gl.disable(gl.BLEND); this.e.mips(sh); }
  // textures of one slice -> blocks of all levels in one buffer on the card
  encode(sh, what, res, old = false) { const gl = this.gl, L = Math.log2(res) + 1, P = old ? this.p3 || (this.p3 = G.program(gl, G.FULL, BC3_FS, 'bc3', this.w3)) : this.program(), up = Math.log2((what ? sh.fres : sh.res) / res), n = res >> 2, t = G.tex(gl, n, n, gl.RGBA32UI, { filter: gl.NEAREST }), pb = gl.createBuffer(); gl.bindBuffer(gl.PIXEL_PACK_BUFFER, pb); gl.bufferData(gl.PIXEL_PACK_BUFFER, bytes(res), gl.STREAM_READ); let o = 0; const own = this.e.orig && this.e.orig.b, f = G.fbo(gl, [t]); gl.disable(gl.BLEND); gl.disable(gl.DEPTH_TEST); gl.disable(gl.CULL_FACE); gl.readBuffer(gl.COLOR_ATTACHMENT0);
    for (let l = 0; l < L; l++) { const k = Math.max(1, n >> l); gl.viewport(0, 0, k, k); G.use(gl, P, { uC: what > 1 ? sh.film : what ? sh.fin : sh.col, uF: what ? sh.eff : sh.fin, uE: sh.eff, uB: own || this.e.white, uOwn: own && k * 4 >= own.w ? 1 : 0, uL: l + up, uLf: what ? l + up : Math.max(0, l + up - Math.log2(sh.res / sh.fres)), uWhat: what }); G.full(gl); gl.readPixels(0, 0, k, k, gl.RGBA_INTEGER, gl.UNSIGNED_INT, o); o += k * k * 16; }
    gl.bindBuffer(gl.PIXEL_PACK_BUFFER, null); gl.deleteFramebuffer(f.f); G.dropTex(gl, t); return { pb, n: o }; }
  read(b) { const gl = this.gl, a = new Uint8Array(b.n); gl.bindBuffer(gl.PIXEL_PACK_BUFFER, b.pb); gl.getBufferSubData(gl.PIXEL_PACK_BUFFER, 0, a); gl.bindBuffer(gl.PIXEL_PACK_BUFFER, null); gl.deleteBuffer(b.pb); return a; }
  async bake(doc, o = {}) { const { gl, e } = this, res = o.res || 4096, fres = o.fres || res / 2, T = {}, t0 = performance.now(); let t = t0; const lap = k => { const n = performance.now(); T[k] = (T[k] || 0) + n - t; t = n; };
    const sh = e.sheet(res, fres, { one: true, mips: true }), out = { res, fres, colour: [], finish: [], T }, film = [[], []]; lap('memory'); this.program(); lap('program');
    // first the other side's paint, then ours over it: texels this side does not use hold the other side's paint, so programs of the game that know nothing about slices (lamps, grilles) find a complete sheet in slice 0
    for (const s of [0, 1]) { e.compose(doc, sh, { slices: [1 - s] }); e.compose(doc, sh, { slices: [s], clear: false }); this.fill(sh); if (o.keep) o.keep(sh, s); const c = this.encode(sh, 0, res), f = this.encode(sh, 1, fres), m = sh.look && sh.look.mode === 2 ? [2, 3].map(k => this.encode(sh, k, fres)) : []; const g = s === 0 && o.game ? this.encode(sh, 0, 1024, true) : null; lap('submit'); await this.fence(); lap('card'); out.colour.push(this.read(c)); out.finish.push(this.read(f)); m.forEach((b, k) => { film[k][s] = this.read(b); }); if (g) out.game = this.read(g); lap('read'); }          // out.game = the 0x155570 bytes the game's own code loads (ugcskin.md 2; its last 0x55570 bytes are the 512 version)
    out.look = sh.look; out.finish.push(...film.flat());          // several mixtures of pearl and colour shift: behind the finish of the two sides their second, then their third colour
    e.dropSheet(sh); if (!o.keepOwner) { e.dropOwner(res); } T.all = performance.now() - t0; return out; }
}
// DDS with DX10 header: BC7, array of slices, all mips
export function dds(res, slices) { const L = Math.log2(res) + 1, h = new Uint32Array(37); h[0] = 0x20534444; h[1] = 124; h[2] = 0x000A1007; h[3] = res; h[4] = res; h[5] = bytes(res, 1); h[6] = 1; h[7] = L; h[19] = 32; h[20] = 4; h[21] = 0x30315844; h[27] = 0x401008; h[32] = 98; h[33] = 3; h[34] = 0; h[35] = slices.length; h[36] = 0; return new Blob([h, ...slices]); }
// blocks back onto the card (check, and how a view can show the finished file)
export function ddsGame(b) { const h = new Uint32Array(32); h[0] = 0x20534444; h[1] = 124; h[2] = 0x000A1007; h[3] = h[4] = 1024; h[5] = 1 << 20; h[7] = 11; h[19] = 32; h[20] = 4; h[21] = 0x35545844; h[27] = 0x401008; return new Blob([h, b]); }
export function load(gl, res, slices) { const L = Math.log2(res) + 1, t = gl.createTexture(), T = gl.TEXTURE_2D_ARRAY; gl.bindTexture(T, t); gl.texStorage3D(T, L, gl.x.bptc.COMPRESSED_RGBA_BPTC_UNORM_EXT, res, res, slices.length); slices.forEach((b, s) => { let p = 0; for (let l = 0; l < L; l++) { const w = Math.max(1, res >> l), n = Math.max(1, w + 3 >> 2) ** 2 * 16; gl.compressedTexSubImage3D(T, l, 0, 0, s, w, w, 1, gl.x.bptc.COMPRESSED_RGBA_BPTC_UNORM_EXT, b.subarray(p, p + n)); p += n; } }); gl.texParameteri(T, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR); gl.texParameteri(T, gl.TEXTURE_MAG_FILTER, gl.LINEAR); gl.texParameteri(T, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE); gl.texParameteri(T, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE); if (gl.x.aniso) gl.texParameterf(T, gl.x.aniso.TEXTURE_MAX_ANISOTROPY_EXT, 8); return { t, target: T, w: res, h: res, levels: L, layers: slices.length }; }
