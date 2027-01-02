// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// All GLSL of the paint engine. Everything that paints the sheet is a draw of the car's own triangles laid out in the sheet ("sheet mesh"):
// the pixel shader gets the exact place and normal ON THE CAR of the texel it fills, so seams of the UV layout do not exist for a layer.

export const SHEET_VS = `
in vec3 aPos;in vec3 aNrm;in vec2 aUv;in float aPart;in float aExtra;
out vec3 wP;out vec3 wN;out vec2 sUv;flat out int vPart;invariant gl_Position;
void main(){wP=aPos;wN=aNrm;sUv=aUv;vPart=int(aPart);gl_Position=vec4(aUv*2.-1.,aExtra*2.-1.,1.);}`;

// the same mesh, but each corner is named by a list: (sheet vertex, item) ; items = pieces of a brush stroke or sharp edges of the car
export const PULL_VS = `
uniform highp usampler2D uList;uniform sampler2D uVerts;
out vec3 wP;out vec3 wN;out vec2 sUv;flat out int vPart;flat out int vItem;invariant gl_Position;
void main(){uvec2 e=texelFetch(uList,ivec2(gl_VertexID&2047,gl_VertexID>>11),0).xy;int i=int(e.x)*3;
 vec4 a=texelFetch(uVerts,ivec2(i&2047,i>>11),0),b=texelFetch(uVerts,ivec2((i+1)&2047,(i+1)>>11),0),c=texelFetch(uVerts,ivec2((i+2)&2047,(i+2)>>11),0);
 wP=a.xyz;wN=b.xyz;sUv=c.xy;vPart=int(b.w);vItem=int(e.y);gl_Position=vec4(c.xy*2.-1.,a.w*2.-1.,1.);}`;

// The game shows every colour of a car file TWICE as bright (linear light): 188 in the file is full white on the car (render.md 3.2, view3d.md 5). So there are two kinds of numbers:
//   as SEEN   = what the player chose and what the car shows. Everything in the engine: documents, pictures, the working sheets, the views
//   as STORED = what is in the car's own files and in ours. bake.js turns the one into the other, original and result can never drift apart
export const SEEN = `
vec3 toLin(vec3 v){return mix(v/12.92,pow((v+.055)/1.055,vec3(2.4)),step(.04045,v));}vec3 toNum(vec3 l){return mix(l*12.92,1.055*pow(l,vec3(1./2.4))-.055,step(.0031308,l));}
vec3 seen(vec3 stored){return toNum(min(toLin(stored)*2.,vec3(1.)));}vec3 stored(vec3 seen_){return toNum(toLin(seen_)*.5);}`;

export const NOISE = `
uniform sampler3D uNoise;
vec4 vn(vec3 p){vec3 i=floor(p),f=p-i;f=f*f*(3.-2.*f);return texture(uNoise,(i+f+.5)/64.);}
float fbm(vec3 p){return vn(p).r*.5+vn(p*2.03+7.1).g*.25+vn(p*4.09+3.7).b*.125+vn(p*8.21+1.3).a*.125;}
float hash(vec3 p){p=fract(p*.3183099+.1);p*=17.;return fract(p.x*p.y*p.z*(p.x+p.y+p.z));}`;

