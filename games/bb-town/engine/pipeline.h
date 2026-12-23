// Who draws, and when. The console lends the game its GL context for part
// of each frame, on the console's own thread (chirky_gpu.h): every GL call
// in the renderer is made there, between the module's gpu_begin and gpu_end.
//
// One thread (stages 0 and 1; always in a browser): the module calls the
// game layer inside that window, and bb_start and bb_paint do their work
// where they are called.
//
// Two threads (stages 2; the console): the game layer runs on a thread of
// its own, the module's. bb_start and bb_paint, called there, hand their
// work to the console's thread and wait for it; bb_draw, called on the
// console's thread, does that work. A frame's lists are uploaded first,
// after which the game layer may prepare the next frame while this one is
// drawn: one frame is in flight, as when the game had a GL thread of its own.

// Where the picture goes: set by the module before each frame (bb_output).
static bb_place output;
// What the last finished picture was drawn with, for drawing it again
// (bb_draw(0)) while the game layer is not asked for frames: a paused game.
static float shown[384];
static bool drawn;
static const Kept keptOutput{output, shown, drawn};

struct Pipeline {
  mutex lock;
  condition_variable cv;
  // A frame the game layer has handed over and the console has not finished
  // drawing; and, of that frame, its lists not yet uploaded.
  bool pending = false, reading = false;
  // No more frames: the renderer failed, or the module is stopping the
  // game (bb_halt). Every wait below ends when this is set.
  bool broken = false;
  // start(), asked for by the game layer and run on the console's thread.
  function<int()> job;
  bool asked = false;
  int answer = 0;
  int refresh = 0;
  bool scene = false;
  float uniforms[384];
  double last[16] = {};
};
// Made by bb_start on the game layer's thread and looked for on the console's.
static atomic<Pipeline *> pipeGL{nullptr};
// The first write to any shared mesh array waits for the upload that is
// reading it, so the game layer's next step can begin during the upload.
void waitUpload() {
  Pipeline *piped = pipeGL;
  if (!piped) return;
  auto &q = *piped;
  unique_lock<mutex> g(q.lock);
  q.cv.wait(g, [&] { return !q.reading || q.broken; });
}
// On the game layer's thread: run this on the console's and wait.
static int onConsole(function<int()> work) {
  auto &q = *pipeGL.load();
  unique_lock<mutex> g(q.lock);
  if (q.broken) return 0;
  q.job = std::move(work);
  q.asked = true;
  q.cv.notify_all();
  q.cv.wait(g, [&] { return !q.asked || q.broken; });
  return q.asked ? 0 : q.answer;
}
static int paint(float *data, float *parts, unsigned n, unsigned char *hidden, int refresh,
                 unsigned char *dest, double *times) {
  Object *actors = (Object *)parts;
  u = data;
  double t0 = ms();
  selectGeometry(actors, n, hidden);
  const bool change = sceneAsked;
  sceneAsked = false;
  Pipeline *piped = pipeGL;
  if (!piped) {
    overlay.frame = overlay.next;
  overlay.capsFrame = overlay.capsNext;
    baseline();
    uploadGeometry();
    times[0] = ms() - t0;
    if (change) sceneScenery = sceneryOn, applyScene();
    return submit(refresh, dest, times);
  }
  auto &q = *piped;
  double prep = ms() - t0;
  unique_lock<mutex> g(q.lock);
  q.cv.wait(g, [&] { return !q.pending || q.broken; });
  // No more frames: bb_paint says whether that is a failure.
  if (q.broken) return 0;
  // The console's thread is between frames, so the last one's times are whole.
  memcpy(times, q.last, sizeof q.last);
  times[0] = prep;
  memcpy(q.uniforms, data, sizeof q.uniforms);
  overlay.frame = overlay.next;
  overlay.capsFrame = overlay.capsNext;
  q.refresh = refresh;
  q.scene = change;
  if (change) sceneScenery = sceneryOn;
  q.pending = q.reading = true;
  q.cv.notify_all();
  return 1;
}
// The last finished picture again: only the pass that writes the output.
static int again() {
  if (!drawn) return 0;
  float *before = u;
  u = shown;
  baseline();
  finish(false);
  u = before;
  error("again");
  return failed ? -1 : 1;
}
// On the console's thread, inside its window. fresh: draw the frame the game
// layer has handed over, waiting for it once there has been a first one;
// otherwise the last picture again. 1 drawn, 0 nothing to draw yet,
// negative when there will be no more frames.
static int draw(int fresh) {
  Pipeline *piped = pipeGL;
  if (!piped) return fresh ? 0 : again();
  auto &q = *piped;
  unique_lock<mutex> g(q.lock);
  if (q.asked) {
    // Seconds on a Pi: the module shows its own picture until this returns.
    g.unlock();
    const int answer = q.job();
    g.lock();
    q.answer = answer;
    q.asked = false;
    q.job = nullptr;
    q.cv.notify_all();
    return failed ? -1 : 0;
  }
  if (!fresh) {
    g.unlock();
    return again();
  }
  if (!drawn && !q.pending) return q.broken ? -1 : 0;
  q.cv.wait(g, [&] { return q.pending || q.broken; });
  if (!q.pending) return -1;
  u = q.uniforms;
  baseline();
  double before = ms();
  uploadGeometry();
  q.last[10] = ms() - before;
  q.reading = false;
  q.cv.notify_all();
  const bool scene = q.scene;
  const int refresh = q.refresh;
  g.unlock();
  if (scene) applyScene();
  submit(refresh, nullptr, q.last);
  g.lock();
  q.pending = false;
  if (failed) q.broken = true;
  q.cv.notify_all();
  return failed ? -1 : 1;
}
// Nobody waits any longer: the module calls this before it stops the game
// layer's thread, and when that thread has ended by itself.
static void halt() {
  Pipeline *piped = pipeGL;
  if (!piped) return;
  auto &q = *piped;
  lock_guard<mutex> g(q.lock);
  q.broken = true;
  q.cv.notify_all();
}
static void drain(unsigned char *) {}
