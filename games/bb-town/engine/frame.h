// The scene's lowest opaque surface is above -2. Keep a generous
// margin for reconstruction at depth edges. The active camera frustum
// is rebuilt here on the renderer thread from its own uniform snapshot.
static int localFeet(float *out) {
  Clip frustum;frustum.init(u);
  int count=0;
  for(int i=0;i<15;i++){
    const float *v=u+320+4*i;
    if(!(v[2]>0&&v[3]>0)) return 15;
    if(!volumeNow && v[1]<-24){memcpy(out+4*count++,v,4*sizeof(float));continue;}
    bool visible=true;
    for(auto p:frustum.planes){
      float highest=p[0]*v[0]+p[2]*v[1]+p[3]+max(p[1]*.4f,p[1]*-4.f)+
        fabsf(p[0]/v[2])+fabsf(p[2]/v[3]);
      if(highest<-.15f){visible=false;break;}
    }
    if(visible){memcpy(out+4*count,v,4*sizeof(float));count++;}
  }
  for(int i=count;i<15;i++){float pad[]={400,400,1,1};memcpy(out+4*i,pad,sizeof pad);}
  return count;
}
#include "contact.h"
#include "lit.h"
#include "silver.h"
#include "fx.h"
#include "ui.h"
int submit(int refresh, unsigned char *dest, double *times);
static void finish(bool fresh);
#include "pipeline.h"
// No hardware counters to read in the console's context.
static void beginCount() {}
static void endCount(const char *) {}
#include "fragments.h"
#include "camera.h"
// Only the fixed 24-byte terrain stream uses this table. Leave the original
// noise path available if a larger town would exceed the outermost cells.
static bool buildLattice() {
  const auto &terrain = pools[1][Ground];
  for (unsigned i = 0; i < terrain.used; ++i)
    for (auto p : terrain.chunks[i].positions)
      if (max(fabsf(p.x), fabsf(p.z)) * 14.f >= 671.f) return false;

  lattice.create(1344, 1344, false, true);
  lattice.target();
  linkName="noise-seed";
  auto seed = link(screen, common + R"(
void main(){
 gl_FragColor=vec4(hash(floor(gl_FragCoord.xy)-672.));
}
)");
  glUseProgram(seed);
  full();
  glDeleteProgram(seed);
  fprintf(stderr, "Ground noise 1344x1344\n");
  return true;
}
static int start(int w, int h, float *pts, uint32_t *indices, unsigned *desc, unsigned n, float *parts,
                 unsigned count, const unsigned char *vox, float *sceneData, unsigned stages) {
  Object *objs = (Object *)parts;
  // The picture: the console's, which is 320 by 240 less an even border on a
  // television and all of it in a browser. The effects work at half and at
  // quarter size (fx.h), so both sides are even.
  CHECK(w >= 160 && w <= 320 && h >= 120 && h <= 240 && w % 2 == 0 && h % 2 == 0, 0);
  // A pixel at the far plane is wider in a shorter picture (footprint.h).
  edgeGuard = 1.19f + max(0.f, 105.f * 2.f * tanf(.324f) / h - .32f);
  W = w;
  H = h;
  u = sceneData;
#ifdef __EMSCRIPTEN__
  // A browser has one thread.
  if (stages == 2) stages = 0;
#endif
  // One stage: every pass is finished and timed, and the frame is read
  // back. Two: the game layer is on a thread of its own, which the console
  // plays with (pipeline.h).
  profile = stages == 1;
  trace.init();
  setup();
  // Without a context nothing below can be asked of GL.
  if (failed) return 0;

  float tri[] = {-1, -1, 3, -1, -1, 3};
  quad = buffer(GL_ARRAY_BUFFER, tri, sizeof tri);
  sunDepth.create(shadowSize, shadowSize, true);
  hdr.create(W, H);
  depth.create(W, H, true);
  initCamera();
  sceneryShadow.init();
  setupGI(vox);
  for (int j = 0; j < 2; j++)
    linkName = j ? "depth-wind" : "depth", depthProg[j] = link(string(j ? "#define WIND\n" : "") + "#define SHADOW\n" + meshVS,
                        "void main(){gl_FragColor=vec4(1.);}");
  contactsPass.init();
  for (int i = 0; i < FamilyCount; i++)
    linkName = array<const char *, FamilyCount>{"cam-body", "cam-ground", "cam-water", "cam-mouth", "cam-foliage", "cam-paint"}[i], programs[i] =
        link(string(i == Foliage ? "#define WIND\n" : "") + meshVS, "#define FAMILY " + to_string(i) + "\n" + mainFS);
  for (int i : {Body,Ground,Water})
    linkName = "cam-lean", leanProg[i] = link("#define LEAN\n"+meshVS, "#define LEAN\n#define FAMILY "+to_string(i)+"\n"+mainFS);
  linkName = "cam-livebody", bodyProg=link("#define BODY\n"+meshVS, "#define FAMILY 0\n"+mainFS);
  lit.init();
  fx.init();
  overlay.init();
  silver.init(vox, objs, count);
  setupGeometry(pts, indices, desc, n, objs, count);
  if (pools[1][Enamel].used) makeLettering();
  rigid.init();
  linkName = "cam-road", roadProg = link("#define ROAD\n" + meshVS,
                  string(buildLattice() ? "#define NOISE_TABLE\n" : "") + "#define ROAD\n#define FAMILY 1\n" + mainFS);
  if (stages == 2) {
    // A frame is still on the GPU when the next one's lists are uploaded:
    // give each upload storage of its own, so that neither waits.
    orphanStorage = true;
    book.alternate = true;
  }
  if (failed) return 0;
  fprintf(stderr, "ES passes ready\n");
  return 1;
}
// Another scene from the next paint on. With scenery, the town: its resident
// geometry and its own volume. Without, a room or the cave: every part is
// live, and "vox" is that scene's occupancy for the second volume.
static vector<unsigned char> sceneVox(64 * 16 * 64 * 4);
static const Kept keptScene{sceneVox};
static void scene(const unsigned char *vox, int scenery) {
  memcpy(sceneVox.data(), vox, sceneVox.size());
  if (bool(scenery) != sceneryOn) houses.swap(housesAway);
  sceneryOn = scenery != 0;
  sceneryChanged = sceneAsked = true;
}
// On the thread that owns the context, before the frame that shows it. The
// lamps are read from that frame's uniforms.
void applyScene() {
  double t0 = ms();
  useVolume(sceneScenery ? 0 : 1, sceneVox.data());
  fprintf(stderr, "Scene %s, %.1f ms\n", sceneScenery ? "town" : "indoors", ms() - t0);
}
// Where the picture goes in the console's framebuffer: centred in the
// console's picture area. A larger area shows the console's own ground
// around it; a smaller one shows the picture's middle.
struct Place { int left, bottom; };
static Place place() {
  return {output.x + (output.picture_width - W) / 2, output.y + (output.picture_height - H) / 2};
}
// The output: the finished picture through its last pass, then the
// interface, into the console's framebuffer. With "fresh" that is this
// frame's; without, the last frame's again.
//
// The viewport is the console's whole framebuffer and the picture is placed
// by the pass itself, clipped by a scissor on its draws: two viewports in
// one job on that target break VC4 (chirky_gpu.h, rule 2). Nothing is
// cleared: the console has done that. Every pass before this one keeps row
// zero as the top of the picture; the console's framebuffer has row zero at
// the bottom, so this pass turns the picture over as it places it.
static void finish(bool fresh) {
  if (fresh) memcpy(shown, u, sizeof shown);
  const Place at = place();
  const int left = max(at.left, output.x), bottom = max(at.bottom, output.y),
            right = min(at.left + W, output.x + output.picture_width), top = min(at.bottom + H, output.y + output.picture_height);
  drawn = true;
  if (right <= left || top <= bottom) return;
  glBindFramebuffer(GL_FRAMEBUFFER, output.framebuffer);
  glViewport(0, 0, output.width, output.height);
  glEnable(GL_SCISSOR_TEST);
  glScissor(left, bottom, right - left, top - bottom);
  fx.present(at.left, at.bottom + H, output.width, output.height);
  overlay.draw(at.left, at.bottom + H, output.width, output.height, fresh);
  glDisable(GL_SCISSOR_TEST);
}
// One frame: sun depth, bounce light, the camera's surface codes, lighting
// with contact shadows and silver, the effects, then the output.
int submit(int refresh, unsigned char *dest, double *times) {
  double prev = ms();
  auto stamp = [&](int k) {
    if (profile)
      glFinish();
    error("render");
    double now = ms();
    times[k] = now - prev;
    prev = now;
  };
  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LESS);
  trace.begin();
  demand.beforeSun();
  auto casters = [](Target &target, int fixed, bool restore) {
    target.target();
    glClear(GL_DEPTH_BUFFER_BIT);
    if (restore) sceneryShadow.restore();
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.25f, 1);
    int triangles = geometry(true, fixed);
    glDisable(GL_POLYGON_OFFSET_FILL);
    return triangles;
  };
  if (sceneryShadow.draw == ShadowPlan::Full) {
    times[8] = casters(sunDepth, -1, false);
  } else {
    int fixed = sceneryShadow.draw == ShadowPlan::Build ? casters(sceneryShadow.depth, 1, false) : 0;
    times[8] = fixed + casters(sunDepth, 0, true);
  }
  trace.end("sun");
  stamp(1);
  bake(refresh,sceneryShadow.draw!=ShadowPlan::Reuse);
  if (streaming.trace) {
    streaming.tick();
    if(streaming.frame%120==0 || streaming.frame==1)
      fprintf(stderr,"Grid centre %d,%d generated %u probes\n",drawGrid.visible.x,drawGrid.visible.z,probePages.generated);
  }
  stamp(2);
  drawCamera(times);
  if (profile) {
    glFinish();
    times[9] = ms() - prev;
  }
  glDisable(GL_DEPTH_TEST);
  trace.begin();
  const bool metal = silver.active();
  if (metal && silver.due()) silver.bake();
  hdr.target();
  lit.draw();
  contactsPass.draw();
  if (metal) silver.draw();
  trace.end("lit");
  stamp(3);
  trace.begin();
  fx.effects();
  trace.end("fx");
  stamp(4);
  trace.begin();
  finish(true);
  trace.end("post");
  stamp(5);
  // Lab: a single-stage run keeps every picture, top row first as the
  // passes make it. The console's framebuffer has its first row at the
  // bottom, so the rows are turned over.
  if (dest && profile) {
    const Place at = place();
    vector<unsigned char> rows(size_t(W) * H * 4);
    glReadPixels(at.left, at.bottom, W, H, GL_RGBA, GL_UNSIGNED_BYTE, rows.data());
    for (int y = 0; y < H; y++) memcpy(dest + size_t(y) * W * 4, rows.data() + size_t(H - 1 - y) * W * 4, size_t(W) * 4);
  }
  stamp(6);
#ifdef __EMSCRIPTEN__
  // The browser's question about a frame (see `asking` in video.cpp).
  if (asking) {
    errorNow = true;
    error("frame");
    errorNow = false;
  }
#endif
  return 1;
}