// ---- head of every layer shader. FINISH = second pass, writes (rough, metal, coat) and (effect)
// mask() = everything that limits a layer: opacity, parts, eraser, the layer it is clipped to, "worn". put() = the paint itself: material, blend.
export const LAYER = NOISE + `
in vec3 wP;in vec3 wN;in vec2 sUv;flat in int vPart;
uniform float uOp,uSlice,uFinW,uWorn,uStuffScale;uniform vec4 uFin;uniform sampler2D uParts;uniform int uUseParts,uUseMask,uUseClip,uStuff,uHard;uniform sampler2DArray uMask,uClip,uPanel;
#ifdef FINISH
layout(location=0) out vec4 oF;layout(location=1) out vec4 oG;
#ifdef FILM
uniform vec3 uFilmB,uFilmC;
#endif
#else
layout(location=0) out vec4 oC;
#endif
// 4 texels of the panel map, compared first and mixed then: a clean soft edge
float panel(){vec2 s=vec2(textureSize(uPanel,0).xy),p=sUv*s-.5,f=fract(p);ivec2 i=ivec2(floor(p));float v[4];for(int k=0;k<4;k++){ivec2 q=clamp(i+ivec2(k&1,k>>1),ivec2(0),ivec2(s)-1);v[k]=texelFetch(uParts,ivec2(int(texelFetch(uPanel,ivec3(q,int(uSlice)),0).r*255.+.5),0),0).r;}return mix(mix(v[0],v[1],f.x),mix(v[2],v[3],f.x),f.y);}
float mask(){float m=uOp;if(uUseParts==1)m*=panel();if(uUseMask==1)m*=texture(uMask,vec3(sUv,uSlice)).r;if(uUseClip==1)m*=texture(uClip,vec3(sUv,uSlice)).a;
 if(uWorn>0.){float t=.24+.50*uWorn;m*=smoothstep(t-.02,t+.03,.45*fbm(wP*2.3+40.)+.55*fbm(wP*13.+9.));}return m;}
// what the paint is made of: 1 carbon fibre, 2 rust, 3 brushed metal, 4 big metal flakes. Lies in the volume of the car: no seams
void stuff(inout vec3 c,inout vec4 fin){vec3 n=abs(normalize(wN)),p=wP/uStuffScale;vec2 f=n.x>n.y&&n.x>n.z?p.yz:n.y>n.z?p.xz:p.xy;float l=dot(c,vec3(.299,.587,.114));
 if(uStuff==1){vec2 k=f*12.,i=floor(k),r=fract(k);bool h=mod(i.x+i.y,4.)<2.;float u=h?r.y:r.x,s=(.45+.55*sin(3.14159*u))*(.85+.15*sin((h?k.x:k.y)*25.))*(h?1.:.55);c=c*(.30+.95*s)+.035*s;fin=vec4(.34,0.,1.,.502);}
 else if(uStuff==2){float b=fbm(p*1.3),m=fbm(p*6.),g=fbm(p*24.);c=mix(vec3(.13,.055,.03),vec3(.50,.22,.085),smoothstep(.30,.68,.45*b+.30*m+.25*g));c=mix(c,vec3(.72,.42,.20),.55*smoothstep(.60,.74,g));c*=.55+.75*l;fin=vec4(.95,0.,0.,.502);}
 else if(uStuff==3){float v=.6*vn(vec3(p.x*70.,p.y*1.3,p.z*70.)).r+.4*vn(vec3(p.x*190.,p.y*2.7,p.z*190.)).g;c*=.74+.5*v;fin=vec4(.24+.30*v,1.,0.,.502);}
 else{vec3 q=floor(p*70.);float v=hash(q+.5),w=hash(q.zxy+7.5);c*=.45+1.1*v;fin=vec4(.16+.4*w,1.,1.,.502);}}
void put(vec3 c,float a,vec4 fin){if(uStuff>0)stuff(c,fin);
#ifdef FILM
 oF=vec4(uFilmB*a,a);oG=vec4(uFilmC*a,a);          // the second and the third colour of pearl and colour shift (film.js)
#elif defined(FINISH)
 float f=a*uFinW;oF=vec4(fin.rgb*f,f);oG=vec4(fin.a*f,0.,0.,f);
#else
 if(uHard==1)oC=vec4(mix(vec3(1.),1.-abs(2.*c-1.),a),1.);else if(uHard==2)oC=vec4(max(2.*c-1.,0.)*a,0.);else oC=vec4(c*a,a);     // hard: "texture" blend in two draws
#endif
}
`;

// ---- fill: one colour or a gradient through the car
export const FILL_FS = LAYER + `
uniform vec3 uCol;uniform int uGrad;uniform vec4 uAxis;uniform sampler2D uRamp;
void main(){vec4 c=vec4(uCol,1.);if(uGrad==1)c=texture(uRamp,vec2(clamp(dot(wP,uAxis.xyz)+uAxis.w,.002,.998),.5));else if(uGrad==2)c=texture(uRamp,vec2(clamp(distance(wP,uAxis.xyz)*uAxis.w,.002,.998),.5));put(c.rgb,c.a*mask(),uFin);}`;

// ---- projector: car space -> picture space. q.xy = 0..1 on the picture (v down), q.z = depth behind the projector plane in car units
export const PROJ = `
uniform mat4 uProj;uniform vec3 uOut;uniform vec2 uLim;uniform float uReach,uDepthK;uniform sampler2D uDepth;uniform int uThrough;uniform vec2 uSize;uniform int uFlip;uniform sampler2D uFoil;uniform float uWrap;
vec2 foil(vec2 q){return uWrap<.5?q:q+texture(uFoil,(clamp(q,0.,1.)*(uWrap-1.)+.5)/uWrap).rg;}            // "wrapped": wrap.js
const float DM=.06;                                                    // margin of the depth map
float gate(vec3 q){if(uThrough==1)return 1.;
 float a=smoothstep(uLim.x,uLim.y,dot(normalize(wN),uOut));if(a<=0.)return 0.;
 vec2 t=(q.xy+DM)/(1.+2.*DM),s=1.2/vec2(textureSize(uDepth,0));float v=0.;
 for(int i=0;i<5;i++){vec2 o=i==0?vec2(0.):vec2((i&1)==0?1.:-1.,i<3?1.:-1.)*s;float z=(texture(uDepth,t+o).r*2.-1.)*uDepthK;v+=1.-smoothstep(uReach*.75,uReach,q.z-z);}
 return a*v*.2;}
`;
export const DEPTH_VS = `in vec3 aPos;uniform mat4 uProj;uniform float uDepthK;const float DM=.06;void main(){vec3 q=(uProj*vec4(aPos,1.)).xyz;vec2 t=(q.xy+DM)/(1.+2.*DM);gl_Position=vec4(t*2.-1.,q.z/uDepthK,1.);}`;
export const DEPTH_FS = `void main(){}`;

