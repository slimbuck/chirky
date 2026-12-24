// Reflections for equipped silver on the VC4.
//
// The WebGPU game traces a cube map from Pip's chest through a BVH of the
// whole town, filters it with a GGX lobe and shades the armour with a
// forward metal shader. The QPU has no compute stage and no loops, so here
//  * the town is a top-down field built once from the GI voxels and the
//    ground slabs: a colour, and the underside and top of the highest
//    solid run in each column, so Pip can stand under a tree,
//  * a 48x48 octahedral probe marches that field from Pip's chest in one
//    small job, lit by the same sun depth, radiance volume and fog,
//  * the armour triangles are drawn again inside the lighting job. Each
//    fragment keeps itself only where its depth is the visible surface, so
//    the target needs no depth attachment and no job of its own.
// The satin lobe is five probe taps. Perfect mirrors, moving actors in the
// reflection and the soft filter over reflective pixels are left out.
// Measured on a Pi 3 B+ with Pip in full armour: about half a millisecond
// of GPU time a frame, and nothing when no silver is on screen.
struct Silver {
  enum { Side = 48, Field = 128 };
  // "flat" is the field of a scene with no occupancy: a room or the cave.
  Target probe, field, flat, dfg;
  GLuint trace = 0, metal = 0;
  // Depth steps (of 2^24) allowed between the camera pass and this redraw
  // of the same triangle. Measured: the two agree within one step.
  static constexpr float tolerance = 2;
  struct {
    GLint origin, sun, sunColor, fillBase, fillSlope, haze, back, shadowOrigin, shadowDir, room, lampDir,
        lampPow, gridOffset, fieldMap;
  } t;
  struct {
    GLint vp, lightVP, eye, sun, sunColor, f0, finish;
  } m;
  // The highest run of voxels in each column, over the colour of the ground.
  void buildField(Target &field, V ground, const unsigned char *vox, const Object *objs, unsigned count) {
    bool valley=objs;
    const int cells=valley?128:64, offset=cells-32, n=Field*(cells/64);
    constexpr int density=Field/64;
    vector<V> colour(n * n, ground);
    vector<float> top(n * n, -1e9f);
    vector<unsigned char> span(n * n, 0);
    for (unsigned k = 0; k < count; k++) {
      const Object &o = objs[k];
      int fx = int(o.fx);
      if (fx < 1 || fx > 3 || o.wind != 0) continue;
      const float *m = o.m;
      float w = .5f * (fabsf(m[0]) + fabsf(m[4]) + fabsf(m[8]));
      float h = .5f * (fabsf(m[1]) + fabsf(m[5]) + fabsf(m[9]));
      float d = .5f * (fabsf(m[2]) + fabsf(m[6]) + fabsf(m[10]));
      V c = {o.color[0], o.color[1], o.color[2]};
      // Mean of the water ripple tint in the camera shader.
      if (fx == 1) c = c + V{.018f, .119f, .16f} * .74f;
      int x0 = max(0, int(floorf((m[12] - w + offset) * density + .5f)));
      int x1 = min(n, int(floorf((m[12] + w + offset) * density + .5f)));
      int z0 = max(0, int(floorf((m[14] - d + offset) * density + .5f)));
      int z1 = min(n, int(floorf((m[14] + d + offset) * density + .5f)));
      for (int z = z0; z < z1; z++)
        for (int x = x0; x < x1; x++)
          if (m[13] + h > top[z * n + x]) {
            top[z * n + x] = m[13] + h;
            colour[z * n + x] = c;
          }
    }
    for (int z = 0; z < cells; z++)
      for (int x = 0; x < cells; x++)
        for (int y = 15; y >= 0; y--) {
          if (x<offset-32 && z<offset-32) break;
          auto cell = [&](int k) { return vox + townVoxel(x-offset,k,z-offset,valley); };
          const unsigned char *v = cell(y);
          if (v[3] <= 25) continue;
          int under = y;
          while (under > 0 && cell(under - 1)[3] > 25) under--;
          for (int j = 0; j < density; j++)
            for (int i = 0; i < density; i++) {
              int at = (z * density + j) * n + x * density + i;
              colour[at] = {v[0] / 255.f, v[1] / 255.f, v[2] / 255.f};
              // Sixteen layers: the underside in the high nibble, the top in the low.
              span[at] = under * 16 + min(y + 1, 15);
            }
          break;
        }
    vector<byte4> texels(n * n);
    for (int i = 0; i < n * n; i++) {
      int x = i % n, z = i / n;
      // The sampler clamps. Keep the rim flat so nothing extends for ever.
      bool rim = x == 0 || z == 0 || x == n - 1 || z == n - 1;
      texels[i] = {(unsigned char)(255 * sqrtf(clamp(colour[i].x, 0.f, 1.f)) + .5f),
                   (unsigned char)(255 * sqrtf(clamp(colour[i].y, 0.f, 1.f)) + .5f),
                   (unsigned char)(255 * sqrtf(clamp(colour[i].z, 0.f, 1.f)) + .5f),
                   (unsigned char)(rim ? 0 : span[i])};
    }
    field.create(n, n, false, false, false);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, n, n, GL_RGBA, GL_UNSIGNED_BYTE, texels.data());
  }
  // The split-sum GGX table of the WebGPU renderer: x is N.V, y is roughness.
  void buildDFG() {
    vector<byte4> texels(64 * 64);
    for (int y = 0; y < 64; y++)
      for (int x = 0; x < 64; x++) {
        float nv = (x + .5f) / 64, rough = (y + .5f) / 64, alpha = rough * rough, a2 = alpha * alpha;
        float vx = sqrtf(max(0.f, 1 - nv * nv)), a = 0, b = 0;
        for (int i = 0; i < 256; i++) {
          float phi = i * 2.39996323f, s = (i + .5f) / 256;
          float nh = sqrtf((1 - s) / (1 + (a2 - 1) * s));
          float vh = vx * sqrtf(max(0.f, 1 - nh * nh)) * cosf(phi) + nv * nh;
          float nl = 2 * vh * nh - nv;
          if (nl <= 0) continue;
          float lv = nl * sqrtf(nv * nv * (1 - a2) + a2), ll = nv * sqrtf(nl * nl * (1 - a2) + a2);
          float w = 4 * (.5f / max(lv + ll, 1e-7f)) * nl * vh / nh;
          float f = powf(clamp(1 - vh, 0.f, 1.f), 5);
          a += (1 - f) * w;
          b += f * w;
        }
        texels[y * 64 + x] = {(unsigned char)clamp(a / 256 * 255 + .5f, 0.f, 255.f),
                              (unsigned char)clamp(b / 256 * 255 + .5f, 0.f, 255.f), 0, 255};
      }
    dfg.create(64, 64, false, true, false);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 64, 64, GL_RGBA, GL_UNSIGNED_BYTE, texels.data());
  }
  void init(const unsigned char *vox, const Object *objs, unsigned count) {
    GLint oldFbo, oldTexture, oldUnit, oldView[4];
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &oldFbo);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &oldUnit);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &oldTexture);
    glGetIntegerv(GL_VIEWPORT, oldView);
    buildField(field, {.19f, .33f, .12f}, vox, objs, count);
    // Floorboards.
    const vector<unsigned char> empty(64 * 16 * 64 * 4);
    buildField(flat, {.78f, .43f, .16f}, empty.data(), nullptr, 0);
    buildDFG();
    probe.create(Side, Side, false, true);

    // Far to near, so the last step that lands inside a column wins.
    string steps;
    for (float at : {26.f, 20.f, 15.5f, 12.f, 9.25f, 7.f, 5.25f, 4.f, 3.f, 2.25f, 1.5f, 1.f, .5f})
      steps += " STEP(" + to_string(at) + ")\n";
    linkName = "silver-probe";
    trace = link(R"(
attribute vec2 a0;
varying highp vec2 oct;
void main(){gl_Position=vec4(a0,0.,1.);oct=a0;}
)",
                 R"(
