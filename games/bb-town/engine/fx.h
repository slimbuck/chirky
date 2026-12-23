// Ambient occlusion, light shafts, bloom and the final grade.
//
// The WebGPU game runs these as ten render jobs: AO, highlights, six
// separable glow passes and a post pass that blurs AO with nine
// full-resolution taps. On the VC4 each job needs a free binner slot in the
// kernel before the next frame's geometry can be binned, and every
// instruction of a full-screen pass costs about 5 us per frame. This tail
// keeps the same image but:
//
//  * shares jobs between passes that do not depend on each other, placing
//    them in separate regions of one target (five jobs before post);
//  * blurs AO and adds the near glow at half resolution, so the post pass
//    reads three textures instead of twelve;
//  * drops the same-size "shrink" before the near glow and the half-size
//    vertical blur before the wide glow. The Gaussian weights are rebuilt so
//    that each glow keeps its original variance on both axes;
//  * reads the AO rotation from a table instead of evaluating a hash, sine
//    and cosine per pixel, and replaces the per-tap reciprocal square root
//    and division by direct SFU log/exp.
//
// Region layout (texels, origin bottom-left as in gl_FragCoord), for a
// picture W x H with hw, hh half of each and qw, qh half of those rounded up.
// In brackets, the numbers at 298 x 222:
//   a hw x H         AO+shafts rows 0..hh-1, highlights rows hh..H-1 [149 x 222]
//   b hw x hh        highlights blurred along x [149 x 111]
//   c hw x hh+qh+6   near glow rows 0..hh-1; quarter-size shrink of b at
//                    (0,hh), qw+6 x qh+6 including a 6 texel clamp border for
//                    the next blur [149 x 173, 81 x 62]
//   d hw+qw+6 x hh   composite at (0,0), hw+1 x hh with one clamp column;
//                    wide glow blurred along x at (hw+1,0), qw x qh+6
//                    [230 x 111, 150 x 111, 75 x 62]
//   e qw x qh        wide glow [75 x 56]
const string airVaryings = R"(
varying vec3 origin, rayStep, fogColour;
varying float facing;
)";
struct FxPass {
  Target a, b, c, d, e;
  int hw = 0, hh = 0, qw = 0, qh = 0;
  GLuint noise = 0, corners = 0, occlude[2] = {}, bright = 0, blur = 0, shrink = 0, compose = 0, post = 0;
  struct Kernel {
    float centre, offset[3], weight[3];
  } nearK, wideX, wideY;

  // Truncated 13-tap Gaussian with the requested discrete variance, folded
  // into a centre tap and three bilinear pairs.
  static Kernel gaussian(double variance) {
    double g[13], lo = 1, hi = 40;
    auto build = [&](double s2) {
      double sum = 0, var = 0;
      for (int i = -6; i <= 6; i++) sum += g[i + 6] = exp(-i * i / (2 * s2));
      for (int i = -6; i <= 6; i++) var += i * i * (g[i + 6] /= sum);
      return var;
    };
    for (int i = 0; i < 60; i++) {
      double mid = (lo + hi) / 2;
      (build(mid) < variance ? lo : hi) = mid;
    }
    build(lo);
    Kernel k;
    k.centre = g[6];
    for (int j = 0; j < 3; j++) {
      int n = 2 * j + 1;
      double w = g[6 + n] + g[7 + n];
      k.weight[j] = w;
      k.offset[j] = (n * g[6 + n] + (n + 1) * g[7 + n]) / w;
    }
    return k;
  }