export const PICTURE_FS = LAYER + PROJ + `
uniform sampler2D uPic;uniform int uFlat;uniform vec4 uRect;uniform vec2 uTurn;uniform vec4 uTint;uniform vec4 uAdj;uniform vec4 uKey;uniform float uKeySoft,uFeather;uniform int uTile;uniform vec2 uRep;
vec3 adj(vec3 c){float l=dot(c,vec3(.299,.587,.114));c=mix(vec3(l),c,uAdj.y);c=(c-.5)*uAdj.w+.5+uAdj.z;
 if(uAdj.x!=0.){float s=sin(uAdj.x),k=cos(uAdj.x);vec3 a=vec3(.57735);c=c*k+cross(a,c)*s+a*dot(a,c)*(1.-k);}return clamp(c,0.,1.);}
void main(){vec3 q=(uProj*vec4(wP,1.)).xyz;vec2 t=foil(q.xy);if(uFlat==1){vec2 d=sUv-uRect.xy;t=vec2(dot(d,uTurn),dot(d,vec2(-uTurn.y,uTurn.x)))/uRect.zw+.5;}if(uFlip==1)t.x=1.-t.x;vec2 fw=max(fwidth(t),vec2(1e-6));vec2 tt=uTile==1?t*uRep:t;vec4 c=texture(uPic,tt);
 vec2 e=clamp(min(t,1.-t)/fw+.5,0.,1.);float a=e.x*e.y;if(uFeather>0.){vec2 d=min(t,1.-t)*uSize;a*=smoothstep(0.,uFeather,min(d.x,d.y));}
 float g=(uFlat==1?1.:gate(q))*mask()*a;if(g<=0.)discard;
 vec3 rgb=c.a>0.?c.rgb/c.a:vec3(0.);float al=c.a;
 if(uKey.w>0.)al*=smoothstep(uKey.w,uKey.w+uKeySoft,distance(rgb,uKey.rgb));
 rgb=adj(rgb);rgb=mix(rgb,uTint.rgb,uTint.a);put(rgb,al*g,uFin);}`;

// ---- shapes: computed, not stored: sharp at every size
export const SHAPE_FS = LAYER + PROJ + `
uniform int uKind;uniform vec4 uP;uniform vec4 uCol,uCol2;uniform float uLine,uSoft;uniform int uGrad;uniform sampler2D uRamp;uniform float uAng;
float box(vec2 p,vec2 b,float r){vec2 d=abs(p)-b+r;return length(max(d,0.))+min(max(d.x,d.y),0.)-r;}
float star(vec2 p,float r,float n,float k){float a=3.14159265/n,b=mod(atan(p.x,p.y),2.*a)-a;p=length(p)*vec2(cos(b),abs(sin(b)));                 // n points, tip up, valleys at radius r*k ; k = cos(pi/n) is a plain polygon
 vec2 T=vec2(cos(a),sin(a))*r,e=vec2(r*k,0.)-T,w=p-T;float h=clamp(dot(w,e)/dot(e,e),0.,1.);return length(w-e*h)*(e.x*w.y-e.y*w.x<0.?-1.:1.);}
float ellipse(vec2 p,vec2 r){float k=length(p/r),g=length(p/(r*r));return k<1e-4?-min(r.x,r.y):k*(k-1.)/g;}
void main(){vec3 q=(uProj*vec4(wP,1.)).xyz;vec2 t=foil(q.xy);if(uFlip==1)t.x=1.-t.x;vec2 h=uSize*.5,p=(t-.5)*uSize;p.y=-p.y;float d;vec4 c=uCol;
 if(uKind==0)d=box(p,h,uP.x*min(h.x,h.y));
 else if(uKind==1)d=ellipse(p,h);
 else if(uKind==2)d=star(p*vec2(1.,h.x/h.y),h.x,max(uP.x,3.),clamp(uP.y,.05,1.));                       // star: points, inner radius
 else if(uKind==3){float n=max(uP.x,1.),g=uP.y,w=uSize.x/(n+(n-1.)*g),s=w*(1.+g),x=p.x+h.x;float k=clamp(floor((x+g*w*.5)/s),0.,n-1.);d=max(abs(x-k*s-w*.5)-w*.5,abs(p.y)-h.y);}  // n stripes, gap
 else if(uKind==4){float s=uP.x*uSize.y;float y=p.x+abs(p.y)*uP.y;float m=mod(y,s*2.)-s;d=max(abs(m)-s*.5,box(p,h,0.));}                         // chevrons
 else if(uKind==5){vec2 k=p/(uP.x*uSize.y);vec2 f=abs(fract(k*.5)-.5)*2.-.5;float s=f.x*f.y;vec2 w=fwidth(k);d=max(box(p,h,0.),-sign(s)*min(abs(f.x),abs(f.y))*uP.x*uSize.y);}   // checker
 else if(uKind==6){float s=uP.x*uSize.y;float y=(p.x+p.y*uP.y)/length(vec2(1.,uP.y));float m=mod(y,s*2.)-s;d=max(abs(m)-s*.5,box(p,h,0.));}                       // slanted bars (hazard)
 else if(uKind==7){float n=max(uP.x,1.),y=t.y*n,k=clamp(floor(y),0.,n-1.),r=fract(sin(k*12.9898+uP.z)*43758.5453),r2=fract(sin(k*78.233+uP.z)*24634.6345),L=uSize.x*(1.-uP.y*r),x=p.x+h.x;d=max(max(-x,x-L),(abs(y-k-.5)-.5*(.3+.6*r2))*uSize.y/n);}   // speed lines: rows, raggedness, seed
 else {float s=uP.x*uSize.y;vec2 k=p/s;k=mat2(.7071,-.7071,.7071,.7071)*k;vec2 f=fract(k)-.5;float r=clamp(uP.y*(.5+.5*p.x/h.x)*.9,0.,.75);d=max((length(f)-r)*s,box(p,h,0.));}         // halftone
 float w=max(length(vec2(dFdx(d),dFdy(d))),1e-6);float a=uSoft>0.?1.-smoothstep(-uSoft,uSoft*.02+w,d):clamp(.5-d/w,0.,1.);
 if(uGrad==1){float s=sin(uAng),k=cos(uAng);c=texture(uRamp,vec2(clamp(dot(p/uSize,vec2(k,s))/(abs(k)+abs(s))+.5,.002,.998),.5));}
 if(uLine>0.){float i=clamp(.5-(d+uLine)/w,0.,1.);c=mix(uCol2,c,i);}
 float g=gate(q)*mask()*a*c.a;if(g<=0.)discard;put(c.rgb,g,uFin);}`;

