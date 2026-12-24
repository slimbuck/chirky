// A stand-in for the renderer that draws nothing and records every call the
// game layer makes, with its inputs, to the file named by BB_TRACE.
//
// Two game layers that produce the same record made the same picture and the
// same sounds, so this is how a port of the game layer is checked on a desk:
// Lab/trace.sh records one, Lab/trace-compare.py compares two. The file is
// begun again by each run's first call.
//
// Record: four-letter tag, byte count (uint32), bytes. All little-endian.
//   ATLS  int32 width, height; RGBA pixels
//   STRT  int32 width, height; uint32 floats, indices, meshes, fixed, stages;
//         vertices (float32), indices (uint32), descriptors (5 uint32 a mesh),
//         town parts (24 float32 each), voxels (3 tiles of 262144 bytes), uniforms (384 float32)
//   SCEN  int32 town; voxels
//   BEGN  int32 refresh; uniforms; hidden groups (4096 bytes)
//   UIQD  uint32 count; quads (10 int16 each)
//   UICP  uint32 count; button caps (3 int16 each)
//   PAIN  uint32 parts; int32 refresh; uniforms; hidden groups; parts
//   TONE  float32 frequency, length, volume, delay; int32 wave
//   CLIP  uint32 first, frames, rate; float32 gain
//   STOP  (empty)      SAVE  the progress record's bytes
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "seam.h"

namespace {
FILE *out;
std::vector<unsigned char> record;
template <class T> void put(const T *data, size_t count) {
  const unsigned char *bytes = (const unsigned char *)data;
  record.insert(record.end(), bytes, bytes + count * sizeof(T));
}
template <class T> void put(T value) { put(&value, 1); }
void write(const char *tag) {
  if (!out) {
    const char *path = getenv("BB_TRACE");
    if (!path || !(out = fopen(path, "wb"))) { fprintf(stderr, "trace: set BB_TRACE to a writable file\n"); exit(2); }
  }
  uint32_t size = (uint32_t)record.size();
  fwrite(tag, 1, 4, out); fwrite(&size, 4, 1, out); fwrite(record.data(), 1, size, out); fflush(out);
  record.clear();
}
enum { Uniforms = 384, Hidden = 4096, Voxels = 64 * 16 * 64 * 4, Part = 24 };
}

extern "C" {
void bb_uiAtlas(const unsigned char *rgba, int width, int height) {
  put(width); put(height); put(rgba, (size_t)width * height * 4); write("ATLS");
}
int bb_start(int w, int h, float *pts, uint32_t *indices, unsigned *desc, unsigned n, float *objs, unsigned fixed,
          const unsigned char *vox, float *uni, unsigned stages, unsigned) {
  uint32_t count = 0, floats = 0;
  for (unsigned i = 0; i < n; i++) {
    if (desc[i * 5] + desc[i * 5 + 1] > count) count = desc[i * 5] + desc[i * 5 + 1];
    if (desc[i * 5 + 2] + desc[i * 5 + 3] > count) count = desc[i * 5 + 2] + desc[i * 5 + 3];
  }
  for (uint32_t i = 0; i < count; i++) if ((indices[i] + 1) * 6 > floats) floats = (indices[i] + 1) * 6;
  put(w); put(h); put(floats); put(count); put((uint32_t)n); put((uint32_t)fixed); put((uint32_t)stages);
  put(pts, floats); put(indices, count); put(desc, (size_t)n * 5); put(objs, (size_t)fixed * Part);
  put(vox, 3 * Voxels); put(uni, Uniforms); write("STRT");
  return 1;
}
void bb_scene(const unsigned char *vox, int town) { put(town); put(vox, town ? 3 * Voxels : Voxels); write("SCEN"); }
void bb_beginTown(float *uni, unsigned char *hidden, int refresh) {
  put(refresh); put(uni, Uniforms); put(hidden, Hidden); write("BEGN");
}
void bb_uiQuads(const int16_t *quads, unsigned count) { put((uint32_t)count); put(quads, (size_t)count * 10); write("UIQD"); }
void bb_uiCaps(const int16_t *caps, unsigned count) { put((uint32_t)count); put(caps, (size_t)count * 3); write("UICP"); }
int bb_paint(float *uni, float *parts, unsigned n, unsigned char *hidden, int refresh, unsigned char *, double *times) {
  put((uint32_t)n); put(refresh); put(uni, Uniforms); put(hidden, Hidden); put(parts, (size_t)n * Part); write("PAIN");
  memset(times, 0, 16 * sizeof(double));
  return 1;
}
void bb_drain(unsigned char *) {}
const char *bb_error() { return nullptr; }
// The next run's record replaces this one's: after several runs in one
// process (main.cpp's BB_AGAIN) the file holds the last.
void bb_stop() {
  if (out) fclose(out);
  out = nullptr;
  record = std::vector<unsigned char>();
}
int bb_pollControls(unsigned char *, unsigned) { return -1; }
// BB_SAVE=<file> is the stored progress (none if the file is missing);
// without it there is nowhere to keep progress, as in a measured run.
int bb_saveLoad(unsigned char *out, unsigned room) {
  const char *path = getenv("BB_SAVE");
  if (!path) return -1;
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  const int n = (int)fread(out, 1, room, f);
  fclose(f);
  return n;
}
int bb_saveStore(const unsigned char *data, unsigned n) { put(data, n); write("SAVE"); return 1; }
int bb_soundStart(const char *, const char *) { return 1; }
void bb_soundTone(float freq, float length, float volume, float delay, int wave) {
  put(freq); put(length); put(volume); put(delay); put(wave); write("TONE");
}
void bb_soundClip(unsigned first, unsigned frames, unsigned rate, float gain) {
  put((uint32_t)first); put((uint32_t)frames); put((uint32_t)rate); put(gain); write("CLIP");
}
void bb_soundStop() { write("STOP"); }
void bb_soundAdvance(double) {}
int bb_soundState(unsigned *gaps) { if (gaps) *gaps = 0; return 0; }
}
