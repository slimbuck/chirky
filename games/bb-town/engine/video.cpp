// Buttonbrook's renderer: the one translation unit. Its headers are
// included below in a fixed order, inside an unnamed namespace, so that
// nothing here but the seam at the end of this file is visible to the module
// it is linked into. Because of that every system header is included here,
// before the namespace opens: one included from a header below would land
// inside it.
//
// It has no context, surface or thread of its own for GL. The console lends
// its context for part of each frame (chirky_gpu.h, which also brings in the
// GL headers: GLES 2 on the Pi, WebGL 2 in a browser), and the last pass
// draws into the console's framebuffer (finish, frame.h).
#include "chirky_gpu.h"
#include <algorithm>
#include <vector>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <atomic>
#include <condition_variable>
#include <cstdarg>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <thread>
#include <type_traits>
#include "../play/seam.h"
using namespace std;
namespace {
using byte4 = array<unsigned char, 4>;
static int W, H;
// A shader's text with the picture's size written in. The sizes are constants
// to the shader's compiler, as they were when the text named 298 by 222.
//   {W} {H} width and height      {hw} {hh} half of each
//   {W-1} {H-1} the last pixel    {cx} {cy} the centre, (W-1)/2 and (H-1)/2
//   {H-.5} the top row's centre
static string sized(string text) {
  auto number = [](double v) {
    char digits[32];
    snprintf(digits, sizeof digits, "%.10g", v);
    string out = digits;
    if (out.find('.') == string::npos) out += '.';
    return out;
  };
  const pair<const char *, double> names[] = {
      {"{W}", W}, {"{H}", H}, {"{hw}", W / 2}, {"{hh}", H / 2}, {"{W-1}", W - 1},
      {"{H-1}", H - 1}, {"{cx}", (W - 1) / 2.}, {"{cy}", (H - 1) / 2.}, {"{H-.5}", H - .5}};
  for (const auto &name : names)
    for (size_t at; (at = text.find(name.first)) != string::npos;) text.replace(at, strlen(name.first), number(name.second));
  return text;
}
static bool profile;
static thread_local float *u;
using Clock = chrono::steady_clock;
double ms() { return chrono::duration<double, milli>(Clock::now().time_since_epoch()).count(); }
// Nothing here ends the process: the renderer may be one part of a larger
// program. The first thing that goes wrong, on any thread, is kept in
// "failure" (bb_error hands it out); the function that found it returns at
// once, with the value CHECK is given if it has one to return, and what
// called it carries on: with a GL context current that is harmless, and
// start() looks before going on without one. bb_start and bb_paint then
// return 0, which is how the game learns of it.
static mutex failLock;
static char failure[512];
static atomic<bool> failed{false};
static void fail(const char *format, ...) {
  lock_guard<mutex> hold(failLock);
  if (failed) return;
  va_list values;
  va_start(values, format);
  vsnprintf(failure, sizeof failure, format, values);
  va_end(values);
  failed = true;
}
#define CHECK(x, ...)                                                                                      \
  do {                                                                                                     \
    if (!(x)) {                                                                                            \
      fail("VC4 failed %s at %d", #x, __LINE__);                                                           \
      return __VA_ARGS__;                                                                                  \
    }                                                                                                      \
  } while (0)
// ---- Starting again in the same process ---------------------------------------
// A console that loads the game as a module stops and starts it many times
// in one process, and a browser keeps the module and its GL context for the
// life of the page. So stop(), at the end of this file, undoes everything:
// threads joined, everything made on the GPU deleted, memory and files
// given back, and every variable here as it was when the program was
// loaded, so that the next start() begins where the first did.
//
// Variables: each one that can change is named in a Kept list beside it,
//   static const Kept keptPasses{lit, fx};
// which copies it there and then, before anything has run. stop() destroys
// each and builds it again from its copy, which also frees what it held. One
// left out of every list would carry one play into the next: Lab/state.sh
// lists any that are. What cannot be copied (a thread, the sound) is stopped
// and rebuilt by name in stop().
static vector<function<void()>> keptAll;
template <class T> static void keepOne(T &live) {
  auto first = make_shared<T>(live);
  keptAll.push_back([&live, first] {
    live.~T();
    new (&live) T(*first);
  });
}
template <class T, size_t N> static void keepOne(T (&live)[N]) {
  if constexpr (is_trivially_copyable_v<T>) {
    auto first = make_shared<vector<unsigned char>>((unsigned char *)live, (unsigned char *)live + sizeof live);
    keptAll.push_back([&live, first] { memcpy(live, first->data(), sizeof live); });
  } else
    for (T &one : live) keepOne(one);
}
struct Kept {
  template <class... T> Kept(T &...live) { (keepOne(live), ...); }
};

// The GPU: every texture, buffer, framebuffer, renderbuffer, program and
// shader is noted here as it is made and struck off as it is deleted, so
// that stop() can delete whatever is left without each pass keeping count
// of its own. The GL functions that make and delete them are redirected
// here by name, just below: that is what keeps a new pass from being missed.
struct Made {
  enum Kind { Textures, Buffers, Framebuffers, Renderbuffers, Programs, Shaders, Kinds };
  vector<GLuint> names[Kinds];
  // Set by begin(), from setup(): there is a context, and this is the
  // viewport and scissor box it had before any pass changed them. Two
  // passes put back "the viewport before" as they set up (fx.h, silver.h),
  // so a second start must find what the first did.
  bool live = false;
  GLint view[4] = {}, box[4] = {};
  void begin() {
    glGetIntegerv(GL_VIEWPORT, view);
    glGetIntegerv(GL_SCISSOR_BOX, box);
    live = true;
  }
  void note(Kind kind, GLsizei n, const GLuint *list) {
    for (GLsizei i = 0; i < n; i++)
      if (list[i]) names[kind].push_back(list[i]);
  }
  void strike(Kind kind, GLsizei n, const GLuint *list) {
    auto &all = names[kind];
    for (GLsizei i = 0; i < n; i++) {
      auto at = find(all.begin(), all.end(), list[i]);
      if (at == all.end()) continue;
      *at = all.back();
      all.pop_back();
    }
  }
  void genTextures(GLsizei n, GLuint *list) { glGenTextures(n, list), note(Textures, n, list); }
  void genBuffers(GLsizei n, GLuint *list) { glGenBuffers(n, list), note(Buffers, n, list); }
  void genFramebuffers(GLsizei n, GLuint *list) { glGenFramebuffers(n, list), note(Framebuffers, n, list); }
  void genRenderbuffers(GLsizei n, GLuint *list) { glGenRenderbuffers(n, list), note(Renderbuffers, n, list); }
  void deleteTextures(GLsizei n, const GLuint *list) { glDeleteTextures(n, list), strike(Textures, n, list); }
  void deleteBuffers(GLsizei n, const GLuint *list) { glDeleteBuffers(n, list), strike(Buffers, n, list); }
  void deleteFramebuffers(GLsizei n, const GLuint *list) { glDeleteFramebuffers(n, list), strike(Framebuffers, n, list); }
  void deleteRenderbuffers(GLsizei n, const GLuint *list) { glDeleteRenderbuffers(n, list), strike(Renderbuffers, n, list); }
  GLuint createProgram() {
    GLuint name = glCreateProgram();
    note(Programs, 1, &name);
    return name;
  }
  GLuint createShader(GLenum type) {
    GLuint name = glCreateShader(type);
    note(Shaders, 1, &name);
    return name;
  }
  void deleteProgram(GLuint name) { glDeleteProgram(name), strike(Programs, 1, &name); }
  void deleteShader(GLuint name) { glDeleteShader(name), strike(Shaders, 1, &name); }
  // How many of each kind are alive in the context, by asking it about
  // every name it could have given out. Lab: BB_LEAKS (stop()).
  static void alive(int count[Kinds]) {
    for (int kind = 0; kind < Kinds; kind++) count[kind] = 0;
    for (GLuint name = 1; name < 16384; name++) {
      count[Textures] += glIsTexture(name);
      count[Buffers] += glIsBuffer(name);
      count[Framebuffers] += glIsFramebuffer(name);
      count[Renderbuffers] += glIsRenderbuffer(name);
      count[Programs] += glIsProgram(name);
      count[Shaders] += glIsShader(name);
    }
  }
  // Delete everything still noted, and leave the context's state as a new
  // context has it wherever a pass here changes it. The context must be
  // current. A program in use and a buffer an attribute still points at
  // outlive their deletion, so those are let go of first.
  void deleteAll() {
    glUseProgram(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    for (int i = 0; i < 8; i++) {
      glDisableVertexAttribArray(i);
      glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, 0, nullptr);
      glActiveTexture(GL_TEXTURE0 + i);
      glBindTexture(GL_TEXTURE_2D, 0);
    }
    glActiveTexture(GL_TEXTURE0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    for (GLuint name : names[Programs]) glDeleteProgram(name);
    for (GLuint name : names[Shaders]) glDeleteShader(name);
    glDeleteFramebuffers(names[Framebuffers].size(), names[Framebuffers].data());
    glDeleteRenderbuffers(names[Renderbuffers].size(), names[Renderbuffers].data());
    glDeleteTextures(names[Textures].size(), names[Textures].data());
    glDeleteBuffers(names[Buffers].size(), names[Buffers].data());
    for (auto &all : names) all.clear();
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_DITHER);
    glBlendFunc(GL_ONE, GL_ZERO);
    glClearColor(0, 0, 0, 0);
    glDepthFunc(GL_LESS);
    glFrontFace(GL_CCW);
    glPolygonOffset(0, 0);
    glViewport(view[0], view[1], view[2], view[3]);
    glScissor(box[0], box[1], box[2], box[3]);
    while (glGetError() != GL_NO_ERROR) {
    }
  }
};
static Made made;
#define glGenTextures made.genTextures
#define glGenBuffers made.genBuffers
#define glGenFramebuffers made.genFramebuffers
#define glGenRenderbuffers made.genRenderbuffers
#define glDeleteTextures made.deleteTextures
#define glDeleteBuffers made.deleteBuffers
#define glDeleteFramebuffers made.deleteFramebuffers
#define glDeleteRenderbuffers made.deleteRenderbuffers
#define glCreateProgram made.createProgram
#define glCreateShader made.createShader
#define glDeleteProgram made.deleteProgram
#define glDeleteShader made.deleteShader

// On the Pi asking for an error costs nothing, so every pass and every draw
// call asks. In a browser each question is a round trip to another process
// that waits for everything sent so far: a phone spent 16 ms of every frame
// on them. There the question is asked once a frame (frameError in submit),
// or everywhere when the passes are being timed.
#ifdef __EMSCRIPTEN__
static bool errorNow = false;
// In a browser a read of the error flag waits for the GPU's process to
// finish everything sent so far: the frame is no longer made while the page
// goes on. So a frame is asked about only now and then: the first few, where
// a mistake in a pass shows, and one in every 120 after.
static bool asking = false;
static unsigned framesAsked = 0;
static const Kept keptErrors{errorNow, asking, framesAsked};
#else
static const bool errorNow = true, asking = true;
#endif
void error(const char *pass) {
  if (!errorNow && !profile) return;
  auto e = glGetError();
  if (e) fail("GL error %x in %s", e, pass);
}
// The console's own drawing has the context between the game's frames, and
// hands it over with nothing promised (chirky_gpu.h, rule 1). Every pass
// here sets what it changes back when it is done, and binds its own program,
// buffers, textures and target; this puts the rest as a new context has it,
// before anything is uploaded or drawn.
static int enabledArrays=-1;
static const Kept keptArrays{enabledArrays};
static void baseline() {
  enabledArrays=-1;
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
  for (GLenum off : {GL_BLEND, GL_CULL_FACE, GL_DEPTH_TEST, GL_POLYGON_OFFSET_FILL, GL_SCISSOR_TEST, GL_STENCIL_TEST, GL_DITHER,
                     GL_SAMPLE_ALPHA_TO_COVERAGE, GL_SAMPLE_COVERAGE})
    glDisable(off);
  glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glDepthMask(GL_TRUE);
  glDepthFunc(GL_LESS);
  glDepthRangef(0, 1);
  glClearColor(0, 0, 0, 0);
  glClearDepthf(1);
  glFrontFace(GL_CCW);
  glCullFace(GL_BACK);
  glBlendEquation(GL_FUNC_ADD);
  glBlendFunc(GL_ONE, GL_ZERO);
  glPolygonOffset(0, 0);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  glPixelStorei(GL_PACK_ALIGNMENT, 4);
  glActiveTexture(GL_TEXTURE0);
#ifdef __EMSCRIPTEN__
  // What WebGL 2 adds to that.
  glBindVertexArray(0);
  for (int i = 0; i < 8; i++) {
    glVertexAttribDivisor(i, 0);
    glBindSampler(i, 0);
  }
  glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
  glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
  glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
  glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
#endif
  // The console may leave an error unread (rule 1). It is read here only
  // in a frame that is going to be asked about its own.
#ifdef __EMSCRIPTEN__
  asking = framesAsked < 4 || framesAsked % 120 == 0;
  framesAsked++;
#endif
  if (asking || profile)
    for (int i = 0; i < 16 && glGetError() != GL_NO_ERROR; i++) {
    }
}
// The passes need only what the Pi's driver offers, but WebGL 1 does not
// promise all of that: a phone's has depth textures and no way for a pass to
// write depth. WebGL 2 has both everywhere. It runs the same shaders, and
// differs in two places: a depth texture names its size (Target::create),
// and a pass writes depth in the newer shading language (linkDepthWriter).
// Any GPU that offers what the passes ask for will do: they check for each
// thing as they set up (complete framebuffers, depth textures,
// GL_EXT_frag_depth, a single-sample camera target).
void setup() {
  const char *version = (const char *)glGetString(GL_VERSION);
  fprintf(stderr, "GPU %s %s %dx%d\n", glGetString(GL_RENDERER), version, W, H);
#ifdef __EMSCRIPTEN__
  CHECK(strstr(version, "OpenGL ES 3"));
#endif
  made.begin();
  baseline();
}
GLuint shader(GLenum type, const string &s) {
  auto sh = glCreateShader(type);
  auto p = s.c_str();
  glShaderSource(sh, 1, &p, 0);
  glCompileShader(sh);
  int ok;
  glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[4096] = {};
    glGetShaderInfoLog(sh, sizeof log, 0, log);
    // The whole of it for whoever reads the log; the first line as the reason.
    fprintf(stderr, "%s\n%s\n", p, log);
    fail("A shader did not compile: %.*s", int(strcspn(log, "\n")), log);
  }
  return sh;
}
// BB_LINKS=1 lists programs in link order. Mesa numbers each program's
// vertex and fragment shader 2k and 2k+1, which maps VC4_DEBUG=qpu dumps
// back to these names.
static int linkCount;
static const char *linkName = "";
GLuint link(const string &vs, const string &fs) {
  static const bool list = getenv("BB_LINKS") != nullptr;
  ++linkCount;
  if (list) fprintf(stderr, "LINK %d %s\n", linkCount, linkName);
  const char *name = linkName;
  linkName = "";
  GLuint p = glCreateProgram();
  auto a = shader(GL_VERTEX_SHADER, vs), b = shader(GL_FRAGMENT_SHADER, fs);
  glAttachShader(p, a);
  glAttachShader(p, b);
  for (int i = 0; i < 8; i++)
    glBindAttribLocation(p, i, ("a" + to_string(i)).c_str());
  glLinkProgram(p);
  int ok;
  glGetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[2048] = {};
    glGetProgramInfoLog(p, sizeof log, 0, log);
    fprintf(stderr, "%s\n", log);
    fail("Program %d %s did not link: %.*s", linkCount, name, int(strcspn(log, "\n")), log);
  }
  glDeleteShader(a);
  glDeleteShader(b);
  return p;
}
GLuint buffer(GLenum type, const void *data, int bytes, GLenum usage = GL_STATIC_DRAW) {
  GLuint name;
  glGenBuffers(1, &name);
  glBindBuffer(type, name);
  glBufferData(type, bytes, data, usage);
  return name;
}
struct Target {
  GLuint texture = 0, fbo = 0;
  int w, h;
  void create(int x, int y, bool depth = false, bool linear = false, bool rt = true) {
    w = x;
    h = y;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    filter(linear);
    auto format = depth ? GL_DEPTH_COMPONENT : GL_RGBA;
#ifdef __EMSCRIPTEN__
    // WebGL 2 wants a depth texture's size said: 24 bits, as on the Pi.
    auto stored = depth ? GL_DEPTH_COMPONENT24_OES : GL_RGBA;
#else
    auto stored = format;
#endif
    glTexImage2D(GL_TEXTURE_2D, 0, stored, x, y, 0, format, depth ? GL_UNSIGNED_INT : GL_UNSIGNED_BYTE,
                 nullptr);
    if (rt) {
      glGenFramebuffers(1, &fbo);
      glBindFramebuffer(GL_FRAMEBUFFER, fbo);
      glFramebufferTexture2D(GL_FRAMEBUFFER, depth ? GL_DEPTH_ATTACHMENT : GL_COLOR_ATTACHMENT0,
                             GL_TEXTURE_2D, texture, 0);
      CHECK(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
    }
  }
  void filter(bool smooth) {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
  }
  void target() {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, w, h);
  }
  void use(GLuint p, int unit, const char *name) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, texture);
    glUniform1i(glGetUniformLocation(p, name), unit);
  }
};
Target sunDepth, rad, partial, hdr, depth;
GLuint quad;
static const Kept keptVideo{W, H, profile, linkCount, linkName, made, sunDepth, rad, partial, hdr, depth, quad};
void attrs(int n) {
  // The first call after borrowing the context sets all eight. Each
  // subsequent draw changes just the difference within this frame.
  const int old=enabledArrays;
  for(int i=old<0?0:old;i<n;++i)glEnableVertexAttribArray(i);
  for(int i=n;i<(old<0?8:old);++i)glDisableVertexAttribArray(i);
  enabledArrays=n;
}
void full(bool clear = true) {
  // These passes replace every pixel. On VC4 clearing first lets the tile
  // renderer skip reading the previous contents of the target. A caller
  // that has cleared already says so.
  if (clear) glClear(GL_COLOR_BUFFER_BIT);
  attrs(1);
  glBindBuffer(GL_ARRAY_BUFFER, quad);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, 0);
  glDrawArrays(GL_TRIANGLES, 0, 3);
}
void scene(GLuint p) {
  glUseProgram(p);
  glUniformMatrix4fv(glGetUniformLocation(p, "vp"), 1, GL_FALSE, u);
  glUniformMatrix4fv(glGetUniformLocation(p, "lightVP"), 1, GL_FALSE, u + 16);
  glUniformMatrix4fv(glGetUniformLocation(p, "invVP"), 1, GL_FALSE, u + 32);
  for (int i = 0; i < 4; i++)
    glUniform4fv(glGetUniformLocation(p, array<const char *, 4>{"eye", "sun", "env", "viewport"}[i]), 1,
                 u + 48 + i * 4);
  glUniform4fv(glGetUniformLocation(p, "feet"), 15, u + 320);
}
struct V {
  float x = 0, y = 0, z = 0;
  V operator+(V a) const { return {x + a.x, y + a.y, z + a.z}; }
  V operator-(V a) const { return {x - a.x, y - a.y, z - a.z}; }
  V operator*(float k) const { return {x * k, y * k, z * k}; }
  float dot(V a) const { return x * a.x + y * a.y + z * a.z; }
  V norm() const { return *this * (1.f / sqrtf(max(1e-22f, dot(*this)))); }
  V cross(V a) const { return {y * a.z - z * a.y, z * a.x - x * a.z, x * a.y - y * a.x}; }
};
V read3(const float *a) { return {a[0], a[1], a[2]}; }
using F4 = array<float, 4>;
#include "shaders.h"
#include "stream.h"
#include "gi.h"
#include "mesh.h"
#include "frame.h"