precision highp float;
precision highp sampler2D;
uniform sampler2D field,volume;
uniform highp sampler2D sunDepth;
uniform vec3 origin,sunColor,fillBase,fillSlope,haze,back,shadowOrigin;
uniform mat3 shadowDir;
uniform vec4 sun,lampDir[4],lampPow[4];
uniform vec2 room;
uniform vec3 gridOffset,fieldMap;
varying vec2 oct;
#define STEP(T) q=origin+d*T;f=texture2D(field,q.xz*fieldMap.x+fieldMap.y);\
 hi=f.a*255.+.25;lo=float(int(hi*.0625));hi-=lo*16.;\
 if(q.y>lo&&q.y+.25<hi){hit=vec4(f.rgb,1.);span=T;wall=1.;}
void main(){
 vec3 v=vec3(oct.x,1.-abs(oct.x)-abs(oct.y),oct.y);
 float fold=max(-v.y,0.);
 v.x+=v.x>=0.?-fold:fold;
 v.z+=v.z>=0.?-fold:fold;
 vec3 d=normalize(v),q;
 vec4 hit=vec4(0.),f;
 float span=40.,wall=0.,lo,hi;
 float ground=fieldMap.z/max(-d.y,.001);
 if(d.y<0.&&ground<40.){
  hit=vec4(texture2D(field,(origin.xz+d.xz*ground)*fieldMap.x+fieldMap.y).rgb,1.);
  span=ground;
 }
)" + steps + R"(
 vec3 albedo=hit.rgb*hit.rgb;
 // One hard sun sample just in front of the surface.
 vec3 s=shadowOrigin+shadowDir*(d*(span-.3));
 float lit=step(s.z-.003,texture2D(sunDepth,s.xy*(1./512.)).r);
 vec2 edge=abs(s.xy-256.);
 lit=max(lit,step(250.,max(edge.x,edge.y)));
 // Walls face the probe. The ground faces up.
 float side=-(d.x*sun.x+d.z*sun.z)*inversesqrt(max(d.x*d.x+d.z*d.z,.0001));
 float nl=mix(sun.y,side,wall),up=1.-wall;
 // Bounce light near Pip, towards the surface.
 vec3 g=origin+d*min(span,2.)+gridOffset;
 float cy=clamp(g.y,0.,15.),fy=float(int(cy)),cz=clamp(g.z,0.,63.);
 vec2 st=vec2(g.x*(1./64.)+(.5/64.),(cz+fy*64.)*(1./1024.)+(.5/1024.));
 vec3 ga=texture2D(volume,st).rgb,gb=texture2D(volume,vec2(st.x,st.y+(1./16.))).rgb;
 vec3 bounce=ga+(gb-ga)*(cy-fy);
 bounce*=bounce;
 vec3 amb=bounce*(2.72+1.44*up)+fillBase+fillSlope*up;
 vec3 col=albedo*(amb+sunColor*(lit*max(0.,nl*.892857+.107143)));
 col=mix(col,haze,(1.-exp(-pow(max(0.,span-12.)*.026,1.7)))*room.y);
 col=mix(mix(back,bounce*8.,room.x),col,hit.a);
 for(int i=0;i<4;i++)
  col+=vec3(1.,.72,.22)*(lampPow[i].x*step(lampDir[i].w,dot(d,lampDir[i].xyz))*step(lampPow[i].y,span));
 gl_FragColor=vec4(sqrt(col*.125),1.);
}
)");
    glUseProgram(trace);
    auto at = [&](const char *name) { return glGetUniformLocation(trace, name); };
    t = {at("origin"),   at("sun"),          at("sunColor"),  at("fillBase"), at("fillSlope"), at("haze"),
         at("back"),     at("shadowOrigin"), at("shadowDir"), at("room"),     at("lampDir"),   at("lampPow"), at("gridOffset"),at("fieldMap")};
    glUniform1i(at("sunDepth"), 0);
    glUniform1i(at("volume"), 1);
    glUniform1i(at("field"), 2);

    string config = "#define SIDE " + to_string(int(Side)) + ".\n";
    linkName = "silver-metal";
    metal = link(R"(
precision highp float;
attribute vec4 a0,a1;
uniform mat4 vp,lightVP;
uniform vec4 eye;
varying vec3 normal,view,reach;
varying float open;
void main(){
 vec3 p=a0.xyz;
 vec4 q=vp*vec4(p,1.);
 // The lit target is upright. The camera target is not.
 gl_Position=vec4(q.x,-q.y,2.*q.z-q.w,q.w);
 normal=a1.xyz;
 view=eye.xyz-p;
 vec3 s=(lightVP*vec4(p+a1.xyz*.035,1.)).xyz;
 reach=vec3(256.+256.*s.x,256.-256.*s.y,s.z-.00032);
 // Sculpted pieces carry cavity shading. Plain plate is fully open.
 open=a0.w>12.5?clamp(a1.w,0.,1.):1.;
}
)",
                 config + sized(R"(
precision highp float;
precision highp sampler2D;
uniform sampler2D depthTex,probe,dfg;
uniform highp sampler2D sunDepth;
uniform vec4 sun;
uniform vec3 sunColor,f0;
uniform vec4 finish;
varying vec3 normal,view,reach;
varying float open;
vec3 env(vec2 e,vec2 o){
 vec3 c=texture2D(probe,e+o).rgb;
 return c*c;
}
void main(){
 // This driver gives integer window coordinates.
 vec2 st=(vec2(ivec2(gl_FragCoord.xy))+.5)*vec2(1./{W},1./{H});
 float d=texture2D(depthTex,vec2(st.x,1.-st.y)).r;
 if(abs(gl_FragCoord.z-d)>finish.z)discard;
 vec3 n=normalize(normal),V=normalize(view);
 float nv=clamp(dot(n,V),.0001,1.);
 vec3 R=n*(2.*dot(n,V))-V;
 vec2 e=R.xz/(abs(R.x)+abs(R.y)+abs(R.z));
 if(R.y<0.)e=(1.-abs(e.yx))*vec2(e.x>=0.?1.:-1.,e.y>=0.?1.:-1.);
 e=e*.5+.5;
 // Satin: five bilinear taps, wider with roughness.
 float k=finish.w;
 vec3 sum=env(e,vec2(0.))*2.72
  +(env(e,vec2(k,k))+env(e,vec2(-k,k))+env(e,vec2(k,-k))+env(e,vec2(-k,-k)))*1.32;
 vec2 ab=texture2D(dfg,vec2(nv,finish.x)).rg;
 vec3 indirect=sum*(f0*ab.x+ab.y);
 vec3 L=sun.xyz,h=normalize(V+L);
 float nl=max(dot(n,L),0.),nh=clamp(dot(n,h),0.,1.),vh=clamp(dot(V,h),0.,1.);
 float fall=1.-vh,f2=fall*fall;
 vec3 F=f0+(1.-f0)*(f2*f2*fall);
 float a2=finish.y,den=nh*nh*(a2-1.)+1.;
 float vis=.5/max(nl*sqrt(nv*nv*(1.-a2)+a2)+nv*sqrt(nl*nl*(1.-a2)+a2),1e-7);
 float shade=step(reach.z,texture2D(sunDepth,reach.xy*(1./512.)).r);
 vec2 edge=abs(reach.xy-256.);
 shade=max(shade,step(250.,max(edge.x,edge.y)));
 vec3 col=sunColor*(shade*nl*a2/(den*den)*vis)*F+open*indirect;
 gl_FragColor=vec4(sqrt(col*.125),1.);
}
)"));
    glUseProgram(metal);
    auto mat = [&](const char *name) { return glGetUniformLocation(metal, name); };
    m = {mat("vp"), mat("lightVP"), mat("eye"), mat("sun"), mat("sunColor"), mat("f0"), mat("finish")};
    glUniform1i(mat("sunDepth"), 0);
    glUniform1i(mat("probe"), 1);
    glUniform1i(mat("dfg"), 2);
    glUniform1i(mat("depthTex"), 4);

    glBindFramebuffer(GL_FRAMEBUFFER, oldFbo);
    glBindTexture(GL_TEXTURE_2D, oldTexture);
    glActiveTexture(oldUnit);
    glViewport(oldView[0], oldView[1], oldView[2], oldView[3]);
  }
  static V mix3(V a, V b, float t) { return a + (b - a) * t; }
  static void bind(int unit, GLuint texture) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, texture);
  }
  bool active() const { return !metalCommands.empty(); }
  V sunColor() const {
    V lum = mix3({.135f, .242f, .53f}, mix3({2.15f, 1.02f, .48f}, {1.65f, 1.41f, 1.08f}, u[56]), u[55]);
    return lum * (1 - u[58] * .8f);
  }
  // The probe is smooth and Pip is slow. Trace at most every third frame,
  // and when nothing moved only as often as the radiance volume refreshes.
  float traced[12] = {};
  int age = 1000;
  bool due() {
    float now[12] = {u[320], u[321], u[52], u[53], u[54], u[55], u[56], u[57], u[58], u[59], u[62], u[63]};
    ++age;
    bool moved = fabsf(now[0] - traced[0]) > .02f || fabsf(now[1] - traced[1]) > .02f ||
                 memcmp(now + 2, traced + 2, 10 * sizeof(float)) != 0;
    if (age < 3 || (!moved && age < 15)) return false;
    memcpy(traced, now, sizeof now);
    age = 0;
    return true;
  }
  // One small job before lighting: the surroundings as seen from Pip's chest.
  void bake() {
    const float day = u[56], height = u[55], indoors = u[58];
    V sky = mix3({.045f, .08f, .218f}, mix3({.59f, .42f, .51f}, {.52f, .74f, 1.f}, day), height);
    V ground = V{.29f, .21f, .13f} * (.22f + .78f * height);
    V sun = sunColor(), fillBase = sky * .13f + ground, fillSlope = sky * .08f - ground;
    V haze = mix3({.037f, .078f, .231f}, mix3({1.26f, .73f, .58f}, {.80f, 1.045f, 1.18f}, day), height);
    V back = mix3({.036f, .076f, .223f}, mix3({1.4f, .75f, .58f}, {.69f, 1.04f, 1.24f}, day), height);
    bool valley=!volumeNow;
    V origin = {u[320], 1.48f, u[321]};
    if(valley)origin.y+=trailHeight(origin.z);
    const float *l = u + 16;
    auto row = [&](int r, V p, float w) { return l[r] * p.x + l[4 + r] * p.y + l[8 + r] * p.z + l[12 + r] * w; };
    float shadowOrigin[3] = {256 + 256 * row(0, origin, 1), 256 - 256 * row(1, origin, 1), row(2, origin, 1)};
    float shadowDir[9];
    for (int j = 0; j < 3; j++) {
      shadowDir[3 * j] = l[4 * j] * 256;
      shadowDir[3 * j + 1] = l[4 * j + 1] * -256;
      shadowDir[3 * j + 2] = l[4 * j + 2];
    }
    // The four lanterns that fill most of the probe. A lantern is drawn no
    // smaller than a probe texel and dimmed to keep its energy.
    float lampDir[16] = {}, lampPow[16] = {};
    float best[4] = {};
    for (int j = 0; j < 4; j++) lampDir[4 * j + 1] = -1, lampDir[4 * j + 3] = 2;
    for (int i = 0; i < int(u[59]); i++) {
      const float *lamp = u + 64 + 4 * i;
      V to = read3(lamp) - origin;
      float dist = sqrtf(to.dot(to)), score = lamp[3] / max(dist * dist, .25f);
      int slot = 0;
      for (int j = 1; j < 4; j++)
        if (best[j] < best[slot]) slot = j;
      if (dist > 24 || score <= best[slot]) continue;
      best[slot] = score;
      V dir = to * (1 / max(dist, .001f));
      float actual = cosf(atanf(.3f / max(dist, .3f))), drawn = min(actual, cosf(.085f));
      lampDir[4 * slot] = dir.x, lampDir[4 * slot + 1] = dir.y, lampDir[4 * slot + 2] = dir.z;
      lampDir[4 * slot + 3] = drawn;
      lampPow[4 * slot] = 5 * lamp[3] / 4.58f * (1 - actual) / (1 - drawn);
      lampPow[4 * slot + 1] = dist - .75f;
    }
    probe.target();
    glUseProgram(trace);
    glUniform3f(t.fieldMap,valley?1.f/128:1.f/64,valley?.75f:.5f,1.48f);
    glUniform3f(t.gridOffset,31.5f-drawGrid.visible.x,-.5f,31.5f-drawGrid.visible.z);
    glUniform3fv(t.origin, 1, &origin.x);
    glUniform4fv(t.sun, 1, u + 52);
    glUniform3fv(t.sunColor, 1, &sun.x);
    glUniform3fv(t.fillBase, 1, &fillBase.x);
    glUniform3fv(t.fillSlope, 1, &fillSlope.x);
    glUniform3fv(t.haze, 1, &haze.x);
    glUniform3fv(t.back, 1, &back.x);
    glUniform3fv(t.shadowOrigin, 1, shadowOrigin);
    glUniformMatrix3fv(t.shadowDir, 1, GL_FALSE, shadowDir);
    glUniform2f(t.room, indoors, 1 - indoors);
    glUniform4fv(t.lampDir, 4, lampDir);
    glUniform4fv(t.lampPow, 4, lampPow);
    bind(0, sunDepth.texture);
    bind(1, rad.texture);
    bind(2, (indoors != 0 ? flat : field).texture);
    full();
  }
  // Inside the lighting job, after the contact shadows.
  void draw() {
    V sun = sunColor();
    const float rough = clamp(u[62], 0.f, 1.f), alpha = max(rough * rough, .015f);
    const float f0[2][3] = {{.2f, .2f, .2f}, {.972f, .960f, .933f}};
    glUseProgram(metal);
    glUniformMatrix4fv(m.vp, 1, GL_FALSE, u);
    glUniformMatrix4fv(m.lightVP, 1, GL_FALSE, u + 16);
    glUniform4fv(m.eye, 1, u + 48);
    glUniform4fv(m.sun, 1, u + 52);
    glUniform3fv(m.sunColor, 1, &sun.x);
    glUniform3fv(m.f0, 1, f0[u[63] > .5f]);
    // Roughness, GGX alpha squared, depth tolerance, satin tap spacing.
    glUniform4f(m.finish, rough, alpha * alpha, tolerance / 16777215.f, 1.75f * rough / (.31f * Side));
    bind(0, sunDepth.texture);
    bind(1, probe.texture);
    bind(2, dfg.texture);
    bind(4, depth.texture);
    glEnable(GL_CULL_FACE);
    glFrontFace(GL_CW);
    attrs(2);
    for (auto &b : metalCommands) {
      glBindBuffer(GL_ARRAY_BUFFER, b.vbo);
      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, b.ib);
      glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 40, 0);
      glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 40, (void *)16);
      glDrawElements(GL_TRIANGLES, b.count, GL_UNSIGNED_SHORT, 0);
    }
    glDisable(GL_CULL_FACE);
  }
};
static Silver silver;
static const Kept keptSilver{silver};