// ---- patterns in the volume of the car: no seams, no stretching, nothing to place
export const PATTERN_FS = LAYER + `
uniform int uKind;uniform float uScale;uniform vec3 uC0,uC1,uC2,uC3;uniform vec4 uP;uniform vec3 uMove;uniform sampler2D uPic;
vec3 axis(vec3 n){n=abs(n);return n.x>n.y&&n.x>n.z?vec3(1.,0.,0.):n.y>n.z?vec3(0.,1.,0.):vec3(0.,0.,1.);}
vec2 flatten(vec3 p,vec3 a){return a.x>.5?p.yz:a.y>.5?p.xz:p.xy;}
float cut(float v,float t){float w=max(fwidth(v),1e-5)*.75;return smoothstep(t-w,t+w,v);}
void main(){vec3 n=normalize(wN),p=(wP+uMove)/uScale;vec3 ax=axis(n);vec2 f=flatten(p,ax);vec3 c=uC0;vec4 fin=uFin;float a=1.;
 if(uKind==0){float n1=fbm(p*1.),n2=fbm(p*1.3+11.),n3=fbm(p*1.7+23.);c=mix(c,uC1,cut(n1,.5-.1*uP.x));c=mix(c,uC2,cut(n2,.53-.1*uP.x));c=mix(c,uC3,cut(n3,.58-.1*uP.x));}
 else if(uKind==1){vec3 g=floor(p*6.)/6.;vec3 g2=floor(p*12.)/12.;float n1=mix(fbm(g*.8),fbm(g2*2.),.3),n2=mix(fbm(g*1.1+9.),fbm(g2*2.+5.),.3),n3=mix(fbm(g*1.3+21.),fbm(g2*2.+15.),.3);c=n3>.56?uC3:n2>.52?uC2:n1>.48?uC1:uC0;}
 else if(uKind==2){vec2 k=f*8.;vec2 i=floor(k);float d=mod(i.x+i.y,4.);bool h=d<2.;vec2 r=fract(k);float u=h?r.y:r.x;float s=.55+.45*sin(3.14159*u);float th=.85+.15*sin((h?k.x:k.y)*25.);c=mix(uC0,uC1,s*th*(h?1.:.62));}   // carbon twill
 else if(uKind==3){vec2 s=vec2(1.,1.7320508),k=f*3.;vec2 A=mod(k,s)-s*.5,B=mod(k-s*.5,s)-s*.5;vec2 g=dot(A,A)<dot(B,B)?A:B;vec2 q=abs(g);float d=.5-max(q.x,dot(q,s*.5));float w=max(fwidth(k.x),fwidth(k.y));c=mix(uC0,uC1,smoothstep(uP.x*.2-w,uP.x*.2+w,d));}  // hexagons
 else if(uKind==4){float k=dot(f,vec2(cos(uP.y),sin(uP.y)))*2.;float w=fwidth(k)*.75,x=abs(fract(k)-.5)*2.;c=mix(uC0,uC1,smoothstep(uP.x-w,uP.x+w,x));}                     // stripes
 else if(uKind==5){float v=0.;for(int i=0;i<3;i++){float s=1.+float(i)*1.4;vec3 k=p*s*1.5+float(i)*13.;vec3 b=floor(k);for(int j=0;j<8;j++){vec3 o=b+vec3(j&1,(j>>1)&1,j>>2);float h=hash(o);if(h<uP.x*.8){vec3 e=o+vec3(hash(o+3.),hash(o+7.),hash(o+11.))-k;float r=.08+.38*hash(o+17.)*hash(o+5.);v=max(v,cut(r-length(e)*(1.+.35*(vn(k*4.).r-.5)),0.));}}}a=v;c=uC1;}      // splatter
 else if(uKind==6){float v=fbm(p+2.2*vec3(fbm(p*.7+3.),fbm(p*.7+17.),fbm(p*.7+31.)));c=v<.5?mix(uC0,uC1,smoothstep(.2,.5,v)):mix(uC1,uC2,smoothstep(.5,.75,v));}                       // smoke / marble
 else if(uKind==7){vec3 w=n*n*n*n;w/=w.x+w.y+w.z;vec4 x=texture(uPic,p.yz*vec2(1.,-1.))*w.x+texture(uPic,p.xz*vec2(1.,-1.))*w.y+texture(uPic,p.xy*vec2(1.,-1.))*w.z;a=x.a;c=x.a>0.?x.rgb/x.a:vec3(0.);}            // any picture as a tile
 else if(uKind==8){float d=abs(sin(p.y*2.+4.*fbm(p*.8)+uP.y*p.z));d+=.35*(fbm(p*3.)-.5);c=mix(uC0,uC1,cut(d,.55+.3*uP.x));}                                                        // tiger
 put(c,a*mask(),fin);}`;