  void init() {
    // Later setup code continues with whatever was bound before.
    GLint oldFbo = 0, oldTexture = 0, oldUnit = 0, oldView[4];
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &oldFbo);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &oldUnit);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &oldTexture);
    glGetIntegerv(GL_VIEWPORT, oldView);
    hw = W / 2, hh = H / 2, qw = (hw + 1) / 2, qh = (hh + 1) / 2;
    a.create(hw, H, false, true);
    b.create(hw, hh, false, true);
    c.create(hw, hh + qh + 6, false, true);
    d.create(hw + qw + 6, hh, false, true);
    e.create(qw, qh, false, true);
    // The glow regions outside the drawn areas are never sampled, but give
    // them defined contents once.
    for (Target *t : {&a, &b, &c, &d, &e}) {
      t->target();
      glClear(GL_COLOR_BUFFER_BIT);
    }
    // Same per-pixel rotation and jitter as hash(xy) with xy = 2 * cell.
    vector<unsigned char> table(size_t(hw) * hh * 4);
    for (int y = 0; y < hh; y++)
      for (int x = 0; x < hw; x++) {
        float t = (2 * x) * .06711056f + (2 * y) * .00583715f;
        t = 52.982f * (t - floorf(t));
        float rand = t - floorf(t), phi = rand * 6.283f;
        auto p = &table[4 * (y * hw + x)];
        p[0] = (unsigned char)lrintf((cosf(phi) * .5f + .5f) * 255);
        p[1] = (unsigned char)lrintf((sinf(phi) * .5f + .5f) * 255);
        p[2] = (unsigned char)lrintf(rand * 255);
        p[3] = 255;
      }
    glGenTextures(1, &noise);
    glBindTexture(GL_TEXTURE_2D, noise);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, hw, hh, 0, GL_RGBA, GL_UNSIGNED_BYTE, table.data());

    // The first glow used to start with a 4-tap filter of variance 0.25 at
    // its own size. The wide glow used to start from the fully blurred near
    // glow; it now starts from the x-blurred highlights, so its quarter-size
    // y blur also carries the near glow's variance (4.763 / 4).
    nearK = gaussian(4.513 + .25);
    wideX = gaussian(4.513);
    wideY = gaussian(4.513 + 4.763 / 4);

    // Several regions share one target, and each is drawn as a rectangle
    // inside the target's own viewport. Changing the viewport between two
    // draws of one job must be avoided on this GPU: afterwards clipped
    // primitives (the pond's water plane) were misplaced in every later
    // process until the console was rebooted. Lab/pond.sh is the canary.
    static const float unit[] = {0, 0, 1, 0, 0, 1, 1, 1};
    corners = buffer(GL_ARRAY_BUFFER, unit, sizeof unit);
    const string regionVS = R"(
attribute vec2 a0;
uniform vec4 rect;
void main(){ gl_Position=vec4(rect.xy+a0*rect.zw,0.,1.); }
)";
    // View rays and the shaft step, from the position within the region.
    const string airRegionVS = common + airVaryings + R"(
attribute vec2 a0;
uniform vec4 rect;
void main(){
 gl_Position=vec4(rect.xy+a0*rect.zw,0.,1.);
 vec2 p=a0*2.-1.;
 vec4 h=invVP*vec4((p-1./viewport.xy)*vec2(1.,-1.),0.,1.);
 vec3 ray=(h.xyz/h.w-eye.xyz)*10.;
 origin=shadowUV(eye.xyz);
 rayStep=(lightVP*vec4(ray,0.)).xyz*vec3(.5,-.5,1.);
 facing=dot(ray,sun.xyz);
 fogColour=lum()*(.008*sun.w*(1.22-env.x*.52));
}
)";
    const string airFX = common + airVaryings + sized(R"(
uniform sampler2D depthTex,sunDepth,noiseTex;
uniform int tapCount;
float sampleD(vec2 xy){
 return texture2D(depthTex,xy*vec2(1./{W},-1./{H})+vec2(.5/{W},{H-.5}/{H})).r;
}
void main(){
 vec2 xy=vec2(ivec2(gl_FragCoord.xy))*2.;
 vec4 noise=texture2D(noiseTex,xy*vec2(.5/{hw},.5/{hh})+vec2(.5/{hw},.5/{hh}));
 const float scale=2.*tan(.324)/{H};
 const float k=1.-.1/105.;
 vec3 ray=vec3((xy-vec2({cx},{cy}))*scale,1.);
 float d=sampleD(xy);
 float nz=1.-d*k;
 float z=.1/nz;
 vec2 dx=vec2(1.,0.),dy=dx.yx;
 vec2 f=vec2(sampleD(xy+dx),sampleD(xy+dy))-d;
 vec2 b=d-vec2(sampleD(xy-dx),sampleD(xy-dy));
 float toSlope=z*(10.*k/scale);
 vec2 slope=mix(b,f,step(abs(f),abs(b)))*toSlope;
 vec3 normal=-normalize(vec3(-slope,1.+dot(slope,ray.xy)));
 float lenInv=inversesqrt(dot(ray,ray)),dist=z/lenInv;
 float rand=noise.z;
 vec2 dir=noise.xy*2.-1.;
 // H*.69/dist without the division.
 float r=clamp(({H}*.69*10.)*nz*lenInv,5.,110.);
 float sum=0.;
 float parity=mod(dot(xy,vec2(.5)),2.);
 const float angle=4.79992;
 float u=(.65+parity)/16.;
 vec2 base=xy+.5;
 // Bound the loop with a uniform to keep Mesa from unrolling all the taps.
 for(int i=0;i<tapCount;i+=2){
  for(int j=0;j<2;j++){
   vec2 q=vec2(ivec2(clamp(base+dir*(2.+u*u*r),vec2(0.),vec2({W-1},{H-1}))));
   float s=sampleD(q);
   float w=(s-d)*toSlope;
   vec3 v=vec3(ray.xy*w+(q-xy),w);
   // |v| and 1/|v| from one logarithm. The distance falloff also needs
   // the tap's own depth: .148*scale*|v|/(1-s*k).
   float L=log2(max(dot(v,v),.000001));
   float fall=1.-(.148*scale)*exp2(.5*L-log2(1.-s*k));
   sum+=max(0.,dot(normal,v)*exp2(-.5*L)-.11)*max(0.,fall);
   dir=mat2(cos(angle),sin(angle),-sin(angle),cos(angle))*dir;
   u+=.125;
  }
 }
 float shade=clamp(1.-sum*(.152*2.),.32,1.);
 if(min(xy.x,xy.y)<.5)shade=1.;
 vec3 colour=vec3(0.);
 #ifdef SHAFTS
 float span=min(dist,24.);
 vec3 delta=rayStep*(lenInv*span*.2);
 vec3 start=origin+delta*rand;
 float count=0.;
 for(int i=0;i<5;i++){
  vec3 v=start+float(i)*delta;
  count+=float(v.z<texture2D(sunDepth,v.xy).r);
 }
 float sunCos=max(0.,facing*lenInv);
 colour=fogColour*(count*span*.2*(.5+sunCos*sunCos*sunCos*2.6));
 #endif
 gl_FragColor=vec4(colour,shade);
}
)");
    string air = airFX;
