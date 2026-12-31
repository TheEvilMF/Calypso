// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// Shaders of the car viewer. Written for this project, no third-party code. Space: x right, y forward, z up (feet), linear light.

export const HEAD = `#version 300 es
precision highp float; precision highp int; precision highp sampler2D; precision highp sampler2DArray; precision highp samplerCube; precision highp sampler2DShadow; precision highp sampler3D;
`;
export const FULL = `out vec2 vQ; void main(){ vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2); vQ=p; gl_Position=vec4(p*2.-1.,1.,1.); }`;

const COMMON = `
const float PI=3.14159265359;
float sq(float x){return x*x;} float sat(float x){return clamp(x,0.,1.);} vec3 sat3(vec3 x){return clamp(x,0.,1.);}
float lum(vec3 c){return dot(c,vec3(.2126,.7152,.0722));}
vec3 toLin(vec3 c){return mix(c/12.92,pow((c+.055)/1.055,vec3(2.4)),step(.04045,c));}
vec3 toSrgb(vec3 c){c=max(c,0.);return mix(c*12.92,1.055*pow(c,vec3(1./2.4))-.055,step(.0031308,c));}
float hash(vec3 p){p=fract(p*vec3(.1031,.1030,.0973));p+=dot(p,p.yxz+33.33);return fract((p.x+p.y)*p.z);}
vec3 hash3(vec3 p){p=fract(p*vec3(.1031,.1030,.0973));p+=dot(p,p.yxz+33.33);return fract((p.xxy+p.yxx)*p.zyx);}
uniform sampler3D tN3;                                                                // 64 x 64 x 64 random numbers (made by carview.js): one look-up instead of eight hashes, so the shaders are ready four times sooner
float noise(vec3 p){vec3 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);return textureLod(tN3,(i+f+.5)/64.,0.).r;}
float fbm(vec3 p){float a=.5,s=0.;for(int i=0;i<5;i++){s+=a*noise(p);p=p*2.03+17.1;a*=.5;}return s;}
`;

// ---- the spray booth: a real room round the car, so that walls, mirror image in the floor and reflections in the paint fit together. Units here: feet / size of the car, floor = 0
const BOOTH = `
const vec3 BOX=vec3(27.,30.,17.); const vec3 RED=vec3(1.,.0065,.0055), WARM=vec3(1.,.040,.022);
float neon(float x,float w,float s){ float k=w+s; return exp(-sq(x/k))*w/k; }                               // a glowing line, blurred by s without losing light
vec3 boothAt(vec3 o,vec3 d,float cone){ vec3 s=vec3(d.x<0.?-1.:1.,d.y<0.?-1.:1.,d.z<0.?-1.:1.), q=(vec3(BOX.xy*s.xy,d.z<0.?0.:BOX.z)-o)/(abs(d)+1e-6)*s; float t=min(q.x,min(q.y,q.z)); vec3 p=o+d*t; float w=cone*t;
 if(t<0.||max(abs(p.x)-BOX.x,abs(p.y)-BOX.y)>.02) return vec3(.0015,.0012,.0012);
 if(t==q.z) return d.z<0.?vec3(.010,.0085,.0082):vec3(.0045)+vec3(.010)*smoothstep(.06,.02,min(abs(fract(p.x/5.)-.5),abs(fract(p.y/5.)-.5)));
 bool side=q.x<q.y; float u=side?p.y:p.x, L=side?BOX.y:BOX.x, z=p.z, id=side?s.x*2.:s.y;
 vec2 g=vec2(u/6.2+.5,z/4.1), c0=floor(g), f=abs(fract(g)-.5); float seam=min((.5-f.x)*6.2,(.5-f.y)*4.1), n=fbm(vec3(u*.23,z*.30,id*3.)), m=fbm(vec3(u*1.7,z*1.7,id*5.));
 float alb=mix(.045,.150,n)*(.70+.60*m)*(.82+.36*hash(vec3(c0,id+4.))); alb*=1.-.80*smoothstep(.075+w,.02,seam); alb*=1.+.35*smoothstep(.16,.08,abs(seam-.13));
 vec3 E=vec3(1.,.95,.89)*(.17*exp(-sq((u+L*.12)/(L*.60)))*smoothstep(-1.,9.,z)*(1.-.55*smoothstep(8.,16.,z))+.014); bool two=!side; float e=smoothstep(L-.5,L-1.4,abs(u));
 E+=WARM*(.55*.16/(sq(z-2.3)+.16)+.62*.9*2.6/(sq(z-2.3)+2.6)+.10*exp(-z*.10)); if(two) E+=WARM*(.45*.12/(sq(z-8.4)+.12)+.22*2./(sq(z-8.4)+2.));
 return alb*E+(RED*9.+vec3(.0,.44,.36))*e*(neon(z-2.3,.034,w)+(two?neon(z-8.4,.034,w):0.)); }
float redFloor(vec2 p){ const float h=2.0; vec2 a=BOX.xy-p, b=BOX.xy+p; return 2.4*(h/(a.x*a.x+h*h)+h/(b.x*b.x+h*h)+h/(a.y*a.y+h*h)+h/(b.y*b.y+h*h)); }   // light of the lines along the walls
`;

// ---- the surroundings, a function of the direction. uRoom: 0 studio, 1 garage, 2 desert evening, 3 night, 4 spray booth
const ROOM = BOOTH + `
uniform int uRoom; uniform float uLift;
float bar(float x,float w,float s){return smoothstep(w+s,w-s,abs(x));}
vec3 room(vec3 d){
 if(uRoom==4){ float h=d.z,a=atan(d.x,d.y); vec3 c=boothAt(vec3(0.,0.,2.6),d,.0022); float up=smoothstep(.06,.44,h)*(1.-.60*smoothstep(.50,.80,h))*(.52-.40*cos(2.*a)); return c+vec3(.80,.785,.77)*uLift*(up+.60*exp(-sq((h-.94)*4.2))); }                  // soft panels only the paint sees
 float h=d.z, a=atan(d.x,d.y);
 if(uRoom==0){
  vec3 c=mix(vec3(.060,.062,.068),vec3(.22,.225,.24),smoothstep(-.25,.12,h));
  c=mix(c,vec3(.050,.052,.058),smoothstep(.05,.75,h));
  c+=vec3(.30,.305,.32)*exp(-sq((h-.09)*7.))*(.6+.4*cos(a*2.));                             // the bright line of the horizon
  c+=vec3(.07,.072,.078)*bar(fract(h*6.+.25)-.5,.06,.03)*smoothstep(.5,.6,h);               // rails under the ceiling
  return c; }
 if(uRoom==1){
  float n=fbm(d*3.1+4.); vec3 brick=mix(vec3(.030,.024,.020),vec3(.080,.060,.046),n);
  vec3 c=mix(vec3(.022,.019,.017),brick,smoothstep(-.2,.05,h)); c=mix(c,vec3(.010,.009,.009),smoothstep(.35,.7,h));
  float w=smoothstep(.10,.12,h)*smoothstep(.34,.32,h); vec2 g=vec2(fract(a*2.2+.5)-.5,fract((h-.10)*12.)-.5);
  float win=w*bar(fract(a*.7)-.5,.30,.01)*(1.-max(bar(g.x,.04,.02),0.))*(1.-bar(g.y,.06,.03)); c+=win*mix(vec3(.55,.66,.80),vec3(.9,.95,1.),n)*1.1;      // a row of dirty windows
  c+=vec3(1.3,.72,.30)*exp(-60.*(1.-dot(d,normalize(vec3(-.8,-.5,.33)))))*2.; c+=vec3(1.3,.62,.22)*exp(-90.*(1.-dot(d,normalize(vec3(.7,.75,.30)))))*2.5;
  return c; }
 if(uRoom==2){
  vec3 sun=normalize(vec3(-.75,.55,.16)); float s=dot(d,sun);
  vec3 c=mix(vec3(1.05,.50,.20),vec3(.40,.30,.42),smoothstep(0.,.28,h)); c=mix(c,vec3(.075,.10,.24),smoothstep(.12,.95,h));
  float cl=fbm(vec3(d.xy/(h+.22)*1.6,1.)); c=mix(c,vec3(1.1,.55,.30)*(1.+1.2*sat(s)),smoothstep(.50,.78,cl)*smoothstep(.02,.22,h)*.6);
  c+=vec3(1.5,.72,.28)*pow(sat(s),18.)*.8+vec3(60.,34.,14.)*smoothstep(.9990,.9996,s);
  float hill=.035+.05*fbm(vec3(a*2.6,3.,1.)); c=mix(vec3(.050,.032,.028),c,smoothstep(hill-.004,hill+.004,h));
  vec3 g=mix(vec3(.23,.135,.075),vec3(.10,.065,.045),fbm(vec3(d.xy/(abs(h)+.06)*.8,2.))); return mix(c,g*.9,smoothstep(.003,-.003,h)); }
 vec3 c=mix(vec3(.020,.016,.030),vec3(.045,.028,.070),smoothstep(-.1,.12,h)); c=mix(c,vec3(.004,.005,.012),smoothstep(.1,.6,h));
 for(int i=0;i<9;i++){ float f=float(i), x=fract(a/6.2831853+f*.1137)-.5, y=h-.10-.17*hash(vec3(f,2.,5.)); vec3 k=mix(vec3(3.,.10,.7),vec3(.05,1.5,3.2),hash(vec3(f,7.,1.))); if(i%3==2)k=vec3(3.4,1.2,.10);
  c+=k*bar(x,.012+.030*hash(vec3(f,1.,1.)),.002)*bar(y,.010+.012*hash(vec3(1.,f,1.)),.002)*2.2; }                               // signs
 return c; }
`;
export const ROOM_FS = COMMON + ROOM + `in vec2 vQ; uniform mat3 uFace; out vec4 o; void main(){ o=vec4(room(normalize(uFace*vec3(vQ*2.-1.,1.))),1.); }`;