// ---- brush: the stroke mask holds how much each texel got
export const BRUSH_FS = LAYER + `
uniform sampler2DArray uStroke;uniform float uStrokeLayer;uniform vec4 uCol;uniform float uGrain,uGrainScale;uniform int uTip;uniform vec3 uSeed;
void main(){float s=texture(uStroke,vec3(sUv,uStrokeLayer)).r;
 if(uTip==3){float g=clamp((.5*vn(wP*85.+uSeed).r+.5*vn(wP*170.+uSeed.zxy).g-.22)/.56,0.,1.);s=mix(s,mix(smoothstep(0.,.9,s),smoothstep(g-.24,g+.24,s*1.48-.24),.55),uGrain);}          // spray can: a mist, and towards the rim the paint falls apart into fine dots
 else if(uTip==4){float g=.42*vn(wP*24.).r+.35*vn(wP*57.+3.).g+.23*vn(wP*140.+9.).b,k=mix(.20,.60,uGrain)+.22*(1.-s);s=step(.001,s)*smoothstep(k-.07,k+.09,g);}          // chalk: only the high places of a rough ground take it
 else if(uTip==0&&uGrain>0.){float g=fbm(wP*uGrainScale)*.6+.4*hash(floor(wP*uGrainScale*9.));s=smoothstep(uGrain*g,uGrain*g+.25+.5*(1.-uGrain),s);}
 float a=s*uCol.a*mask();if(a<=0.)discard;put(uCol.rgb,a,uFin);}`;
// pieces of a stroke: up to 8 capsules per item, four texels each: A.xyz ra (below 0: no more) | B.xyz rb | normal, hardness | kind (0 goes on, 1 the pen came down here, 2 paint that runs down), length of the stroke up to A
// uTip: 0 round, 1 flat brush, 2 splatter, 3 spray can, 4 chalk
export const CAPS_FS = NOISE + `
in vec3 wP;in vec3 wN;in vec2 sUv;flat in int vPart;flat in int vItem;uniform sampler2D uItems;uniform float uFacing,uDry,uSize;uniform int uTip;uniform vec3 uSeed;layout(location=0) out vec4 o;
vec4 at(int i){return texelFetch(uItems,ivec2(i&2047,i>>11),0);}
vec3 X,Y;
float wide(vec3 D,float d){return max(length(vec2(dot(D,X),dot(D,Y)))/max(d,1e-6),1e-6);}          // how much the distance d = |D| changes from one texel to the next
// thrown paint: whole round drops in four sizes, the nearer to the middle of the stroke the more. Every drop lies inside its own cell of space, so one look per size is enough; the cells are turned for every size: no grid shows
float drops(vec3 a,vec3 ab,float q,float ra,float rb,vec4 many){float v=0.;mat3 M=mat3(1.);const mat3 R1=mat3(.36,.48,-.8,-.8,.6,0.,.48,.64,.6);
 for(int k=0;k<4;k++){M=M*R1;float c=uSize*(k==0?.34:k==1?.19:k==2?.11:.06);vec3 z=M*wP/c+uSeed+float(k)*19.3,i=floor(z);float h=hash(i),R=.10+.36*h*h;vec3 m=i+R+(1.-2.*R)*vec3(hash(i+17.3),hash(i+31.1),hash(i+5.7)),C=transpose(M)*((m-uSeed-float(k)*19.3)*c),D=wP-C;float d=length(D),w=wide(D,d);if(d>R*c+w)continue;
  float t=clamp(dot(C-a,ab)/q,0.,1.),e=(distance(C,a+ab*t)+R*c)/max(mix(ra,rb,t),1e-6);if(hash(i+43.9)<many[k]*(1.-smoothstep(.45,1.02,e)))v=max(v,clamp((R*c-d)/w+.5,0.,1.));}
 return v;}
// flat brush: hairs, x across the brush (-1..1), y along the stroke in brush widths
float hairs(float x,float y){return .5*vn(vec3(x*7.+uSeed.x,y*.45,uSeed.y)).r+.32*vn(vec3(x*19.+uSeed.y,y*.9,uSeed.z)).g+.18*vn(vec3(x*47.,y*2.,uSeed.x)).b;}
void main(){float v=0.;vec3 n=normalize(wN);X=dFdx(wP);Y=dFdy(wP);
 for(int k=0;k<8;k++){int i=(vItem*8+k)*4;vec4 a=at(i);if(a.w<0.)break;vec4 b=at(i+1),c=at(i+2),e=at(i+3);
  vec3 ab=b.xyz-a.xyz,P=wP-a.xyz;float q=max(dot(ab,ab),1e-9),u=dot(P,ab)/q,h=clamp(u,0.,1.),r=mix(a.w,b.w,h),s;vec3 D=P-ab*h;
  if(e.x>1.5)D-=c.xyz*clamp(dot(D,c.xyz),-.12,.12);          // a run is thin: seen along the surface, so that a bulge between two of its points does not swallow it
  float d=length(D),w=wide(D,d);
  if(e.x<1.5&&uTip==1){vec3 T=ab/sqrt(q),S=normalize(cross(c.xyz,T));float L=sqrt(q),l=u*L,x=dot(P,S),g=x/max(r,1e-6),y=(e.y+clamp(l,-r,L))/uSize,z=vn(vec3(g*9.+uSeed.z,uSeed.x,.5)).g;          // straight ends, a little ragged; every piece but the first begins round, that fills the corners
   vec3 st=vec3(dot(S,X),dot(S,Y),0.),lt=vec3(dot(T,X),dot(T,Y),0.);float wx=max(length(st),1e-6),wl=max(length(lt),1e-6),m=clamp((r-abs(x))/wx+.5,0.,1.);
   m*=e.x>.5?clamp((l-uSize*(.04+.5*uDry*z))/wl+.5,0.,1.):l<0.?clamp((r-length(vec2(l,x)))/wx+.5,0.,1.):1.;m*=clamp((L-l-uSize*uDry*.45*z)/wl+.5,0.,1.);m*=clamp((r*.6-abs(dot(D,c.xyz)))/w+.5,0.,1.);          // and no deeper than the bodywork under it
   float t=mix(-.12,.60,uDry)+.20*g*g*g*g+.10*min(1.,y/14.);s=m*smoothstep(t-.045,t+.045,hairs(g,y));}
  else if(e.x<1.5&&uTip==2){vec3 L=D/max(d,1e-6);float R=r*max(.16,.30+.75*(vn(L*1.35+uSeed).r-.42)+.45*(vn(L*3.7+uSeed.yzx).g-.5)+.9*(fbm(mat3(.36,.48,-.8,-.8,.6,0.,.48,.64,.6)*wP*(1.9/uSize)+uSeed)-.47));s=max(clamp((min(R,r)-d)/w+.5,0.,1.),drops(a.xyz,ab,q,a.w,b.w,vec4(1.,1.,.95,.8)));}          // a puddle with arms, and drops around it
  else if(e.x<1.5&&uTip==3){s=clamp((r-d)/max(r*(1.-c.w),w),0.,1.);s=max(s*sqrt(s),drops(a.xyz,ab,q,a.w,b.w,vec4(0.,0.,.05,.30)*uDry));}
  else s=min(1.-smoothstep(r*c.w,r+w,d),clamp((r-d)/w+.5,0.,1.));
  v=max(v,s*smoothstep(uFacing,uFacing+.2,dot(n,c.xyz)));}
 if(v<=0.)discard;o=vec4(v);}`;