// ---- Stopping -----------------------------------------------------------------
// Everything start() and the frames since have made, undone, in the order
// that lets each part go: the threads first, since they use the rest; then
// what is on the GPU, with the context current here; then the variables.
// Safe at any point: before start(), after a start() that failed, part-way
// through a frame, twice.
static void stop() {
  // The module has stopped the game layer's thread by now (bb_halt, then
  // its own join), so nobody is waiting on this.
  delete pipeGL.exchange(nullptr);
  // The two visibility helpers.
  jobsNow.reset();
  // From here nothing else is running. What went wrong during play has
  // been read by now (bb_error, before bb_stop); anything recorded below
  // went wrong while stopping, and is still there for the next bb_start
  // to refuse with.
  {
    lock_guard<mutex> hold(failLock);
    failed = false;
    failure[0] = 0;
  }
  if (made.live) {
    // Lab: BB_LEAKS=1 counts what is alive in the context before and after.
    // The console's own objects are in both counts.
    const bool count = getenv("BB_LEAKS") != nullptr;
    int before[Made::Kinds], after[Made::Kinds];
    if (count) Made::alive(before);
    made.deleteAll();
    if (count) {
      Made::alive(after);
      fprintf(stderr, "LEAKS textures %d>%d buffers %d>%d framebuffers %d>%d renderbuffers %d>%d programs %d>%d shaders %d>%d\n",
              before[0], after[0], before[1], after[1], before[2], after[2], before[3], after[3], before[4], after[4],
              before[5], after[5]);
    }
  }
  for (auto &putBack : keptAll) putBack();
  u = nullptr;
}
}  // namespace