// a level's own picture, copied into our cube
export const COPY_FS = `in vec2 vQ; uniform mat3 uFace; uniform samplerCube tC; out vec4 o; void main(){ o=vec4(texture(tC,normalize(uFace*vec3(vQ*2.-1.,1.))).rgb,1.); }`;

const SPHERE = `
vec2 seq(uint i,uint n){ uint b=i; b=(b<<16)|(b>>16); b=((b&0x55555555u)<<1)|((b&0xAAAAAAAAu)>>1); b=((b&0x33333333u)<<2)|((b&0xCCCCCCCCu)>>2); b=((b&0x0F0F0F0Fu)<<4)|((b&0xF0F0F0F0u)>>4); b=((b&0x00FF00FFu)<<8)|((b&0xFF00FF00u)>>8); return vec2(float(i)/float(n),float(b)*2.3283064365386963e-10); }
mat3 frame(vec3 n){ vec3 u=abs(n.z)<.9?vec3(0,0,1):vec3(1,0,0); vec3 x=normalize(cross(u,n)); return mat3(x,cross(n,x),n); }
`;
// blurred copies of the surroundings for rough surfaces (uRough>=0) or for diffuse light (uRough<0)
export const BLUR_FS = COMMON + SPHERE + `in vec2 vQ; uniform mat3 uFace; uniform samplerCube tC; uniform float uRough,uSize; out vec4 o;
void main(){ vec3 N=normalize(uFace*vec3(vQ*2.-1.,1.)); mat3 F=frame(N); vec3 s=vec3(0); float w=0.; const uint n=192u; float a=uRough*uRough,a2=a*a;
 for(uint i=0u;i<n;i++){ vec2 x=seq(i,n); float ph=2.*PI*x.x;
  if(uRough<0.){ float r=sqrt(x.y); vec3 L=F*vec3(r*cos(ph),r*sin(ph),sqrt(max(0.,1.-x.y))); s+=min(textureLod(tC,L,3.5).rgb,vec3(20.)); w+=1.; continue; }
  float c=sqrt((1.-x.y)/(1.+(a2-1.)*x.y)), k=sqrt(max(0.,1.-c*c)); vec3 H=F*vec3(k*cos(ph),k*sin(ph),c), L=2.*dot(N,H)*H-N; float nl=dot(N,L); if(nl<=0.) continue;
  float D=a2/(PI*sq(c*c*(a2-1.)+1.)), pdf=D*.25, lod=.5*log2(1./(float(n)*pdf)*uSize*uSize*6./(4.*PI)); s+=min(textureLod(tC,L,max(0.,lod+.5)).rgb,vec3(60.))*nl; w+=nl; }
 o=vec4(s/max(w,1e-4),1.); }`;
// how much a surface reflects, for F0 (x) and for the edge (y); x = N.V, y = roughness
export const LUT_FS = COMMON + SPHERE + `in vec2 vQ; out vec4 o; void main(){ float nv=max(vQ.x,.004), a=sq(max(vQ.y,.02)), a2=a*a; vec3 V=vec3(sqrt(1.-nv*nv),0.,nv); vec2 r=vec2(0); const uint n=256u;
 for(uint i=0u;i<n;i++){ vec2 x=seq(i,n); float ph=2.*PI*x.x, c=sqrt((1.-x.y)/(1.+(a2-1.)*x.y)), k=sqrt(max(0.,1.-c*c)); vec3 H=vec3(k*cos(ph),k*sin(ph),c), L=2.*dot(V,H)*H-V; if(L.z<=0.) continue;
  float vh=sat(dot(V,H)), gl=2.*L.z/(L.z+sqrt(a2+(1.-a2)*L.z*L.z)), gv=2.*nv/(nv+sqrt(a2+(1.-a2)*nv*nv)), g=gl*gv*vh/(c*nv), f=pow(1.-vh,5.); r+=vec2(1.-f,f)*g; }
 o=vec4(r/float(n),0.,1.); }`;

// ---- lamps: rectangles that give light. Mirror image of them and their diffuse light, both without textures
const LAMPS = `
uniform int uNL; uniform vec3 uLC[8],uLU[8],uLV[8],uLE[8];                            // centre, half axes, radiance
float part(float x,float w){ float c=max(0.,min(x+w,1.)-max(x-w,-1.))/(2.*w), m=min(1.,1./w); c/=m; return c*c*(3.-2.*c)*m; }
vec3 lampMirror(vec3 P,vec3 R,float rough){ vec3 s=vec3(0); float cone=.0025+.95*rough*rough;
 for(int i=0;i<uNL;i++){ vec3 n=cross(uLU[i],uLV[i]), D=uLC[i]-P; float dn=dot(R,n), t=dot(D,n)/dn; if(t<=0.||dn>=0.) continue;
  vec3 h=R*t-D; float lu=length(uLU[i]), lv=length(uLV[i]), a=dot(h,uLU[i])/(lu*lu), b=dot(h,uLV[i])/(lv*lv), w=cone*t;
  float k=part(a,w/lu)*part(b,w/lv); if(k>0.) s+=uLE[i]*k*(1.-.35*sq(sat(max(abs(a),abs(b))))); }
 return s; }
vec3 arc(vec3 a,vec3 b){ vec3 c=cross(a,b); float s=length(c); return c*(atan(s,dot(a,b))/max(s,1e-5)); }
vec3 lampDiffuse(vec3 P,vec3 N){ vec3 s=vec3(0);
 for(int i=0;i<uNL;i++){ vec3 D=uLC[i]-P; if(dot(D,cross(uLU[i],uLV[i]))>=0.) continue; vec3 a=normalize(D-uLU[i]-uLV[i]), b=normalize(D+uLU[i]-uLV[i]), c=normalize(D+uLU[i]+uLV[i]), d=normalize(D-uLU[i]+uLV[i]);
  vec3 F=-(arc(a,b)+arc(b,c)+arc(c,d)+arc(d,a))/(2.*PI); float l=length(F); s+=uLE[i]*max(0.,(l*l+dot(F,N))/(l+1.)); }
 return s*PI; }                                                                        // irradiance
`;