// sharp edges of the car: capsule with linear fall-off, strength in b.w
export const EDGE_FS = `
in vec3 wP;in vec3 wN;in vec2 sUv;flat in int vPart;flat in int vItem;uniform sampler2D uItems;layout(location=0) out vec4 o;
void main(){int i=vItem*2;vec4 a=texelFetch(uItems,ivec2(i&2047,i>>11),0);i++;vec4 b=texelFetch(uItems,ivec2(i&2047,i>>11),0);
 vec3 ab=b.xyz-a.xyz;float h=clamp(dot(wP-a.xyz,ab)/max(dot(ab,ab),1e-9),0.,1.);float d=1.-distance(wP,a.xyz+ab*h)/a.w;if(d<=0.)discard;o=vec4(d*b.w);}`;

// ---- light from everywhere: one direction at a time into the sheet
export const AO_FS = `
in vec3 wP;in vec3 wN;in vec2 sUv;flat in int vPart;uniform mat4 uProj;uniform vec3 uDir;uniform float uDepthK,uW;uniform sampler2D uDepth;layout(location=0) out vec4 o;
const float DM=.06;
void main(){float c=dot(normalize(wN),uDir);if(c<=0.)discard;vec3 q=(uProj*vec4(wP,1.)).xyz;vec2 t=(q.xy+DM)/(1.+2.*DM);float z=(texture(uDepth,t).r*2.-1.)*uDepthK;float v=q.z-z<.05+.05*(1.-c)?1.:0.;o=vec4(v*c*uW,c*uW,0.,0.);}`;

