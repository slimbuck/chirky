// Cache intersections only. Occupancy and lamp positions are immutable within
// a scene. Current shadow visibility, radiance and lamp power are evaluated
// by the GPU at the original game's refresh cadence.
struct HitGroup {
  F4 pos;
  F4 ray[6];
};
struct Probe {
  F4 pos;
  F4 base;
};
GLuint hitBuf, probeBuf, hitPass, probePass;
int planes;
constexpr int shadowSize = 512;
#include "demand.h"
// The two passes depend only on the number of bounce planes and the height
// of the packed atlas, so scenes of the same shape share them.
static map<pair<int, int>, pair<GLuint, GLuint>> giPasses;
void setupGI(const unsigned char *vox) {
  planes = 0;
  vector<HitGroup> hits;
  vector<Probe> probes;
  V dirs[12];
  for (int i = 0; i < 12; i++) {
    float t = i * 2.39996f, y = (i + .5f) / 12.f, r = sqrtf(1 - y * y);
    dirs[i] = {cosf(t) * r, y, sinf(t) * r};
  }
  int total = 0;
  for (int y = 0; y < 16; y++)
    for (int z = 0; z < 64; z++)
      for (int x = 0; x < 64; x++) {
        V p = {x - 31.5f, y + .5f, z - 31.5f}, skyCoeff = {};
        int slot = (y * 64 + z) * 64 + x;
        float open = 0, lamp = 0;
        int n = 0;
        for (auto d : dirs) {
          float visible = 1;
          for (int j = 1; j <= 9; j++) {
            V q = p + d * j;
            int a = floorf(q.x + 32), b = floorf(q.y), c = floorf(q.z + 32);
            if ((unsigned)a >= 64 || (unsigned)b >= 16 || (unsigned)c >= 64)
              break;
            auto tex = vox + 4 * (a + b * 64 + c * 1024);
            float alpha = tex[3] / 255.f;
            if (alpha <= .1f)
              continue;
            V weight = V{float(tex[0]), float(tex[1]), float(tex[2])} * (alpha * visible / 255.f);
            skyCoeff = skyCoeff + weight * .33f;
            V v = q - d * .75f;
            if (n % 6 == 0)
              hits.emplace_back(HitGroup{{float(slot % 256), float(slot / 256), float(n / 6), 0}, {}});
            int rgb = int(weight.x * 255 + .5f) * 65536 + int(weight.y * 255 + .5f) * 256 +
                      int(weight.z * 255 + .5f);
            hits.back().ray[n % 6] = {v.x, v.y, v.z, float(rgb)};
            total++;
            n++;
            visible *= 1 - alpha;
            if (visible < .08f)
              break;
          }
          open += visible;
        }
        planes = max(planes, (n + 5) / 6);
        skyCoeff = (skyCoeff + V{open, open, open}) * (1.f / 12);
        for (int i = 0; i < int(u[59]); i++) {
          auto l = u + 64 + 4 * i;
          V r = p - read3(l);
          lamp += l[3] / u[57] * max(0.f, 1.f / (1.f + r.dot(r) * .662f) - .045f);
        }
        probes.push_back({{float(x), float(y * 64 + z), float(slot % 256), float(slot / 256)},
                          {skyCoeff.x, skyCoeff.y, skyCoeff.z, lamp}});
      }
  CHECK(planes <= 8);
  const int groups = hits.size();
  fprintf(stderr, "GI 65536 probes, %d occupied ray samples, %d groups in %d planes\n", total, groups,
          planes);
  demand.init(hits);
  // One horizontal run of consecutive hit groups per probe. Avoid
  // clearing an entire 256x256 plane for every possible bounce group.
  unsigned cursor=0;
  for(unsigned slot=0;slot<probes.size();slot++){
    unsigned first=demand.offset[slot], count=demand.offset[slot+1]-first;
    if((cursor%256)+count>256)cursor=(cursor+255)&~255u;
    probes[slot].pos[2]=float(cursor%256);
    probes[slot].pos[3]=float(cursor/256)*16.f+count;
    cursor+=count;
  }
  // An empty room has no hits at all; its atlas is one blank strip.
  const int rows=max(32,int((cursor+8191)/8192)*32);
  for(auto &h:hits){
    auto &p=probes[int(h.pos[0])+256*int(h.pos[1])].pos;
    h.pos[0]=(p[2]+h.pos[2]+.5f)/128-1;
    h.pos[1]=(floorf(p[3]/16)+.5f)*2/rows-1;
  }
  fprintf(stderr,"Packed GI atlas 256x%d\n",rows);
  if (partial.texture && partial.h != rows) {
    glDeleteFramebuffers(1, &partial.fbo);
    glDeleteTextures(1, &partial.texture);
    partial = {};
  }
  if (!partial.texture) partial.create(256, rows);
  if (!rad.texture) {
    // The lighting pass lets the sampler blend the four probes of a slice.
    rad.create(64, 1024, false, true);
    demand.staging.create(64,1024,false,true);
  }
  auto fill = [](GLuint &name, const void *data, size_t bytes) {
    if (!name) glGenBuffers(1, &name);
    glBindBuffer(GL_ARRAY_BUFFER, name);
    glBufferData(GL_ARRAY_BUFFER, bytes, data, GL_STATIC_DRAW);
  };
  fill(hitBuf, hits.data(), groups * sizeof(HitGroup));
  fill(probeBuf, probes.data(), probes.size() * sizeof(Probe));
  auto &passes = giPasses[{planes, rows}];
  hitPass = passes.first;
  probePass = passes.second;
  if (hitPass) return;
  string decl, vs, fs;
  for (int i = 1; i <= 6; i++) {
    string k = to_string(i);
    decl += "varying highp vec4 r" + k + ";\n";
    vs += "r" + k + "=vec4(shadowUV(a" + k + ".xyz),a" + k + ".w);\n";
    fs += "sum+=bounce(r" + k + ");\n";
  }
  linkName="gi-hit";
  hitPass = link(common + decl + R"(
 attribute vec4 a0,a1,a2,a3,a4,a5,a6;
 void main(){gl_Position=vec4(a0.xy,0.,1.);gl_PointSize=1.;
 )" + vs + "}",
                 common + decl + R"(
 uniform sampler2D sunDepth;
 uniform float side;
 vec3 bounce(vec4 h){
  vec2 q=(floor(h.xy*side)+.5)/side;
  float lit=texture2D(sunDepth,q).r;
  if(any(lessThan(q,vec2(0.)))||any(greaterThan(q,vec2(1.))))lit=0.;
  vec3 rgb=mod(floor(h.w/vec3(65536.,256.,1.)),256.)/255.;
  return rgb*(h.z<=lit+.003?1.:.09);
 }
 void main(){vec3 sum=vec3(0.);
 )" + fs + "gl_FragColor=vec4(sqrt(sum/6.),1.);}");
  string address = "st=vec3((a0.z+.5)/256.,(floor(a0.w/16.)+.5)/"+to_string(rows)+".,mod(a0.w,16.));";
  string fetch = "sum+=sq(texture2D(partial,st.xy+vec2(float(i)/256.,0.)).rgb)*step(float(i)+.5,st.z);";
  linkName="gi-probe";
  probePass = link(common + R"(
 attribute vec4 a0,a1;
 varying vec3 st;
 varying vec3 ambient;
 void main(){
 gl_PointSize=1.;gl_Position=vec4((a0.xy+.5)/vec2(32.,512.)-1.,0.,1.);
 )"+address+R"(
 ambient=sky()*a1.rgb+vec3(1.,.48,.135)*env.y*a1.w;
 }
 )",
                   common + R"(
 uniform sampler2D partial;
 varying vec3 st;
 varying vec3 ambient;
 void main(){
 vec3 sum=vec3(0.);
 )" + "for(int i=0;i<" +
                       to_string(planes) + ";i++)"+fetch+R"(
 gl_FragColor=vec4(packHDR(ambient+lum()*(.47*.5)*sum),1.);
 })");
  passes = {hitPass, probePass};
}
// The town's volume stays resident. Rooms and the cave share a second set,
// rebuilt for each: they have no occupancy, only their own lamps.
struct Volume {
  GLuint hitBuf = 0, probeBuf = 0, hitPass = 0, probePass = 0;
  Target partial;
  int planes = 0;
  vector<unsigned> offset;
};
static Volume volumes[2];
static int volumeNow = 0;
void useVolume(int which, const unsigned char *vox) {
  if (which != volumeNow) {
    volumes[volumeNow] = {hitBuf, probeBuf, hitPass, probePass, partial, planes,
                          vector<unsigned>(demand.offset, demand.offset + 65537)};
    auto &v = volumes[which];
    hitBuf = v.hitBuf, probeBuf = v.probeBuf, hitPass = v.hitPass, probePass = v.probePass;
    partial = v.partial, planes = v.planes;
    if (!v.offset.empty()) memcpy(demand.offset, v.offset.data(), sizeof demand.offset);
    volumeNow = which;
  }
  if (which) setupGI(vox);
  demand.forget();
  error("scene volume");
}
void bakeSet(ProbeCache::Batch batch) {
  bool refresh=batch!=ProbeCache::Extend;
  float *current=u;
  if(!demand.schedule(batch))return;
  u=demand.light;
  glDisable(GL_DEPTH_TEST);
  partial.target();
  glClear(GL_COLOR_BUFFER_BIT);
  scene(hitPass);
  (demand.pinned ? sunDepth : demand.saved).use(hitPass, 0, "sunDepth");
  glUniform1f(glGetUniformLocation(hitPass, "side"), shadowSize);
  glBindBuffer(GL_ARRAY_BUFFER, hitBuf);
  attrs(7);
  for (int i = 0; i < 7; i++)
    glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, sizeof(HitGroup), (void *)(intptr_t)(16 * i));
  demand.draw(0,demand.lo);
  if(!demand.hi.empty()){
    for(int i=0;i<7;i++)glVertexAttribPointer(i,4,GL_FLOAT,GL_FALSE,sizeof(HitGroup),
                        (void*)(uintptr_t)(65536*sizeof(HitGroup)+16*i));
    demand.draw(1,demand.hi);
  }
  rad.target();
  if(refresh && batch!=ProbeCache::Finish)glClear(GL_COLOR_BUFFER_BIT);
  scene(probePass);
  partial.use(probePass, 0, "partial");
  glBindBuffer(GL_ARRAY_BUFFER, probeBuf);
  attrs(2);
  glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(Probe), 0);
  glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Probe), (void *)16);
  demand.draw(2,demand.points);
  u=current;
  error("radiance");
}

// beforeSun() moves the previous complete shadow map to saved. It is
// still available for camera misses while the new depth is in sunDepth.
// The published volume stays coherent, including at disocclusions.
void bake(bool refresh) {
  if (demand.canStage(refresh)) {
    bakeSet(ProbeCache::Extend);
    swap(rad, demand.staging);
    bakeSet(ProbeCache::Begin);
    swap(rad, demand.staging);
    demand.pending = true;
  } else if (!refresh && demand.pending) {
    swap(rad, demand.staging);
    bakeSet(ProbeCache::Finish);
    demand.pending = false;
  } else {
    demand.pending = false;
    bakeSet(refresh ? ProbeCache::Immediate : ProbeCache::Extend);
  }
}
static const Kept keptGI{hitBuf, probeBuf, hitPass, probePass, planes, giPasses, volumes, volumeNow};