// ---- the car
export const CAR_VS = COMMON + `
in vec3 aPos; in vec4 aNrm,aTan; in vec2 aUv,aUv1; in vec4 aCol;
uniform mat4 uVP; uniform float uMirror,uGround,uAoW; uniform sampler2D tAO;
out vec3 vP,vN,vAO; out vec4 vT,vC; out vec2 vU,vU1; flat out int vSide;
void main(){ vec3 p=aPos; int w=int(uAoW); vAO=texelFetch(tAO,ivec2(gl_VertexID%w,gl_VertexID/w),0).rgb; vSide=aTan.w>0.?0:1; vP=p; vN=aNrm.xyz; vT=vec4(aTan.xyz,aTan.w>0.?1.:-1.); vU=aUv; vU1=aUv1; vC=aCol;
 if(uMirror>.5) p.z=2.*uGround-p.z; gl_Position=uVP*vec4(p,1.); }`;

// ---- a level's own light (levels/<level>.ltn of the disc), put together as the game does it. "Scene" units: what the game adds up before exposure and tone curve (view3d.md section 11)
const LEVEL = `
uniform vec3 uSun,uSunC,uUp,uDn; uniform vec2 uTurn; uniform float uSunOn; uniform highp sampler2DShadow tShadow; uniform mat4 uShadowVP;                   // uSun = direction to the sun in the car's space; uTurn = how the level is turned round the car
vec3 inLevel(vec3 d){ return vec3(uTurn.x*d.x+uTurn.y*d.y,uTurn.x*d.y-uTurn.y*d.x,d.z); }                                                                  // direction at the car -> direction in the level's picture
float inSun(vec3 P){ vec4 q=uShadowVP*vec4(P,1.); vec3 s=q.xyz*.5+.5; if(max(abs(q.x),abs(q.y))>.99||s.z>1.) return 1.; float v=0.; for(int i=0;i<12;i++){ float r=sqrt((float(i)+.5)/12.)*.0028, w=float(i)*2.39996; v+=texture(tShadow,vec3(s.xy+vec2(cos(w),sin(w))*r,s.z)); } return v/12.; }
`;