// ---- ageing. uAge: r = nearness of a sharp edge, g = open sky (AO). Everything is worked out in the volume of the car
// one kind of damage on top of the ones before: colour and finish have their own strength (sun makes paint dull long before it makes it pale)
const LAY = `
vec4 C=vec4(0.),K=vec4(0.);float Ka=0.;void lay(vec3 c,float a,vec4 f,float fa){C=vec4(c*a,a)+C*(1.-a);K=f*fa+K*(1.-fa);Ka=fa+Ka*(1.-fa);}
void laid(){
#ifdef FINISH
 if(Ka<=0.)discard;put(vec3(0.),Ka*mask(),K/Ka);
#else
 if(C.a<=0.)discard;put(C.rgb/C.a,C.a*mask(),vec4(0.));
#endif
}`;
export const WEAR_FS = LAYER + LAY + `
uniform sampler2DArray uAge;uniform sampler2D uScr;uniform float uEdges,uScratches,uChips,uRust,uFaded,uBurnt,uScale,uFloor,uHigh,uEdgeW;uniform vec3 uUnder,uRustC,uSeed;uniform int uWhere;
vec4 tri(vec3 p,vec3 n){vec3 w=abs(n);w=pow(w,vec3(6.));w/=w.x+w.y+w.z;return texture(uScr,p.yz)*w.x+texture(uScr,p.xz)*w.y+texture(uScr,p.xy)*w.z;}
void main(){vec3 n=normalize(wN),P=wP+uSeed;vec4 g=texture(uAge,vec3(sUv,uSlice));vec4 s=tri(P/(4.5*uScale),n);float big=fbm(P*.9),mid=fbm(P*3.9+3.),fine=fbm(P*21.);
 float d=(1.-g.r)*uEdgeW,low=1.-smoothstep(uFloor,uFloor+1.8,wP.z);                                  // way to the next sharp edge, in car units
 float we=1.-smoothstep(.07,.10+.30*big,d),wl=1.-smoothstep(.25,.75,(wP.z-uFloor)/uHigh+.9*(big-.5)+.35*(mid-.5)),wh=uWhere==1?we:uWhere==2?wl:uWhere==3?max(we,wl):1.;          // where: 0 everywhere, 1 edges, 2 low down, 3 both of these
 float E=uEdges*(uWhere==1||uWhere==3?1.:wh),S=uScratches*wh,H=uChips*wh,R=uRust*wh;
 // ---- sun: pale and chalky, most on what looks up
 float fa=uFaded*wh*(.30+.70*smoothstep(-.1,.8,n.z))*clamp(.30+1.5*(big-.18),0.,1.)*(.55+.45*g.g);if(fa>0.)lay(vec3(.80,.77,.71)*(.9+.2*fine),.60*fa,vec4(.84,0.,0.,.502),min(1.,1.5*fa));
 // ---- fire: soot in tongues going up, a brown rim where the paint has blistered
 if(uBurnt*wh>.001){float ht=.62*fbm(vec3(P.xy*.55,P.z*.30)+31.)+.38*fbm(vec3(P.xy*2.3,P.z*1.1)+57.)+.05*(fine-.5),t=.70-.27*uBurnt*wh,so=smoothstep(t,t+.05,ht),rim=smoothstep(t-.075,t-.01,ht);
  lay(vec3(.20,.105,.05)*(.6+.9*mid),rim*(.45+.5*smoothstep(.35,.6,fine)),vec4(.90,0.,0.,.502),rim);lay(mix(vec3(.030,.026,.024),vec3(.17,.155,.145),smoothstep(.50,.72,.5*fine+.5*mid)*(1.-smoothstep(t+.03,t+.16,ht)*.7)),so*.96,vec4(.95,0.,0.,.502),so);}
 // ---- paint gone, metal and rust
 float w=E*E*.30*smoothstep(.62-.42*E,.80-.30*E,.55*big+.45*mid)*(.15+1.5*fine)+E*.022*smoothstep(.35,.55,mid)*(.3+1.2*fine);
 float e=smoothstep(w,w*.72,d)*step(.004,w);
 float sc=max(s.r*smoothstep(.70-.55*S,.88-.50*S,big+.30*g.r),s.g*smoothstep(.86-.5*S,1.-.45*S,mid+.35*g.r));sc=smoothstep(.25,.75,sc)*step(.001,S);
 float ch=smoothstep(1.02-.58*H,1.06-.56*H,s.b*(.60+.60*big)+.30*low+.15*g.r)*step(.001,H);
 float bare=clamp(max(e,max(sc*.85,ch)),0.,1.);
 float rn=.52*big+.30*mid+.18*fine+.16*low+.12*(1.-g.g)+.10*g.r,t=1.06-.62*R;float ru=smoothstep(t,t+.05,rn)*step(.001,R);                 // patches of rust
 float edgeRust=R*smoothstep(w*2.2+.02,w*.9,d)*smoothstep(.40,.62,mid*.6+big*.4+.2*R)*step(.004,w);float r=clamp(max(ru,max(edgeRust,ch*R*1.2*smoothstep(.4,.6,big))),0.,1.);
 float k=fbm(P*7.+4.)*.6+fine*.4;vec3 rc=mix(uRustC*.42,uRustC*1.35,smoothstep(.28,.72,k));rc=mix(rc,vec3(.62,.36,.17),.35*smoothstep(.60,.75,fine)*(1.-smoothstep(t,t+.12,rn)));   // dark core, lighter rim
 float a=max(bare,r);lay(mix(uUnder*(.72+.5*fine),rc,smoothstep(.2,.6,r)),a,mix(vec4(.40,1.,0.,.502),vec4(.96,0.,0.,.502),smoothstep(.15,.45,r)),a);
laid();}`;
// bullet holes, each a disc lying on the body (Engine.shots). Dark hole, bright torn metal lit from above, chipped paint around it, a shallow dent
export const HOLE_FS = LAYER + LAY + `
flat in int vItem;uniform sampler2D uItems;uniform vec3 uUnder,uRustC;uniform float uRust;
void main(){int i=vItem*2;vec4 a=texelFetch(uItems,ivec2(i&2047,i>>11),0);i++;vec4 b=texelFetch(uItems,ivec2(i&2047,i>>11),0);vec3 n=b.xyz,v=wP-a.xyz;float z=dot(v,n);vec3 t=v-n*z;float l=length(t)/a.w;if(l>2.4||abs(z)>a.w*1.3)discard;
 vec3 up=abs(n.z)<.8?vec3(0.,0.,1.)-n*n.z:vec3(0.,-1.,0.)+n*n.y;float h=dot(t,normalize(up))/max(length(t),1e-4),mid=fbm(wP*4.+b.w*31.),fine=fbm(wP*21.),x=l*(1.+.55*(fbm(wP*30./(a.w*8.)+b.w*17.)-.5)+.25*(mid-.5)),aa=max(fwidth(l),.02);
 lay(h>0.?vec3(.02):vec3(.75),(1.-smoothstep(1.,2.3,l))*abs(h)*(h>0.?.34:.13),vec4(0.),0.);
 float pa=1.-smoothstep(1.-aa,1.+aa,x);lay(mix(uUnder*1.12,uRustC*.8,smoothstep(.3,.9,uRust+.5*b.w-.25))*(.8+.4*fine),pa,vec4(.62,0.,0.,.502),pa);
 float me=1.-smoothstep(.70-aa,.70+aa,x);lay(vec3(.74,.745,.76)*(.62-.42*h)*(.8+.4*fine),me,vec4(.30,1.,0.,.502),me);
 float ho=1.-smoothstep(.40-aa,.40+aa,l*(1.+.25*(mid-.5)));lay(vec3(.012),ho,vec4(1.,0.,0.,.502),ho);laid();}`;

