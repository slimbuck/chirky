const string screen = R"(
attribute vec2 a0;
void main(){gl_Position=vec4(a0,0.,1.);}
)";
// A full-screen pass that puts kept depth back (scenery-shadow.h, rigid.h).
// "body" is written as for the Pi, where writing depth is an extension of the
// shading language. WebGL 2 has it only in the newer language, so there the
// same body is spelt that way: these are the only passes that are.
static GLuint linkDepthWriter(string body) {
#ifdef __EMSCRIPTEN__
  auto spell = [&](const char *from, const char *to) {
    for (size_t at = 0; (at = body.find(from, at)) != string::npos; at += strlen(to)) body.replace(at, strlen(from), to);
  };
  spell("texture2D", "texture");
  spell("gl_FragDepthEXT", "gl_FragDepth");
  spell("gl_FragColor", "colour");
  return link("#version 300 es\nin vec2 a0;\nvoid main(){gl_Position=vec4(a0,0.,1.);}\n",
              "#version 300 es\nprecision highp float;\nout vec4 colour;\n" + body);
#else
  CHECK(strstr((const char *)glGetString(GL_EXTENSIONS), "GL_EXT_frag_depth"), 0);
  return link(screen, "#extension GL_EXT_frag_depth : require\nprecision highp float;\n" + body);
#endif
}
const string common = R"(
precision highp float;
precision highp sampler2D;
uniform mat4 vp,lightVP,invVP;
uniform vec4 eye,sun,env,viewport;
vec3 lum(){return mix(vec3(.135,.242,.53),mix(vec3(2.15,1.02,.48),vec3(1.65,1.41,1.08),env.x),sun.w);}
vec3 sky(){return mix(vec3(.045,.08,.218),mix(vec3(.59,.42,.51),vec3(.52,.74,1.),env.x),sun.w);}
vec3 shadowUV(vec3 p){vec3 q=(lightVP*vec4(p,1.)).xyz;return vec3(.5+q.x*.5,.5-q.y*.5,q.z);}
float hash(vec2 p){return fract(52.982*fract(dot(p,vec2(.06711056,.00583715))));}
vec3 sq(vec3 x){return x*x;}
vec3 packHDR(vec3 c){return sqrt(max(c,vec3(0.))*.125);}
vec3 unpackHDR(vec3 c){return sq(c)*8.;}
)";
const string meshVS = common + R"(
attribute vec4 a0,a1,a2,a3;
varying vec3 pos,normal;
varying vec4 color,opt;
void main(){
 vec3 p=a0.xyz;
 #ifdef WIND
 float phase=eye.w*1.67+p.x*.6+p.z*.4;
 p.x+=a0.w*(sin(phase)+.38*cos(phase*2.3))*a1.w;
 p.z+=a0.w*.5*cos(phase*.7);
 #endif
 #ifdef SHADOW
 vec4 q=lightVP*vec4(p,1.);
 gl_Position=vec4(q.x,-q.y,2.*q.z-q.w,q.w);
 #else
 vec4 q=vp*vec4(p,1.);
 pos=p;normal=a1.xyz;
 #ifdef BODY
 color=vec4(a2.xy,0.,0.);opt=vec4(a0.w,0.,a1.w,0.);
 #elif defined(ROAD)
 color=vec4(0.,a0.w,0.,0.);opt=vec4(0.);
 #elif defined(LEAN)
 color=vec4(a0.w,a1.w,0.,0.);opt=vec4(0.);
 #else
 color=a2;opt=a3;
 #endif
 gl_Position=vec4(q.x,q.y,2.*q.z-q.w,q.w);
 #endif
}
)";
// The camera writes one packed sample per pixel: an octahedral normal in
// R,G and a palette address in B,A (see book.h).
const string mainFS = common + R"(
varying vec3 pos,normal;
varying vec4 color,opt;
#if FAMILY == 5
uniform sampler2D paint;
#endif
#ifdef NOISE_TABLE
// Sample the original integer hash field with cubic-smoothed fractions.
// Texel 672 is world cell zero, with the same mapping for all three scales.
uniform sampler2D lattice;
float noise2(vec2 p){
 vec2 f=fract(p),u=f*f*(3.-2.*f);
 return texture2D(lattice,(floor(p)+u+672.5)/1344.).r;
}
#else
float noise2(vec2 p){
 vec2 f=fract(p),u=f*f*(3.-2.*f),i=floor(p);
 return mix(mix(hash(i),hash(i+vec2(1,0)),u.x),mix(hash(i+vec2(0,1)),hash(i+vec2(1,1)),u.x),u.y);
}
#endif
void main(){
 vec3 p=pos,n=normalize(normal);
 vec2 idx=color.rg;
 #if FAMILY == 5
 float cover=texture2D(paint,opt.xy).r;
 idx.x+=floor(31.*cover+.5)/255.;
 #elif FAMILY == 3
 vec3 albedo=color.xyz;
 float dist=distance(eye.xyz,p);
 float x=opt.x,y=opt.y,h=opt.w,span=opt.z;
 float radius=sqrt(max(0.,1.-x*x));
 float band=h*(radius-abs(y)),aa=clamp(dist*.00094,.002,.014);
 vec3 inner=mix(vec3(.048,.012,.029),vec3(.185,.024,.043),clamp(.42-.62*y,0.,1.));
 float ledge=radius-y,side=abs(x)*span,tip=clamp((side-.033)/.015,0.,1.);
 float single=(1.-tip*tip)*min(.054,h*.68)*color.a;
 float top=max(single,min(.067,h*color.r)*(.93-.24*x*x));
 float upperMask=smoothstep(-aa,aa,top-h*ledge-.009),lowerMask=smoothstep(-aa,aa,h*color.b-h*(radius+y)-.008);
 float fold=exp(-x*x*94.);
 float fy=h*(-1.+color.g)-(.082+max(0.,span-.14)*.69)*x*x-.005*fold;
 float pink=smoothstep(-aa,aa,fy-y*h);
 float gleam=exp(-53.*(x+.24)*(x+.24)-2900.*pow(abs(y*h-fy+.015),2.));
 vec3 tongue=mix(vec3(.62,.038,.073),vec3(.98,.218,.246),smoothstep(-1.1,-.05,y))+
       gleam*vec3(.12,.08,.07)-.041*fold*exp(-1400.*pow(abs(y*h-fy),2.));
 vec3 teeth=vec3(.97,.888,.714)*(.85-.18*x*x+.15*smoothstep(.08,.42,ledge));
 vec3 fill=mix(mix(inner,teeth*.82,lowerMask),teeth,upperMask);
 fill=mix(fill,tongue,pink*smoothstep(.015,.029,h));
 vec3 ink=mix(vec3(.044,.011,.021),vec3(.092,.023,.039),smoothstep(.0,1.,-y));
 albedo=mix(ink,fill,smoothstep(.011-aa,.011+aa,min(band,(1.-abs(x))*span)));
 // The mouth has its own 6:5:4 palette.
 vec3 levels=floor(clamp(sqrt(max(albedo,vec3(0.))*.5)*255./vec3(181.,176.,157.),0.,1.)*vec3(63.,31.,15.)+.5);
 idx=vec2(levels.x+mod(levels.y,4.)*64.,128.+floor(levels.y/4.)+levels.z*8.)/255.;
 #elif FAMILY == 2
 float time=eye.w;
 vec2 uv=p.xz*vec2(3.,.85)+vec2(time*.2,-time*.52);
 float a=noise2(uv),b=noise2(uv*1.6+vec2(12.,-time*.36));
 n=normalize(n+vec3(a-.5,0.,b-.5)*.54);
 idx.x=(a+b)*.5;
 #elif FAMILY == 1
 float a=noise2(p.xz*.83)*.45+noise2(p.xz*4.1)*.18+noise2(p.xz*14.)*.11;
 idx.x=a;
 #elif FAMILY == 0 && !defined(LEAN)
 // Eyelids: a ramp from the lash line to the lid colour.
 float kind=floor(opt.x+.5);
 if(kind==8.||kind==9.){
   float w=kind==8.?.135:.058;
   idx.x=smoothstep(w-.022,w+.022,opt.z);
 }
 #endif
 #if FAMILY != 2
 n=normal;
 #endif
 #ifdef ROAD
 gl_FragColor=vec4(normal.xy,idx);
 #elif FAMILY == 1
 // Terrain is axis-aligned. Use exact codes for the six box faces.
 vec2 flatOct=n.z<0.?vec2(1.):n.xy;
 gl_FragColor=vec4((flatOct*127.+128.)/255.,idx);
 #else
 // On the negative hemisphere 1-|y| = |x|+|z| in L1 units.
 // Fold before dividing so both components share one reciprocal.
 float octFold=max(-n.z,0.);
 vec2 oct=(n.xy+mix(vec2(-octFold),vec2(octFold),step(vec2(0.),n.xy)))/dot(abs(n),vec3(1.));
 gl_FragColor=vec4((oct.xy*127.+128.)/255.,idx);
 #endif
}
)";