// uKind: 0 paint 1 metal and matt parts 2 chrome 3 glass 4 tyre 5 lamp 6 rim
// uHas bits: 1 colour 2 normal 4 scratch 8 mask 16 cut-out 32 no reflections (matt)
// uSpec: exponent, strength, reflection, thickness of glass (<0 = alpha of its colour picture).   uEdge: power and share of the edge (the game's numbers of the material)
// uNum: the numbers of the material as they are in the file (spec of the .cvm), for the lamps and for MATCH; brightness and depth of the bulb come with uGlow and uLamp
// uWearM: 1 = the scratch picture covers the colour where vertex G * its alpha * damage; 2 = colour * min(1, G + scratch); 3 = colour * min(1, R + mask).   uShade: vertex channel that darkens the colour: 1 G, 2 B, 3 B with the damage
// Two builds. Without MATCH: the rooms of the Paint Shop (lamps, generated surroundings). With MATCH: "As in the match", light and materials with the game's own maths and numbers.
// The PAINT is the same in both: a one-to-one copy of the render group's livery_block.hlsl (tested version: engine/shade/), the program that will draw designs in the game. Change it there first, then here (web/same.html compares the two).
const CAR = COMMON + `
in vec3 vP,vN,vAO; in vec4 vT,vC; in vec2 vU,vU1; flat in int vSide; layout(location=0) out vec4 o;
uniform vec3 uEye,uTint,uTint2,uGlow; uniform vec4 uNum; uniform float uLamp; uniform int uKind,uSheetOn,uHas,uWearM,uShade; uniform vec4 uSpec,uCur; uniform float uMirror,uGround,uAoMix,uHover,uExpo,uWear,uDirt,uGain;
uniform sampler2D tColor,tNormal,tScratch,tMask,tCut,tWeight; uniform sampler2DArray tSheet,tFinish,tEffect;
// uBase: the finish: roughness, metal, clear coat, effect (.502 none, to 1 pearl, to 0 glows).  uTwo: second colour of pearl + 1 if there is one.  uOver: colour that replaces the paint + amount (chrome, gold in the try-outs).  uGlowK: strength of glowing paint
// uFinishOn: the paint engine's sheets. 1 = live: tFinish (rgb) and tEffect (r effect, b share of the factory's own look, g = its gloss * b), 2 = baked: effect in the alpha of tFinish, roughness 1 = the factory's own look, gloss in the alpha of the colour
uniform vec4 uBase,uTwo,uOver; uniform int uFinishOn,uFactory; uniform float uGlowK; uniform vec2 uEdge;
vec3 cellHash(vec2 c){ uvec2 q=uvec2(ivec2(c)); uint h=q.x*1597334677u^q.y*3812015801u; h=(h^(h>>15))*2246822519u; h=(h^(h>>13))*3266489917u; h^=h>>16; return vec3(h&1023u,(h>>10)&1023u,h>>20)/vec3(1023.,1023.,4095.); }
float wider(float e,float v){ return max(2./(2./(e+2.)+2.*v)-2.,1.); }                 // highlight exponent of a surface whose normal varies inside the pixel
// Pearl and colour shift (engine/film.js): uFilm 0 = none, the older two finishes stay as they were; 1 = the same second and third colour everywhere (uFilmB, uFilmC); 2 = in tFilm, layers 0, 1 = second, 2, 3 = third colour, premultiplied
uniform int uFilm; uniform vec3 uFilmB,uFilmC; uniform sampler2DArray tFilm;
float wayIn(float c){ return (1.-sqrt(1.-(1.-c*c)*.5251))*3.2168; }                                 // 0 straight on .. 1 at the edge, by the way the light has inside of the film (n = 1.38)
vec3 ramp(vec3 a,vec3 b,vec3 c,float x){ float u=smoothstep(.05,.42,x),v=smoothstep(.52,.90,x); vec3 m=mix(mix(a,b,u),c,v); return max(mix(vec3(dot(m,vec3(.2126,.7152,.0722))),m,1.+2.2*(u*(1.-u)+v*(1.-v))),0.); }          // between two colours the mixture stays a colour, not grey
vec3 hue(vec3 c,float a){ float s=sin(a),k=cos(a); vec3 q=vec3(.57735); return max(c*k+cross(q,c)*s+q*dot(q,c)*(1.-k),0.); }
#ifdef MATCH
${LEVEL}
uniform samplerCube tRaw; uniform float uMirrorK;
#define CUT(c) (c)
float cubeLod(vec3 R){ return log2(max(length(dFdx(R)),length(dFdy(R)))/max(abs(R.x),max(abs(R.y),abs(R.z)))*float(textureSize(tRaw,0).x)*.5+1e-6); }
vec3 cubeAt(vec3 R,float gl,float lod){ float e=mix(1.,9.6,gl)+8.*smoothstep(.7,1.,gl); return toLin(textureLod(tRaw,inLevel(R),max(log2(float(textureSize(tRaw,0).x))+.6-.5*e,lod)).rgb); }
#else
${LAMPS}
#define CUT(c) min(c,vec3(1.))
uniform sampler2D tLut,tFloor; uniform samplerCube tEnv,tIrr; uniform float uHorizon,uFloorHalf;
const float LODS=6.; float band=1.,face=1.;                                                       // band, face: how much of the band of light and of the lamps' bright faces this surface mirrors (chrome all; lacquer less, or every bonnet turns milky under the soft boxes)
vec3 envOnly(vec3 P,vec3 R,float rough){ vec3 c=textureLod(tEnv,R,rough*LODS).rgb;
 if(R.z<.12){ float t=(P.z-uGround)/max(-R.z,.001); vec2 g=(P.xy+R.xy*t)/uFloorHalf*.5+.5; float far=smoothstep(.62,.40,length(g-.5)); vec3 f=textureLod(tFloor,g,clamp(log2(1.+rough*rough*t*70./uFloorHalf*4.),0.,8.)).rgb; c=mix(c,f,far*smoothstep(.12*rough,-.12*rough-.002,R.z)); }
 return c+vec3(.80,.785,.77)*uHorizon*band*exp(-sq(R.z*3.6/(1.+rough)))/(1.+rough); }          // uHorizon: a soft band of light all round that only the car sees, so chrome and candy on doors are not black
vec3 envAt(vec3 P,vec3 R,float rough){ return envOnly(P,R,rough)+lampMirror(P,R,rough)*face; }
float widen(vec3 N,float rough){ vec3 u=dFdx(N),v=dFdy(N); return pow(sq(rough*rough)+min(.35*(dot(u,u)+dot(v,v)),.16),.25); }
float hid(float ao){ return mix(1.,smoothstep(.02,.55,ao),.92); }                          // how much of the surroundings a place in a corner still reflects
vec3 mirror(vec3 P,vec3 N,vec3 V,float nv,vec3 F0,float rough,float ao,vec3 edge){ rough=widen(N,rough); vec2 k=texture(tLut,vec2(nv,rough)).rg; return envAt(P,reflect(-V,N),rough)*(F0*k.x+edge*k.y)*hid(ao); }
#endif
void main(){ vec4 vc=clamp(vC,0.,1.); vec3 va=clamp(vAO,0.,1.);          // at the edge of a triangle they are continued beyond it
 float cover=1.; if((uHas&16)!=0){ float a=texture(tCut,vU).r; cover=clamp((a-.42)/max(fwidth(a),.02)+.5,0.,1.); if(cover<.02) discard; }
 vec3 V=normalize(uEye-vP); if(uMirror>.5){ vec3 e=uEye; e.z=2.*uGround-e.z; V=normalize(e-vP); }
 vec3 G=normalize(vN); if(uKind==3&&dot(G,V)<0.) G=-G; vec3 N=G, T=vec3(0.), B=vec3(0.);
 if(dot(vT.xyz,vT.xyz)>.01){ T=normalize(vT.xyz); B=normalize(cross(G,T)+1e-6)*vT.w; if((uHas&2)!=0){ vec3 q=texture(tNormal,vU).agb*2.-1.; q=T*q.x+B*q.y+G*q.z; if(dot(q,q)>1e-4) N=normalize(q); } }
 // ---- colour. The game doubles every colour picture at the end (so 0xBC in the file is full white)
 vec4 tx=(uHas&1)!=0?texture(tColor,uKind==6?vU1:vU):vec4(.25,.25,.25,.3); float weight=0., eff=.502; vec4 fin=vec4(uBase.xyz,0.); float gain=2.;
 if(uSheetOn==1){ vec4 s=texture(tSheet,vec3(vU,float(vSide))); tx=vec4(toLin(s.rgb),uKind==3?tx.a:s.a); gain=uGain; weight=uFactory==1?0.:texture(tWeight,vU).r; if(uFinishOn>0){ fin=texture(tFinish,vec3(vU,float(vSide))); float keep; if(uFinishOn==2){ eff=fin.a; keep=1.-sat((.99-fin.r)*50.); } else { vec4 x=texture(tEffect,vec3(vU,float(vSide))); eff=x.r; keep=x.b; 
   if(keep>.003){ float q=1./max(1.-keep,.02); fin.rgb=clamp((fin.rgb-vec3(keep,0.,0.))*q,0.,1.); eff=clamp((eff-.502*keep)*q,0.,1.); if(keep>.98) eff=.502; } if(uKind!=3) tx.a=mix(clamp(sq(1.-fin.r)*.85+.35*fin.b+.25*fin.g*(1.-fin.r),.02,1.),x.g/max(x.b,.004),keep); } weight*=1.-keep; }          // keep = "leave it to the game": lamps, bare metal, rust, carbon keep the factory's own look and gloss (render.md 5.1)
  else eff=uBase.w; }
 if(uKind!=0) weight=0.;
 vec3 full=CUT(tx.rgb*gain), alb=full*uTint;                                                                                                                                 // CUT: the game cuts off at white only at the very end
 float gloss=tx.a, scr=0.;
 if(uWearM==1&&(uHas&4)!=0){ vec4 d=texture(tScratch,vU1); scr=d.a*vc.g*uWear; alb=mix(alb,CUT(d.rgb*2.),scr); gloss*=1.-scr; }
 else if(uWearM==2&&(uHas&4)!=0) alb*=min(vec3(1.),mix(1.,vc.g,uDirt)+texture(tScratch,uKind==6?vU:vU1).rgb);
 else if(uWearM==3&&(uHas&8)!=0) alb*=min(vec3(1.),mix(1.,vc.r,uDirt)+texture(tMask,vU1).rgb);
 float dark=uShade==1?vc.g:uShade==2?vc.b:uShade==3?1.+(vc.b-1.)*uWear:1.; vec3 lack=min(mix(alb,uOver.rgb,uOver.a*(1.-scr)),vec3(1.)); alb*=dark; gloss*=dark;
 vec4 steel=vec4(0.); if(uKind==2||uKind==6){ vec4 d=(uHas&4)!=0?texture(tScratch,uKind==6?vU:vU1):vec4(1.); steel=tx*min(vec4(1.),mix(1.,vc.g,uDirt)+(uKind==6?d.gggg:d))*dark; }          // chrome, rims: the picture is the colour of the metal, its alpha how clear the reflection is
 float aoS=va.x, aoF=va.y, aoA=mix(1.,vc.a,uAoMix), ao=min(aoS*1.12,1.)*mix(1.,aoA,.55); bool matt=(uHas&32)!=0; vec3 c;
 float x=sat(1.-dot(N,V)), see=.4+.6*x*x, thick=1.; vec3 own=vec3(0.), pic=tx.rgb*gain*.5;          // pic: the colour as it is in the car's file
 if(uKind==3){ bool pane=uNum.w>0.; vec4 d=(uHas&8)!=0&&pane?texture(tMask,vU1):vec4(0.); alb=min(2.*mix((pane?toSrgb(pic)*vc.b:pic)*uTint,d.rgb,d.a*vc.g*uWear),vec3(1.)); thick=uSpec.w>=0.?uSpec.w:uNum.w<0.?vc.a:uNum.w*(.2+.8*see); }          // glass: its cracks come with the damage; thicker at the edge; the alpha of the sheet is how strongly it mirrors
 if(uKind==5&&(uHas&8)!=0){ float k=tx.a*uNum.w; vec3 lens=texture(tMask,vU1-uLamp*texture(tMask,vU1).g*vec2(dot(V,T),dot(V,B))).a*uTint; alb=min(2.*mix(pic,lens,k)*uTint2,vec3(1.)); own=.5*lens*mix(pic,vec3(1.),k)*vc.g*uGlow; }          // lamps: the bulb lies behind the lens, vertex G = how bright it burns
 // ---- the finish of the paint, the same for both builds
 float clean=1.-scr, metal=fin.g*clean, coat=fin.b*clean, gb=(1.-fin.r)*clean, gl=mix(gb,1.,coat), film=uFilm>0?sat(eff*2.04-1.04)*clean:0., shift=smoothstep(.35,.60,fin.g), flake=film>0.?film*smoothstep(.14,.46,fin.r):metal*coat*smoothstep(.12,.36,fin.r), pearl=uFilm>0?0.:sat(eff*2.-1.02)*clean, glow=sat(1.-eff*2.04)*clean*uGlowK;          // gb, gl: gloss of the paint itself, of what lies on top
 vec3 fb=uFilmB,fc=uFilmC; if(uFilm==2){ vec4 b=texture(tFilm,vec3(vU,float(vSide))),q=texture(tFilm,vec3(vU,float(vSide)+2.)); fb=b.rgb/max(b.a,.004); fc=q.rgb/max(q.a,.004); }
 vec3 Ns=N,Nf=N,base=lack,Fm=vec3(0.),nacre=vec3(0.),sheen=vec3(0.); float share=mix(1.,mix(.05,.30,coat),metal),wide=metal,Fc=0.,g5=0.,glint=0.,fl=0.,hot=0.,soft=0.;
 if(weight>.003){
  Ns=normalize(mix(G,N,1.-.5*max(metal*gl,coat*.6))); float g=1.-sat(dot(Ns,V)); g5=g*g*g*g*g;
  base=mix(base,mix(hue(base,2.4),uTwo.rgb,uTwo.a),pearl*sat(g*1.5-.15));                       // pearl: towards the second colour at the edges
  if(film>0.){ vec2 uvc=vU*2200.; float cell=max(length(dFdx(uvc)),length(dFdy(uvc))); vec3 h=cellHash(floor(uvc)+float(vSide)*4099.); float x=wayIn(1.-g); fb=toLin(fb); fc=toLin(fc);
   vec3 s=mix(base,ramp(base,fb,fc,sat(x+(h.y-.5)*.30*flake*sat(1.6-cell)))*(1.-.38*smoothstep(.40,1.,x)),film), p=mix(base,fb,film*.26*smoothstep(.45,1.,x));          // colour shift: from one colour to the next, every flake a little off, and deeper where it is seen at a slant. Pearl: over the paint, towards the edge
   base=mix(p,s,shift); share=mix(share,.40,film*shift); nacre=fb*film*(1.-shift); sheen=nacre*(.09+.33*x*x); wide=max(metal,.6*film);
   float even=smoothstep(.96,.999,dot(Ns,G)); hot=mix(.10,.16,even); soft=mix(.90,.55,even)*film*(1.-shift); }          // mica throws a lamp back wide and soft, wider still where the relief tilts it (as in the game's program: rivets were hard dots of light)
  base=mix(base,pow(max(base,1e-4),vec3(1.+1.1*g)),coat*metal*(1.-film));                                 // candy: the longer way through the colour at the edge
  if(flake>0.){ vec2 uvc=vU*(film>0.?2200.:900.); float cell=max(length(dFdx(uvc)),length(dFdy(uvc))), vis=sat(1.6-cell); vec3 h=cellHash(floor(uvc)+float(vSide)*4099.); Nf=normalize(Ns+((h.x-.5)*T+(h.y-.5)*B)*(.6*flake)); glint=flake*mix(.4,8.*smoothstep(.93,1.,fract(h.z*7.-dot(V,h*9.))),vis); fl=.65*flake*vis; }          // flakes: cells on the sheet, each with its own tilt; they melt into the mean when a cell gets smaller than a pixel
  Fc=(.04+(max(gl,.04)-.04)*g5)*mix(1.,coat,metal); Fm=((base+(max(vec3(gb),base)-base)*g5*(1.-film))*metal+sheen)*(1.-Fc); }
#ifdef MATCH
 // ---- what the car's own programs write: t0 light that needs no lamp, t1 = 2 * colour, t2 = 2 * colour of the highlight, ta = its sharpness, t3 = direction.
 // First everything with the factory's look, each kind the way its own program of the game does it (tools/programs.py lists them: these five draw 94 % of all cars)
#define PLAIN(l) texture(tRaw,inLevel(R0),max(l,0.)).rgb
#define MIRROR(l) toLin(PLAIN(l))
 vec3 R0=reflect(-V,N),t0=vec3(0.),t1=min(alb,vec3(1.)),t2,t3=N; float e0=log2(max(uNum.x,1.)), ta=.1*e0, q=0.;
 if(uKind==2||uKind==6){ float F=.5+.5*x*x*x;          // chrome and rims take the level's picture as plain numbers, all others as sRGB (sampler word 0004CF27 / 01C4CF27 in all 17 cars; seen in photo.html)
  t0=.5*PLAIN(4.-.5*log2(max(steel.a,1e-4)))*steel.a*F*uNum.z*uTint*(.25+.5*sqrt(max(N.z,0.)))*vc.a; t1=min(2.*steel.rgb*uTint*uNum.w,vec3(1.)); t2=min(2.*steel.rgb*uTint*F*uNum.y,vec3(1.)); }
 else {
  if(uKind==5){ t0=own+.5*MIRROR(4.-.5*e0)*tx.a*uNum.z*vc.a; q=tx.a*uNum.y; }
  else if(uKind==3){ q=tx.a*(uNum.w>0.?vc.b:1.)*uNum.y; if(uSpec.w<0.) t0=.5*MIRROR(4.-.5*e0)*tx.a*uNum.z*vc.a*(uNum.w<0.?1.:see); }
  else if(matt) q=tx.a*uNum.y*(uWearM==3&&(uHas&8)!=0?min(1.,mix(1.,vc.r,uDirt)+texture(tMask,vU1).b):1.);
  else { float S=max(gloss,1e-4), F=(pow(x,uEdge.x)-1.)*uEdge.y+1., FR=F*uNum.z; t1=min(alb*(1.-FR),vec3(1.)); t0=(.1*S*pow(x,10.)*uSunC+.5*S*FR*MIRROR(4.-.5*log2(S)))*vc.a; ta=.1*log2(max(S*uNum.x,1.)); q=F*S*uNum.y; }          // the body
  q=sat(2.*q); t2=mix(min(normalize(t1+.05)*1.732*q,vec3(1.)),vec3(q),uKind==3?1.:sat(2.*ta-1.)); }
 t0=min(t0,vec3(8.));                                                                                                                                                          // more does not fit into the game's picture
 float lod=cubeLod(R0); vec3 vx=dFdx(N),vy=dFdy(N); float var=min(.5*(dot(vx,vx)+dot(vy,vy)),.2);
 if(weight>.003){ vec3 R=reflect(-V,Ns), rc=cubeAt(R,gl,lod), rb=mix(cubeAt(R,gb,lod),cubeAt(reflect(-V,Nf),.8,lod),fl), a2=base*dark*share*(1.-Fc); float ec=wider(exp2(mix(1.,9.6,gl)),var), eb=wider(exp2(mix(1.,9.6,gb)),var);
  t0=mix(t0,(rc*Fc+rb*Fm)*dark*vc.a*uMirrorK+.1*(.25+.75*gl)*g5*g5*uSunC*vc.a+base*glow,weight); t1=mix(t1,sat3(a2),weight); t2=mix(t2,sat3(2.*(mix(vec3(.04+.5*g5*gl)*mix(.4,1.,gl),base,metal)+hot*nacre)*(1.+glint)*dark),weight); ta=mix(ta,mix(mix(log2(ec),log2(eb),wide),min(log2(eb),4.),soft)*.1,weight); t3=normalize(mix(N,Ns,weight)); }
 // ---- the light: ambient by height of the normal and baked shadow; the sun with the car's own shadow
 vec3 hemi=mix(uDn,uUp,sat(t3.z))*(1.-.5*sat(-t3.z)), h=normalize(uSun+V); float nl=max(dot(t3,uSun),0.), e=exp2(10.*ta), sun=nl>0.?inSun(vP+G*.05)*uSunOn*nl:0.;
 vec3 amb=.5*(uKind==3&&uSpec.w<0.?.125+.375*aoA:.05+.45*aoA)*hemi; c=t0+t1*amb+.25*uSunC*sun*(t1+t2*pow(max(dot(t3,h),0.),e)*(e+2.)*.125);
 float alpha=uKind==3?thick:cover;
 if(uMirror<.5&&uKind==3) c*=alpha;
#else
 float nv=max(dot(N,V),.02), e=max(1.,gloss*uSpec.x), rough=clamp(pow(2./(e+2.),.25),.06,1.), refl=sat(gloss*max(uSpec.y,uSpec.z)); alb*=.94;
 vec3 F0=vec3(refl*(1.-uEdge.y)), edge=vec3(refl); alb*=1.-(matt?0.:uSpec.z)*(1.-uEdge.y);          // paint and metal: the game's own gloss, share of the edge and loss of colour
 if(uKind==2||uKind==6){ alb=min(2.*steel.rgb*uTint*uNum.w,vec3(1.))*.94; edge=uTint*sat(steel.a*uNum.z); F0=edge*.62; rough=mix(.55,.11,sat(steel.a*1.6+.25)); }          // chrome, rims: colour and reflection by the material's own numbers, the reflection stronger than in the match: a studio is brighter than the picture a level mirrors
 else if(uKind==4){ rough=max(rough,.62); F0=vec3(.030); edge=vec3(.30); }
 else if(matt){ rough=clamp(rough,.38,1.); F0=vec3(.025+.10*sat(gloss*uSpec.y)); edge=vec3(.4); }

 if(uKind==0||uKind==1){ band=.15; face=.5; }
 // ---- light from everywhere, floor and lamps
 vec3 E=texture(tIrr,N).rgb*PI*sat(ao)+lampDiffuse(vP,N)*sat(aoS*1.35)*mix(1.,aoA,.5); vec2 g=vP.xy/uFloorHalf*.5+.5; E+=textureLod(tFloor,g,5.).rgb*PI*aoF*sat(.5-.5*N.z);
 c=weight<.997?alb*E/PI+mirror(vP,N,V,nv,F0,rough,ao,edge):vec3(0.);
 if(weight>.003){ vec3 R=reflect(-V,Ns),Rf=reflect(-V,Nf); float rl=widen(Ns,clamp(1.-gl,.03,1.)), rr=widen(Ns,clamp(1.-gb,.03,1.)); band=mix(.12,1.,metal);
  vec3 rb=envOnly(vP,R,rr)+lampMirror(vP,R,rr)*(1.-fl); if(fl>.003) rb+=(textureLod(tEnv,Rf,1.2).rgb-textureLod(tEnv,R,rr*LODS).rgb)*fl+min(lampMirror(vP,Rf,.32),vec3(4.))*(.6*fl+.12*glint); band=.12; face=.6; vec3 rc=Fc>.002?envAt(vP,R,rl):vec3(0.);
  c=mix(c,base*dark*share*(1.-Fc)*.94*E/PI+(rc*Fc+rb*Fm)*hid(ao)+base*glow*2.4,weight); }
 float alpha=cover, fv=pow(1.-max(dot(N,V),.02),5.);
 if(uKind==3){ float F=.06+.94*fv; vec3 R=reflect(-V,N); c=alb*E/PI*thick+(envAt(vP,R,.05)-.72*lampMirror(vP,R,.05))*F*smoothstep(0.,.35,ao); alpha=clamp(thick+F,0.,1.); }
 if(uKind==5) c=alb*E/PI+envAt(vP,reflect(-V,N),.10)*(.04+.96*fv)*smoothstep(0.,.35,ao)+own;
#endif
 if(uMirror>.5){ o=vec4(c,1.); return; }
 c*=uExpo; if(uHover>0.) c+=vec3(.60,.12,.07)*uHover*(.09+.75*pow(1.-max(dot(N,V),.02),2.5));
 if(uCur.w>0.){ float q=length(vP-uCur.xyz), px=min(length(fwidth(vP)),uCur.w*.12); c=mix(c,vec3(1.9),smoothstep(px*1.5,px*.5,abs(q-uCur.w))*.85); }
 o=vec4(c/(1.+max(c.r,max(c.g,c.b))),alpha); }`;
