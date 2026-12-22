// Lab diagnostics for single-stage runs (BB_SPLIT). End each pass with its
// own GPU fence, or with BB_SPLIT=counters read the hardware counters.
struct FragmentTrace {
  bool active = false, counters = false;
  double mark = 0;
  void init() {
    const char *mode = getenv("BB_SPLIT");
    active = profile && mode;
    counters = active && !strcmp(mode, "counters");
  }
  void begin() {
    if (!active)
      return;
    if (counters)
      beginCount();
    else
      mark = ms();
  }
  void end(const char *label) {
    if (!active)
      return;
    if (counters)
      endCount(label);
    else {
      glFinish();
      fprintf(stderr, "PASS %s %.5f\n", label, ms() - mark);
    }
  }
};
static FragmentTrace trace;
static const Kept keptFragments{trace};