#ifdef __EMSCRIPTEN__
    // WebGL takes a loop bound only as a constant.
    air.replace(air.find("uniform int tapCount;"), 21, "const int tapCount=8;");
#endif
    for (int i = 0; i < 2; i++) {
      linkName = i ? "fx-AOday" : "fx-AO";
      occlude[i] = link(airRegionVS, string(i ? "#define SHAFTS\n" : "") + air);
    }
    const string head = "precision highp float;\nprecision highp sampler2D;\n";
    const string vertex = regionVS, brightFS = head + R"(
uniform sampler2D image;
uniform vec4 map;
uniform vec2 a,b;
vec3 bright(vec2 st){
 vec3 c=texture2D(image,st).rgb;
 c=c*c*8.;
 vec3 ramp=clamp(c-.84,0.,.56);
 return max(c-1.12,ramp*ramp*(1./1.12));
}
void main(){
 vec2 st=(vec2(ivec2(gl_FragCoord.xy))+.5)*map.xy+map.zw;
 gl_FragColor=vec4(sqrt((bright(st-a)+bright(st+a)+bright(st-b)+bright(st+b))*(.25*.125)),1.);
}
)", blurFS = head + R"(
uniform sampler2D sourceTex;
uniform vec4 map,weights;
uniform vec2 d1,d2,d3;
vec3 tap(vec2 st){vec3 c=texture2D(sourceTex,st).rgb;return c*c;}
void main(){
 vec2 uv=(vec2(ivec2(gl_FragCoord.xy))+.5)*map.xy+map.zw;
 vec3 energy=tap(uv)*weights.x+(tap(uv-d1)+tap(uv+d1))*weights.y+
   (tap(uv-d2)+tap(uv+d2))*weights.z+(tap(uv-d3)+tap(uv+d3))*weights.w;
 gl_FragColor=vec4(sqrt(energy),1.);
}
)", shrinkFS = head + R"(
uniform sampler2D sourceTex;
uniform vec4 map;
uniform vec2 d1,d2;
vec3 tap(vec2 st){vec3 c=texture2D(sourceTex,st).rgb;return c*c;}
void main(){
 vec2 uv=(vec2(ivec2(gl_FragCoord.xy))+.5)*map.xy+map.zw;
 gl_FragColor=vec4(sqrt((tap(uv-d1)+tap(uv+d1)+tap(uv-d2)+tap(uv+d2))*.25),1.);
}
)", composeFS = head + R"(
uniform sampler2D aux,nearTex;
uniform vec4 map;
uniform vec2 spacing;
uniform float top;
void main(){
 vec2 uv=(vec2(ivec2(gl_FragCoord.xy))+.5)*map.xy;
 vec2 st=vec2(uv.x,uv.y*.5);
 vec4 effect=vec4(0.);
 for(int i=-1;i<=1;i++)for(int j=-1;j<=1;j++)
  effect+=texture2D(aux,vec2(st.x+float(i)*spacing.x,min(st.y+float(j)*spacing.y,top)));
 effect*=1./9.;
 vec3 n=texture2D(nearTex,uv*map.zw).rgb;
 // packHDR(shafts + .69*unpackHDR(near)); the wide glow joins in post.
 gl_FragColor=vec4(sqrt(effect.rgb*.125+n*n*.69),effect.a);
}
)", postFX = head + R"(
uniform sampler2D image,comp,wide;
uniform vec4 map;
uniform vec3 bg;
uniform vec2 origin,compScale;
uniform float vignette;
varying vec2 at;
float hash(vec2 p){return fract(52.982*fract(dot(p,vec2(.06711056,.00583715))));}
void main(){
 // "at" is this pixel's place in the output, from the vertex shader: the
 // output is the console's, and what gl_FragCoord says in it differs from
 // one driver to the next (VC4 gives whole numbers, a row out). "origin" is
 // the picture's top left corner there, in rows that count upwards: row
 // zero of the picture is its top.
 vec2 pixel=(floor(at)+.5-origin)*vec2(1.,-1.);
 vec2 uv=pixel*map.xy;
 vec4 c=texture2D(image,uv);
 vec4 e=texture2D(comp,uv*compScale);
 vec3 w=texture2D(wide,uv).rgb;
 // The image's alpha is a binary coverage mask and its colour is already
 // multiplied by it.
 vec3 col=c.rgb*c.rgb*(8.*e.a)+bg*(1.-c.a)+e.rgb*e.rgb*(8.*.34)+w*w*(8.*.31*.34);
 vec2 v=uv-.5;
 col*=vignette-.53*dot(v,v);
 col=mix(vec3(dot(col,vec3(.25,.63,.12))),col,1.09);
 col=max(col,vec3(0.));
 col=col*(1.68*col+.26)/(col*(1.55*col+.96)+.22);
 col=pow(col,vec3(.485));
 gl_FragColor=vec4(col+(hash(pixel)-.5)/255.,1.);
}
)";
    linkName = "fx-bright", bright = link(vertex, brightFS);
    linkName = "fx-blur", blur = link(vertex, blurFS);
    linkName = "fx-shrink", shrink = link(vertex, shrinkFS);
    linkName = "fx-compose", compose = link(vertex, composeFS);
    linkName = "fx-post", post = link(R"(
attribute vec2 a0;
uniform vec2 size;
varying vec2 at;
void main(){
 at=(a0*.5+.5)*size;
 gl_Position=vec4(a0,0.,1.);
}
)", postFX);
    glActiveTexture(oldUnit);
    glBindTexture(GL_TEXTURE_2D, oldTexture);
    glBindFramebuffer(GL_FRAMEBUFFER, oldFbo);
    glViewport(oldView[0], oldView[1], oldView[2], oldView[3]);
  }

  // Fill the pixels [x, x+w) by [y, y+h) of the bound target with program p.
  void region(GLuint p, const Target &t, int x, int y, int w, int h) {
    glUniform4f(glGetUniformLocation(p, "rect"), 2.f * x / t.w - 1, 2.f * y / t.h - 1, 2.f * w / t.w, 2.f * h / t.h);
    attrs(1);
    glBindBuffer(GL_ARRAY_BUFFER, corners);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, 0);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  }
  static void bind(GLuint p, int unit, const char *name, GLuint texture) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, texture);
    glUniform1i(glGetUniformLocation(p, name), unit);
  }
  // Source coordinates: uv = gl_FragCoord.xy * (sx, sy) + (ox, oy).
  static void map(GLuint p, float sx, float sy, float ox, float oy) {
    glUniform4f(glGetUniformLocation(p, "map"), sx, sy, ox, oy);
  }
  void gauss(const Kernel &k, GLuint source, float sx, float sy, float ox, float oy, float ax, float ay,
             const Target &t, int x, int y, int w, int h) {
    glUseProgram(blur);
    bind(blur, 0, "sourceTex", source);
    map(blur, sx, sy, ox, oy);
    glUniform4f(glGetUniformLocation(blur, "weights"), k.centre, k.weight[0], k.weight[1], k.weight[2]);
    const char *names[] = {"d1", "d2", "d3"};
    for (int i = 0; i < 3; i++) glUniform2f(glGetUniformLocation(blur, names[i]), ax * k.offset[i], ay * k.offset[i]);
    region(blur, t, x, y, w, h);
  }

  // Everything between the lit image and the output target.
  void effects() {
    // a: AO with shafts, and highlights.
    a.target();
    glClear(GL_COLOR_BUFFER_BIT);
    GLuint occ = occlude[u[58] == 0.f && u[55] > .02f];
    scene(occ);
    glUniform1i(glGetUniformLocation(occ, "tapCount"), 8);
    bind(occ, 0, "depthTex", depth.texture);
    bind(occ, 1, "sunDepth", sunDepth.texture);
    bind(occ, 2, "noiseTex", noise);
    region(occ, a, 0, 0, hw, hh);
    glUseProgram(bright);
    bind(bright, 0, "image", hdr.texture);
    map(bright, 2.f / W, 2.f / H, 0, -1);
    glUniform2f(glGetUniformLocation(bright, "a"), .5f / W, .5f / H);
    glUniform2f(glGetUniformLocation(bright, "b"), -.5f / W, .5f / H);
    region(bright, a, 0, hh, hw, hh);
    // b: highlights along x.
    b.target();
    glClear(GL_COLOR_BUFFER_BIT);
    gauss(nearK, a.texture, 1.f / hw, 1.f / H, 0, .5f, 1.f / hw, 0, b, 0, 0, hw, hh);
    // c: near glow, and the quarter-size start of the wide glow.
    c.target();
    glClear(GL_COLOR_BUFFER_BIT);
    gauss(nearK, b.texture, 1.f / hw, 1.f / hh, 0, 0, 0, 1.f / hh, c, 0, 0, hw, hh);
    glUseProgram(shrink);
    bind(shrink, 0, "sourceTex", b.texture);
    map(shrink, 1.f / qw, 1.f / qh, 0, -float(hh) / qh);
    glUniform2f(glGetUniformLocation(shrink, "d1"), .25f / qw, .25f / qh);
    glUniform2f(glGetUniformLocation(shrink, "d2"), .25f / qw, -.25f / qh);
    region(shrink, c, 0, hh, qw + 6, qh + 6);
    // d: AO blur with shafts and near glow, and the wide glow along x.
    d.target();
    glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(compose);
    bind(compose, 0, "aux", a.texture);
    bind(compose, 1, "nearTex", c.texture);
    map(compose, 1.f / hw, 1.f / hh, 1, float(hh) / c.h);
    glUniform2f(glGetUniformLocation(compose, "spacing"), 1.05f / hw, 1.05f / H);
    glUniform1f(glGetUniformLocation(compose, "top"), (hh - .5f) / H);
    region(compose, d, 0, 0, hw + 1, hh);
    gauss(wideX, c.texture, 1.f / hw, 1.f / c.h, -float(hw + 1) / hw, float(hh) / c.h, 1.f / hw, 0, d, hw + 1, 0, qw, qh + 6);
    // e: wide glow.
    e.target();
    glClear(GL_COLOR_BUFFER_BIT);
    gauss(wideY, d.texture, 1.f / d.w, 1.f / hh, float(hw + 1) / d.w, 0, 0, 1.f / hh, e, 0, 0, qw, qh);
  }

  // The caller has bound the output and set its viewport and scissor.
  // left, top: the picture's top left corner there, in the output's rows,
  // which count upwards; across, down: the output's size. Nothing is
  // cleared: the output is the console's.
  void present(float left, float top, float across, float down) {
    const float day = u[56], height = u[55];
    auto mix = [](float x, float y, float t) { return x + (y - x) * t; };
    const float warm[] = {1.4f, .75f, .58f}, cool[] = {.69f, 1.04f, 1.24f}, night[] = {.036f, .076f, .223f};
    float bg[3];
    for (int i = 0; i < 3; i++) bg[i] = mix(night[i], mix(warm[i], cool[i], day), height);
    glUseProgram(post);
    bind(post, 0, "image", hdr.texture);
    bind(post, 1, "comp", d.texture);
    bind(post, 2, "wide", e.texture);
    map(post, 1.f / W, 1.f / H, 0, 0);
    glUniform3fv(glGetUniformLocation(post, "bg"), 1, bg);
    glUniform2f(glGetUniformLocation(post, "origin"), left, top);
    glUniform2f(glGetUniformLocation(post, "size"), across, down);
    glUniform2f(glGetUniformLocation(post, "compScale"), float(hw) / d.w, 1);
    glUniform1f(glGetUniformLocation(post, "vignette"), mix(.72f, 1, max(height, u[58])));
    full(false);
  }
};
static FxPass fx;
static const Kept keptFx{fx};