export const CAR_FS = CAR, CARM_FS = '#define MATCH\n' + CAR;

export const DEPTH_VS = `in vec3 aPos; in vec2 aUv; uniform mat4 uVP; out vec2 vU; void main(){ vU=aUv; gl_Position=uVP*vec4(aPos,1.); }`;
export const DEPTH_FS = `void main(){}`;
export const DEPTHCUT_FS = `in vec2 vU; uniform sampler2D tCut; void main(){ if(texture(tCut,vU).r<.42) discard; }`;

// ---- occlusion, measured: the car's depth seen from many directions, added up at every vertex and on the floor
export const AOV_VS = `in vec3 aPos; in vec4 aNrm; uniform mat4 uVP; uniform vec3 uDir; uniform float uAoW,uAoH; out vec3 vS; out float vW; flat out float vUp;
void main(){ int w=int(uAoW); vec3 n=normalize(aNrm.xyz); vec4 q=uVP*vec4(aPos+n*.035+uDir*.03,1.); vS=q.xyz*.5+.5; vW=max(0.,dot(n,uDir)); vUp=uDir.z; gl_PointSize=1.;
 gl_Position=vec4((float(gl_VertexID%w)+.5)/uAoW*2.-1.,(float(gl_VertexID/w)+.5)/uAoH*2.-1.,0.,1.); }`;
