// The camera draws once into a single-sample target: a packed code per
// pixel (book.h) and depth in a texture. While the view is still, the
// scenery's codes and depth are kept and only live parts are redrawn.
static void initCamera() {
  // The console's private Mesa (mesa.patch) lets more render jobs queue.
  // That is about speed on the Pi's GPU only: the system's driver, like a
  // browser's, draws the same picture, so nothing here asks which it is.
  book.setup();
  GLint samples = -1;
  glGetIntegerv(GL_SAMPLES, &samples);
  fprintf(stderr, "Camera samples %d (single)\n", samples);
  CHECK(samples == 0 || samples == 1);
}
static void drawCamera(double *times) {
  glEnable(GL_DEPTH_TEST); // GI baking disables depth before returning.
  trace.begin();
  auto mode = rigid.prepare();
  int count = 0;
  if (mode == RigidView::Build) {
    rigid.codes.target();
    glClear(GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT);
    count = geometry(false, 1, Body, Water);
  }
  book.raw.target();
  glClear(GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT);
  if (mode != RigidView::Moving) {
    count += geometry(false, 0, Body, Water);
    rigid.draw();
    count += geometry(false, -1, Water);
    times[7] = count;
  } else times[7] = geometry(false);
  glDisable(GL_DEPTH_TEST);
  trace.end("raster");
}