export const DIRT_FS = LAYER + `
uniform sampler2DArray uAge;uniform sampler2D uScr;uniform float uAmount,uHeight,uDust,uStreak,uFloor;uniform vec3 uCol,uCol2,uSeed;
void main(){vec3 n=normalize(wN),P=wP+uSeed;vec4 g=texture(uAge,vec3(sUv,uSlice));float big=fbm(P*.9+5.),mid=fbm(P*3.7),fine=fbm(P*15.);float up=clamp(n.z,0.,1.);
 float z=(wP.z-uFloor)/max(uHeight,.05);float splash=1.-smoothstep(0.,1.,z+.9*(mid-.5)+.55*(big-.5));float spl=smoothstep(.52,.6,splash*.75+.35*fine);
 float hole=smoothstep(.25,.95,1.-g.g);float dust=uDust*(.25+.75*up)*(.55+.9*(big-.3))*(.7+.5*fine);
 float st=uStreak*smoothstep(.5,.85,vn(vec3(P.x*7.,P.y*7.,P.z*.55)).r*.75+.35*vn(vec3(P.x*19.,P.y*19.,P.z*.8)).g)*(1.-up)*.8;
 float m=clamp(uAmount*(splash*.75+spl*.6)+uAmount*hole*1.1*(.6+.6*mid),0.,1.);float a=clamp(m+(1.-m)*max(dust,st*(.5+.5*hole+.3*big)),0.,.97);
 vec3 c=mix(uCol2,uCol,clamp(m*1.2,0.,1.))*(.72+.5*fine);put(c,a*mask(),vec4(.96,0.,0.,.502));}`;

// ---- the car's own details (lamps, glass, bare metal, rust): D' = P'(1-W') + D W'   (two draws: multiply by W', then add P'(1-W'))
export const ORIG_FS = LAYER + SEEN + `
uniform sampler2D uA,uB,uC;uniform sampler2DArray uAge,uFixed,uKept;uniform float uRustO,uShade,uWhite,uTrim;uniform int uStep,uKeep;uniform vec3 uFactory;
void main(){vec4 A=texture(uA,sUv),B=texture(uB,sUv),C=texture(uC,sUv);float M=C.r,sh=mix(1.,min(C.g/uWhite,1.),uShade);
 vec3 W=min(clamp(A.rgb-B.rgb,0.,1.)/uWhite,vec3(1.));vec3 cl=mix(W,vec3(min(C.g/uWhite,1.)),M*(1.-uRustO));                       // specks closed
 vec3 w=mix(min(cl/max(min(C.g/uWhite,1.),.3),vec3(1.)),cl,mix(1.,uShade,M)),p=seen(B.rgb)*(1.-M*(1.-uRustO));float m=mask();
 // bare metal, carbon, wood and chrome can take the paint too (uTrim); their own grain stays to be seen in it. Never glass and lamps (uFixed), hardly what sees no open sky: seats, wheel houses, underside
 if(uTrim>0.){vec3 L=vec3(.299,.587,.114);float sky=texture(uAge,vec3(sUv,uSlice)).g,l=dot(B.rgb,L),a=l;for(int i=0;i<8;i++){float q=float(i)*.785398;a+=dot(texture(uB,sUv+vec2(cos(q),sin(q))*(i%2==0?.012:.006)).rgb,L);}a/=9.;
  float t=uTrim*(1.-texture(uFixed,vec3(sUv,uSlice)).r)*smoothstep(.10,.30,sky)*(1.-M),gr=clamp(.35+.55*(l+.01)/(a+.01),.30,1.)*mix(1.,.45+.55*smoothstep(.1,.8,sky),uShade);w=mix(w,vec3(gr),t);p*=1.-t;}
 // what never takes paint (map 2): the picture as it left the disc, in the factory's colour, whatever the base is
 if(uKeep==1){float k=texture(uKept,vec3(sUv,uSlice)).r;p=mix(p,seen(B.rgb+(uFactory-B.rgb)*clamp(A.rgb-B.rgb,0.,1.)),k);w=mix(w,vec3(0.),k);}
#ifdef FINISH
 float k=clamp(1.-dot(w,vec3(.3333))/max(sh,.35),0.,1.)*m;oF=vec4(k,0.,0.,k);oG=vec4(.502*k,A.a*k,k,k);          // rough 1 = "the game's own maths" (render.md 5.1); g = factory gloss, b = how much of it
#else
 if(uStep==0)oC=vec4(mix(vec3(1.),w,m),1.);else oC=vec4(p*(1.-w)*m,0.);
#endif
}`;