export const AOV_FS = `in vec3 vS; in float vW; flat in float vUp; uniform sampler2DShadow tD; out vec4 o; void main(){ float v=texture(tD,vS)*vW; o=vUp>0.?vec4(v,0.,vW,0.):vec4(0.,v,0.,vW); }`;
export const AOF_FS = `in vec2 vQ; uniform mat4 uVP; uniform vec3 uDir; uniform float uGround,uFloorHalf; uniform sampler2DShadow tD; out vec4 o;
void main(){ vec4 q=uVP*vec4((vQ*2.-1.)*uFloorHalf,uGround,1.); float v=texture(tD,q.xyz*.5+.5)*uDir.z; o=vec4(v,0.,uDir.z,0.); }`;
export const AON_FS = `in vec2 vQ; uniform sampler2D tS; out vec4 o; void main(){ vec4 s=texelFetch(tS,ivec2(gl_FragCoord.xy),0); o=vec4(s.x/max(s.z,1e-3),s.y/max(s.w,1e-3),s.z,1.); }`;

// ---- the floor: light that arrives there (texture), then the floor itself with the mirrored car.   uFloorKind: 0 studio 1 garage 2 sand 3 wet street 4 booth 5 the ground of a level
const FLOOR = BOOTH + `
uniform int uFloorKind; uniform float uSize,uRing,uDome; uniform samplerCube tLevel;                      // uDome = how high above the ground the level's picture was taken: its lower half is laid flat on the floor, so ground and distance run into each other
vec3 floorColor(vec2 p,out float rough){ if(uFloorKind==1){ float n=fbm(vec3(p*.35,1.)),m=fbm(vec3(p*2.7,4.)); vec2 g=abs(fract(p/9.+.5)-.5)*9.; float j=smoothstep(.05,.02,min(g.x,g.y)); rough=mix(.35,.75,smoothstep(.35,.7,n)); return mix(vec3(.105,.098,.090),vec3(.045,.041,.038),n)*(.8+.4*m)*(1.-.6*j); }
 if(uFloorKind==2){ float n=fbm(vec3(p*.5,1.)),m=fbm(vec3(p*6.,4.)); rough=1.; return mix(vec3(.30,.18,.105),vec3(.17,.10,.062),n)*(.75+.5*m); }
 if(uFloorKind==3){ float n=fbm(vec3(p*.22,1.)); rough=mix(.12,.85,smoothstep(.40,.56,n)); return mix(vec3(.010),vec3(.028,.028,.032),smoothstep(.40,.56,n))*(.8+.4*fbm(vec3(p*9.,2.))); }
 if(uFloorKind==4){ float n=fbm(vec3(p*.13,1.)),m=fbm(vec3(p*1.9,4.)),k=smoothstep(.28,.70,n*.88+m*.12); rough=mix(.085,.27,k); return mix(vec3(.010,.009,.009),vec3(.030,.026,.024),k)*(.65+.7*m); }
 rough=.42; return vec3(.105,.107,.114); }
float ringAt(vec2 p,float blur){ return neon(length(p)-uRing,.055*uSize,blur); }
vec3 redLight(vec2 p,float a){ float r=length(p)-uRing; return WARM*(redFloor(p/uSize)*10.*a+.45*.04/(sq(r/uSize)+.04)); }
`;
export const LIT_FS = COMMON + LAMPS + LEVEL + FLOOR + `in vec2 vQ; uniform float uGround,uFloorHalf; uniform sampler2D tFA; uniform samplerCube tIrr; out vec4 o;
void main(){ vec2 p=(vQ*2.-1.)*uFloorHalf; float r,a=texture(tFA,vQ).r; vec3 k=floorColor(p,r); vec3 E=texture(tIrr,vec3(0,0,1)).rgb*PI*a+lampDiffuse(vec3(p,uGround),vec3(0,0,1))*mix(a*a,a,.5); vec3 c=vec3(0.); if(uFloorKind==4){ E+=redLight(p,a); c=RED*10.*ringAt(p,uFloorHalf/256.); } o=uFloorKind==5?vec4(textureLod(tLevel,inLevel(vec3(p,-uDome)),1.).rgb*mix(.10,1.,a*sqrt(a)),a):vec4(k*E/PI+c,a); }`;
const SOFT = `// a level's picture out of focus, like behind a real camera (it has only 256 dots a side)
vec3 soft(samplerCube t,vec3 q){ q=normalize(q); vec3 a=normalize(cross(q,vec3(.001,0.,1.))), g=cross(q,a), c=vec3(0.); for(int i=0;i<20;i++){ float r=sqrt((float(i)+.5)/20.)*.017, w=float(i)*2.39996; c+=textureLod(t,q+(a*cos(w)+g*sin(w))*r,1.).rgb; } return c/20.; }
`;
export const FLOOR_VS = `uniform mat4 uVP; uniform float uGround; out vec3 vP; void main(){ vec2 p=vec2((gl_VertexID&1)*2-1,(gl_VertexID&2)-1)*400.; vP=vec3(p,uGround); gl_Position=uVP*vec4(vP,1.); }`;
export const FLOOR_FS = COMMON + LAMPS + LEVEL + FLOOR + SOFT + `in vec3 vP; uniform vec3 uEye,uBack,uLo,uHi; uniform float uFloorHalf,uExpo,uGround,uFar; uniform vec2 uView; uniform sampler2D tFloor,tFA,tRefl,tLut; uniform samplerCube tEnv,tIrr; out vec4 o;
void main(){ if(uFloorKind==4&&(abs(vP.x)>BOX.x*uSize||abs(vP.y)>BOX.y*uSize)) discard;
 vec3 V=normalize(uEye-vP); if(uFloorKind==5){ if(length(vP.xy)>uFar) discard; float a=texture(tFA,vP.xy/uFloorHalf*.5+.5).r, n=max(V.z,.02); vec2 q=gl_FragCoord.xy/uView; vec4 m=textureLod(tRefl,q,3.2); vec3 e=textureLod(tEnv,reflect(-V,vec3(0,0,1)),2.4).rgb, d=inLevel(vec3(vP.xy,-uDome)), g=texture(tLevel,d).rgb, sun=uSunC*max(uSun.z,0.); float far=smoothstep(.30,.95,length(vP.xy)/uFar); if(far>0.) g=mix(g,soft(tLevel,d),far);
  // k: the car's mirror image instead of the sky's; never more taken away than half of what is there
  vec3 c=g*(uUp*mix(.42,1.,a)+sun*(inSun(vP)*mix(uSunOn,1.,far)))/(uUp+sun); { float k=.03+.40*pow(1.-n,5.), off=lum(e)*m.a*k; c+=m.rgb*k-e*(m.a*k*min(1.,.45*lum(c)/max(off,1e-5))); } c=max(c,0.)*uExpo; o=vec4(c/(1.+max(c.r,max(c.g,c.b))),1.); return; }          // already lit by the level: only the car's shadow and its mirror image are added
 float r; vec3 k=floorColor(vP.xy,r); vec2 g=vP.xy/uFloorHalf*.5+.5; float a=texture(tFA,g).r, nv=max(V.z,.02); vec3 dif=texture(tFloor,g).rgb; vec2 q=gl_FragCoord.xy/uView;
 if(uFloorKind==4) dif=k*(texture(tIrr,vec3(0,0,1)).rgb*a+(lampDiffuse(vP,vec3(0,0,1))*mix(a*a,a,.5)+redLight(vP.xy,a))/PI);                     // sharp here; the texture (with the ring in it) is for the car's reflections
 vec2 kf=texture(tLut,vec2(nv,r)).rg; float F=uFloorKind==4?.13*kf.x+kf.y*mix(1.,.55,r):.045*kf.x+kf.y*mix(.9,.25,r);
 vec3 R=reflect(-V,vec3(0,0,1)), b0=(uLo-vP)/R, b1=(uHi-vP)/R, bn=min(b0,b1); float tb=max(max(bn.x,max(bn.y,bn.z)),.9*uSize/max(R.z,.12)), l=clamp(log2(1.+r*r*1.1*tb/(length(uEye-vP)+tb)*uView.y),0.,6.5); vec2 px=exp2(l)*1.6/uView; float l1=max(0.,l-.6);
 vec4 m=textureLod(tRefl,q,l)*.36+.16*(textureLod(tRefl,q+px*vec2(1.,.4),l1)+textureLod(tRefl,q+px*vec2(-.4,1.),l1)+textureLod(tRefl,q-px*vec2(1.,.4),l1)+textureLod(tRefl,q-px*vec2(-.4,1.),l1)); vec3 env=(uFloorKind==4?boothAt(vec3(vP.xy,.001*uSize)/uSize,R,r*r*.55+.003):textureLod(tEnv,R,r*6.).rgb)+lampMirror(vP,R,r)*(uFloorKind==4?.17:1.);
 vec3 mir=env*smoothstep(0.,.6,a)*(1.-m.a)+m.rgb;
 vec3 c=dif+mir*F*(uFloorKind==2?0.:1.); if(uFloorKind==4){ float rr=length(vP.xy)-uRing, w=fwidth(rr); c*=1.-.7*smoothstep(.20*uSize+w,.15*uSize,abs(rr)); c+=(RED*6.+vec3(.0,.21,.17))*neon(rr,.036*uSize,w*.7); } else c=mix(c,uBack,smoothstep(uFloorHalf*.75,uFloorHalf*2.6,length(vP.xy))); c*=uExpo; o=vec4(c/(1.+max(c.r,max(c.g,c.b))),1.); }`;
