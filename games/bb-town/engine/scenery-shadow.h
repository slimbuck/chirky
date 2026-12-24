// Static scenery is cached separately from actors, cars and other live parts.
// Selection runs one frame ahead. Only the GL worker reads the draw snapshot
// after uploadGeometry releases the selection thread.
enum class ShadowPlan { Full, Build, Reuse };
struct SceneryShadow {
  ShadowPlan pending = ShadowPlan::Full, draw = ShadowPlan::Full;
  Target depth;
  GLuint preload = 0;
  int age = 0;
  float last[384]{};

  void init() {
    depth.create(512, 512, true);
    linkName="shadow-preload";
    preload = linkDepthWriter(R"(
uniform highp sampler2D terrain;
void main(){
 gl_FragDepthEXT=texture2D(terrain,(floor(gl_FragCoord.xy)+.5)/512.).r;
 gl_FragColor=vec4(0.);
}
)");
  }

  void plan(bool refresh, bool cut) {
    // On a smooth outdoor refresh, keep the full static pass for the
    // next frames too. Live casters are added to a separate depth target
    // just as in a normal Build, so GI can still pin the complete result.
    if (refresh && sceneryOn && selectionGrid.plan.stage) {
      memcpy(last,u,sizeof last);
      age=1;
      pending=ShadowPlan::Build;
      return;
    }
    if (refresh) {
      age = 0;
      pending = ShadowPlan::Full;
      return;
    }
    V move = read3(u + 380) - read3(last + 380);
    V turn = read3(u + 52) - read3(last + 52);
    float elapsed = u[51] - last[51];
    // Bound wind lag and camera travel, including scripted teleports.
    if (!age || cut || age >= 5 || elapsed < 0 || elapsed > .155f ||
        move.dot(move) > .75f*.75f || turn.dot(turn) > 5.e-6f ||
        fabsf(u[383] - last[383]) > .12f) {
      memcpy(last, u, sizeof last);
      age = 1;
      pending = ShadowPlan::Build;
    } else {
      // The live casters, lookup, shafts and CPU strip tests must all agree
      // on the cached light projection. Keep direct lighting at current time.
      memcpy(u + 16, last + 16, 16*sizeof(float));
      ++age;
      pending = ShadowPlan::Reuse;
    }
  }

  void restore() {
    glDepthFunc(GL_ALWAYS);
    glUseProgram(preload);
    depth.use(preload, 0, "terrain");
    full();
    glDepthFunc(GL_LESS);
  }
};
static SceneryShadow sceneryShadow;
static const Kept keptSceneryShadow{sceneryShadow};
