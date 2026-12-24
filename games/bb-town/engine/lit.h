// One-pass deferred lighting written for the VC4 QPU cost model.
//
// Hardware counters on the Pi 3 show fragment time is about three quarters
// instruction execution and one quarter texture latency, and a fragment
// shader above roughly 500 instructions falls out of the QPU instruction
// cache. Every scalar operation is one instruction, so this pass
//  * reads the surface once and filters the sun depth here, instead of
//    decoding the same pixel in a separate shadow pass,
//  * rebuilds position as eye + ray * depth with interpolated rays,
//  * takes the frame-constant sky, sun and fog colours as uniforms,
//  * lets the texture unit blend the four probes of each GI slice.
// Contact shadows multiply into the packed HDR target afterwards.
struct LitPass {
  GLuint program = 0;
  GLint uEye, uSun, uSunColor, uSkyColor, uFillBase, uFillSlope, uHaze, uFog, uShadowEye, uShadowNormal,
      uInvVP, uLightVP, uGrid;
  void init() {
    linkName = "lit";
    const string vertex = R"(
precision highp float;
attribute vec2 a0;
uniform mat4 invVP,lightVP;
uniform vec4 eye;
varying vec2 uv;
varying vec3 ray,sray;
void main(){
 gl_Position=vec4(a0,0.,1.);
 uv=vec2(.5+.5*a0.x,.5-.5*a0.y);
 // All points on the near plane share one clip w, so this is affine in a0.
 vec4 h=invVP*vec4(a0.x,-a0.y,0.,1.);
 ray=(h.xyz/h.w-eye.xyz)*10.;
 sray=(lightVP*vec4(ray,0.)).xyz*vec3(256.,-256.,1.);
}
)";
    // Samplers are highp so that depth is read in full: a phone's GPU gives
    // a sampler the low precision the language defaults to, and the surface
    // then comes back in bands.
    const string fragment = R"(
precision highp float;
precision highp sampler2D;
uniform sampler2D codes,normals,material,depthTex,volume;
uniform highp sampler2D sunDepth;
uniform vec4 eye,sun;
uniform vec3 sunColor,skyColor,fillBase,fillSlope,haze,shadowEye;
uniform mat3 shadowNormal;
uniform float fogAmount;
uniform vec3 gridOffset;
varying vec2 uv;
varying vec3 ray,sray;
float lit(float zr,float s,float t){return step(zr,texture2D(sunDepth,vec2(s,t)).r);}
void main(){
 vec4 code=texture2D(codes,uv);
 float d=texture2D(depthTex,uv).r;
 float band=min(4.,float(int(code.a*(255./32.)+(2.5/32.))));
 vec4 ng=texture2D(normals,vec2(code.r*(255./256.)+(.5/256.),
                                 code.g*(255./1312.)+band*(256./1312.)+(.5/1312.)));
 vec4 mat=texture2D(material,code.ba*vec2(255./256.,255./288.)+vec2(.5/256.,.5/288.));
 // PerspectiveZO(.648, aspect, .1, 105): view depth from the stored value.
 float z=.1/(1.-d*(1.-.1/105.));
 vec3 p=eye.xyz+ray*z;
 vec3 raw=ng.xyz*2.5-1.25;
 float l2=dot(raw,raw),il=inversesqrt(l2),lens=l2*il;
 vec3 n=raw*il;

 // Nine-tap quadratic B-spline sun visibility, in shadow texels.
 vec3 s=shadowEye+sray*z+shadowNormal*n;
 float zr=s.z-.00032;
 vec2 cell=vec2(ivec2(s.xy)),f=s.xy-cell;
 vec2 b0=cell*(1./512.)-(.5/512.),b1=b0+(1./512.),b2=b0+(2./512.);
 vec2 g=1.-f,lo=.5*g*g,hi=.5*f*f,mid=1.-lo-hi;
 float shade=(lit(zr,b0.x,b0.y)*lo.x+lit(zr,b1.x,b0.y)*mid.x+lit(zr,b2.x,b0.y)*hi.x)*lo.y
            +(lit(zr,b0.x,b1.y)*lo.x+lit(zr,b1.x,b1.y)*mid.x+lit(zr,b2.x,b1.y)*hi.x)*mid.y
            +(lit(zr,b0.x,b2.y)*lo.x+lit(zr,b1.x,b2.y)*mid.x+lit(zr,b2.x,b2.y)*hi.x)*hi.y;
 vec2 edge=abs(s.xy-256.);
 float fade=clamp(max(edge.x,edge.y)*(1./25.6)-9.,0.,1.);
 shade+=(1.-shade)*fade*fade*(3.-2.*fade);

 // Bounce light. The sampler blends four probes in each of two slices.
 vec3 q=p+n*.74+gridOffset;
 float cy=clamp(q.y,0.,15.),fy=float(int(cy)),cz=clamp(q.z,0.,63.);
 vec2 st=vec2(q.x*(1./64.)+(.5/64.),(cz+fy*64.)*(1./1024.)+(.5/1024.));
 vec3 ga=texture2D(volume,st).rgb,gb=texture2D(volume,vec2(st.x,st.y+(1./16.))).rgb;
 vec3 bounce=ga+(gb-ga)*(cy-fy);
 bounce*=bounce;

 vec3 albedo=mat.rgb*mat.rgb*2.;
 float rl2=dot(ray,ray),ir=inversesqrt(rl2),dist=z*rl2*ir;
 vec3 V=ray*-ir,L=sun.xyz,hv=V+L;
 float nl=dot(n,L),nh=dot(n,hv)*inversesqrt(dot(hv,hv));
 // (nl+soft)/(1+soft) for soft .12 on solids and .36 on foliage.
 float a=.892857-.157563*clamp(lens*4.-4.,0.,1.);
 float diffuse=max(0.,nl*a+1.-a);
 vec3 direct=sunColor*shade;
 float gloss=ng.a,fres=1.-clamp(dot(n,V),0.,1.);
 fres=fres*fres*fres;
 vec3 amb=bounce*(2.72+1.44*n.y)+fillBase+fillSlope*n.y;
 vec3 col=albedo*(amb+direct*diffuse);
 col+=direct*(gloss*pow(max(0.,nh),42.)+.14*fres*max(0.,nl+.32));
 col+=gloss*fres*skyColor;
 float em=mat.a*(255./32.)-1.;
 col+=albedo*max(0.,em);
 col=mix(col,albedo,max(0.,-em));
 col=mix(col,haze,(1.-exp(-pow(max(0.,dist-12.)*.026,1.7)))*fogAmount);
 float mask=float(d<1.);
 gl_FragColor=vec4(sqrt(max(col,vec3(0.))*.125)*mask,mask);
}
)";
    program = link(vertex, fragment);
    glUseProgram(program);
    auto at = [&](const char *name) { return glGetUniformLocation(program, name); };
    uGrid = at("gridOffset");
    uEye = at("eye"), uSun = at("sun"), uSunColor = at("sunColor"), uSkyColor = at("skyColor");
    uFillBase = at("fillBase"), uFillSlope = at("fillSlope"), uHaze = at("haze"), uFog = at("fogAmount");
    uShadowEye = at("shadowEye"), uShadowNormal = at("shadowNormal");
    uInvVP = at("invVP"), uLightVP = at("lightVP");
    const char *units[] = {"sunDepth", "volume", "material", "normals", "depthTex", "", "codes"};
    for (int i = 0; i < 7; i++)
      if (units[i][0]) glUniform1i(at(units[i]), i);
  }
  static V mix3(V a, V b, float t) { return a + (b - a) * t; }
  // The uniform block: vp at 0, lightVP 16, invVP 32, eye 48, sun 52,
  // env 56 (day colour, lamp power, indoors, lamp count).
  void draw() {
    const float day = u[56], height = u[55], indoors = u[58];
    V lum = mix3({.135f, .242f, .53f}, mix3({2.15f, 1.02f, .48f}, {1.65f, 1.41f, 1.08f}, day), height);
    V sky = mix3({.045f, .08f, .218f}, mix3({.59f, .42f, .51f}, {.52f, .74f, 1.f}, day), height);
    V ground = V{.29f, .21f, .13f} * (.22f + .78f * height);
    V sunColor = lum * (1 - indoors * .8f), skyColor = sky * .85f;
    V fillBase = sky * .13f + ground, fillSlope = sky * .08f - ground;
    V haze = mix3({.037f, .078f, .231f}, mix3({1.26f, .73f, .58f}, {.80f, 1.045f, 1.18f}, day), height);
    const float *m = u + 16, *e = u + 48;
    auto row = [&](int r, float x, float y, float z, float w) {
      return m[r] * x + m[4 + r] * y + m[8 + r] * z + m[12 + r] * w;
    };
    float shadowEye[3] = {256 + 256 * row(0, e[0], e[1], e[2], 1), 256 - 256 * row(1, e[0], e[1], e[2], 1),
                          row(2, e[0], e[1], e[2], 1)};
    // Column-major: column j is the offset for a unit normal along axis j.
    float normal[9];
    for (int j = 0; j < 3; j++) {
      normal[3 * j] = m[4 * j] * 256 * .035f;
      normal[3 * j + 1] = m[4 * j + 1] * -256 * .035f;
      normal[3 * j + 2] = m[4 * j + 2] * .035f;
    }
    glUseProgram(program);
    glUniformMatrix4fv(uLightVP, 1, GL_FALSE, u + 16);
    glUniformMatrix4fv(uInvVP, 1, GL_FALSE, u + 32);
    glUniform4fv(uEye, 1, u + 48);
    glUniform4fv(uSun, 1, u + 52);
    glUniform3fv(uSunColor, 1, &sunColor.x);
    glUniform3fv(uSkyColor, 1, &skyColor.x);
    glUniform3fv(uFillBase, 1, &fillBase.x);
    glUniform3fv(uFillSlope, 1, &fillSlope.x);
    glUniform3fv(uHaze, 1, &haze.x);
    glUniform3f(uGrid,31.5f-drawGrid.visible.x,-.5f,31.5f-drawGrid.visible.z);
    float fog = 1 - indoors;
    if (!indoors) {
      // Keep the snow line legible through the haze from the bridge.
      float river=clamp((12.f-fabsf(u[380]))*.2f,0.f,1.f)*clamp((-u[382]-5)*.2f,0.f,1.f);
      float tower=clamp((-u[380]-31)*.2f,0.f,1.f);
      fog*=1-.18f*max(river,tower);
    }
    glUniform1f(uFog, fog);
    glUniform3fv(uShadowEye, 1, shadowEye);
    glUniformMatrix3fv(uShadowNormal, 1, GL_FALSE, normal);
    auto bind = [](int unit, GLuint texture) {
      glActiveTexture(GL_TEXTURE0 + unit);
      glBindTexture(GL_TEXTURE_2D, texture);
    };
    bind(0, sunDepth.texture);
    bind(1, rad.texture);
    bind(2, book.colors.texture);
    bind(3, book.directions.texture);
    bind(4, depth.texture);
    bind(6, book.raw.texture);
    full();
  }
};
static LitPass lit;
static const Kept keptLit{lit};