export const BACK_FS = COMMON + BOOTH + LEVEL + SOFT + `in vec2 vQ; uniform mat4 uInv; uniform vec3 uEye,uBack; uniform float uExpo,uBackSharp,uSize,uGround,uDome,uFar; uniform samplerCube tEnv; out vec4 o;          // uBackSharp 9: a level. Its picture stands upright on a dome of uFar feet round the car (inside of it the floor shows the ground)
void main(){ vec4 p=uInv*vec4(vQ*2.-1.,1.,1.); vec3 d=normalize(p.xyz/p.w-uEye); vec3 c; if(uBackSharp>8.){ vec3 e=uEye-vec3(0,0,uGround); float b=dot(e,d), t=-b+sqrt(max(b*b-dot(e,e)+uFar*uFar,0.)); vec3 q=e+d*t; c=soft(tEnv,inLevel(vec3(q.xy,max(q.z,0.)-uDome))); } else if(uBackSharp<-1.5) c=boothAt((uEye-vec3(0,0,uGround))/uSize,d,.0012); else if(uBackSharp>=0.) c=textureLod(tEnv,d,uBackSharp).rgb; else { float r=length((vQ-vec2(.5,.54))*vec2(1.25,1.)); c=uBack*mix(1.9,.42,smoothstep(0.,.75,r)); c=mix(uBack,c,smoothstep(.0,.10,d.z)); }
 c*=uExpo; o=vec4(c/(1.+max(c.r,max(c.g,c.b))),1.); }`;