// ---- The seam (play/seam.h) --------------------------------------------------
// What the game layer calls, and the only names this file gives the program
// it is linked into. In a browser the page provides the console's part
// (web/library.js).
extern "C" {
int bb_start(int w, int h, float *vertices, uint32_t *indices, unsigned *shapes, unsigned shapeCount, float *parts, unsigned fixed,
             const unsigned char *vox, float *uniforms, unsigned stages, unsigned lab) {
  if (failed) return 0;
  streaming.mesh = lab & BB_STREAM_MESH;
  streaming.trace = lab & BB_STREAM_TRACE;
#ifdef __EMSCRIPTEN__
  // A browser has one thread.
  if (stages == 2) stages = 0;
#endif
  if (stages != 2) return start(w, h, vertices, indices, shapes, shapeCount, parts, fixed, vox, uniforms, stages) && !failed;
  // The game layer's thread: the console's does this at its next bb_draw.
  pipeGL = new Pipeline;
  return onConsole([=] { return start(w, h, vertices, indices, shapes, shapeCount, parts, fixed, vox, uniforms, stages); }) && !failed;
}
void bb_scene(const unsigned char *vox, int town) { scene(vox, town); }
void bb_beginTown(float *uniforms, unsigned char *hidden, int refresh) { beginTown(uniforms, hidden, refresh); }
void bb_uiAtlas(const unsigned char *rgba, int width, int height) { uiAtlas(rgba, width, height); }
void bb_uiQuads(const int16_t *quads, unsigned count) { uiQuads(quads, count); }
void bb_uiCaps(const int16_t *caps, unsigned count) { uiCaps(caps, count); }
unsigned bb_caps(const int16_t **caps) {
  *caps = overlay.capsShown.data();
  return (unsigned)(overlay.capsShown.size() / 3);
}
int bb_paint(float *uniforms, float *parts, unsigned count, unsigned char *hidden, int refresh, unsigned char *pixels, double *times) {
  if (failed) return 0;
  // A frame handed to the console's thread may fail after this returns: the next call says so.
  const int drawn = paint(uniforms, parts, count, hidden, refresh, pixels, times);
  return failed ? 0 : drawn;
}
void bb_drain(unsigned char *pixels) { drain(pixels); }
const char *bb_error(void) { return failed ? failure : nullptr; }
void bb_stop(void) { stop(); }
void bb_output(const struct bb_place *place) { output = *place; }
int bb_draw(int fresh) { return failed ? -1 : draw(fresh); }
void bb_halt(void) { halt(); }
}