// ---- finishing: glow, curve, a little vignette, dither
// GAME: the finished picture of a match. value (= scene * 1.984 * exposure) -> what is above 2 goes into the glow -> Hable's curve with the game's numbers, white at 4 -> saturation, tint of the level -> sRGB   (rsx_live_draw.c 7177-7490 of the port, which was checked against the original)
const GAME = `
vec3 bright(vec3 e){ float m=(floor(max(max(e.r,max(e.g,e.b)),0.)*16.)+1.)/16.; return e*(clamp(m-2.,0.,3.)/m); }
vec3 hable(vec3 x){ return (x*(.06*x+.005)+.00075)/(x*(.06*x+.02)+.00375)-.2; }
`;
export const DOWN_FS = COMMON + GAME + `in vec2 vQ; uniform sampler2D tS; uniform float uFirst; out vec4 o; vec3 g(vec2 q){ vec3 c=texture(tS,q).rgb; if(uFirst>.5){ c=c/max(1.-max(c.r,max(c.g,c.b)),.004); c=min(c,vec3(40.)); c=uFirst>1.5?bright(c)*.25:c*smoothstep(.7,2.2,max(c.r,max(c.g,c.b))); } return c; }
void main(){ vec2 t=1./vec2(textureSize(tS,0)); o=vec4((g(vQ)*2.+g(vQ+t*vec2(1.5,.5))+g(vQ+t*vec2(-.5,1.5))+g(vQ+t*vec2(-1.5,-.5))+g(vQ+t*vec2(.5,-1.5))+g(vQ+t*vec2(2.5,-2.))*.5+g(vQ+t*vec2(-2.5,2.))*.5)/7.,1.); }`;
export const UP_FS = `in vec2 vQ; uniform sampler2D tS; uniform float uK; out vec4 o; void main(){ vec2 t=1./vec2(textureSize(tS,0)); vec3 c=texture(tS,vQ).rgb*4.; for(int i=0;i<4;i++){ vec2 d=vec2((i&1)*2-1,(i&2)-1); c+=texture(tS,vQ+t*d).rgb*2.; } o=vec4(c/12.*uK,1.); }`;
export const POST_FS = COMMON + GAME + `in vec2 vQ; uniform sampler2D tS,tG; uniform float uGlow,uVig,uGame; uniform vec4 uGrade; out vec4 o;
vec3 curve(vec3 x){ return sat3((x*(2.35*x+.04))/(x*(2.30*x+.60)+.13)); }
void main(){ vec3 c=texture(tS,vQ).rgb; c=c/max(1.-max(c.r,max(c.g,c.b)),.004); vec3 g=texture(tG,vQ).rgb*uGlow; float l;
 if(uGame>.5){ c=hable(c-bright(c)+g)/.739641; l=lum(c); c=sat3((l+(c-l)*uGrade.a)*uGrade.rgb); }
 else { c+=g; l=lum(c); c=mix(vec3(l),c,1.06); vec3 a=curve(c), b=c*(curve(vec3(max(l,1e-4)))/max(l,1e-4)); c=mix(a,sat3(b),.35); }
 c*=1.-uVig*dot(vQ-.5,vQ-.5)*1.5; c=toSrgb(c); c+=(hash(vec3(gl_FragCoord.xy,1.))-.5)/255.; o=vec4(c,1.); }`;

// ---- the paint sheet: the game's own mixture (white car, protection, skin, two colours) and how much of a place is paint
export const MIX_FS = `in vec2 vQ; uniform sampler2D tBase,tProt,tSkin; uniform vec3 uK1,uK2; uniform float uSkinOn; layout(location=0) out vec4 o; layout(location=1) out vec4 w;
vec3 S(vec3 c){return mix(c*12.92,1.055*pow(max(c,0.),vec3(1./2.4))-.055,step(.0031308,c));}
void main(){ vec4 A=texture(tBase,vQ); vec3 C=S(A.rgb), P=S(texture(tProt,vQ).rgb); vec4 K=uSkinOn>.5?texture(tSkin,vQ):vec4(1.); vec3 s=S(K.rgb); vec3 d=C-P, t1=(uK1-P)*d, t2=(uK2*C*s-P)*d; o=vec4(P+mix(t2,t1,K.a),A.a); w=vec4(clamp((max(d.r,max(d.g,d.b))-.06)*2.6,0.,1.),dot(d,vec3(.333)),0.,1.); }`;
// a picture put on the car from a direction: the mesh is drawn INTO the sheet, every texel knows its place on the car
export const DECAL_VS = `in vec3 aPos; in vec4 aNrm; in vec2 aUv; uniform vec2 uOff; out vec3 vP,vN; void main(){ vP=aPos; vN=aNrm.xyz; gl_Position=vec4((aUv+uOff)*2.-1.,0.,1.); }`;
export const DECAL_FS = `in vec3 vP,vN; uniform vec3 uO,uX,uY,uZ; uniform float uDeep,uRound,uAlpha,uHalf; uniform vec3 uCol; uniform sampler2D tI; out vec4 o;
vec3 L(vec3 c){return mix(c/12.92,pow((c+.055)/1.055,vec3(2.4)),step(.04045,c));} vec3 S(vec3 c){return mix(c*12.92,1.055*pow(max(c,0.),vec3(1./2.4))-.055,step(.0031308,c));}
void main(){ vec3 d=vP-uO; vec2 q=vec2(dot(d,uX)/dot(uX,uX),dot(d,uY)/dot(uY,uY)); float z=dot(d,uZ); if(abs(z)>uDeep||dot(normalize(vN),uZ)<.12) discard; vec4 c;
 if(uRound>.5){ float r=length(q); c=vec4(uCol,smoothstep(1.,uRound>1.5?.0:.86,r)); } else { if(max(abs(q.x),abs(q.y))>1.) discard; c=texture(tI,vec2(q.x*.5+.5,.5-q.y*.5)); }
 if(uHalf<1.) c.rgb=S(L(c.rgb)*uHalf); c.a*=uAlpha*smoothstep(.12,.3,dot(normalize(vN),uZ)); o=vec4(c.rgb*c.a,c.a); }`;
