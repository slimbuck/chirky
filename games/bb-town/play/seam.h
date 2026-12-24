// The seam: every function the game layer calls in what draws and plays it,
// and the three the module's entry calls in the renderer. The renderer
// (engine/video.cpp) and the module's entry (game.cpp) define them;
// tests/bb-town/trace.cpp records the calls instead, for checking. All of
// them include this file, so a definition that does not match its
// declaration does not compile.
//
// They are the only names the halves share: hence the prefix. Everything
// else in each is internal.
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
// Once, on the first frame, which must be the town. Vertices are six floats
// each; a shape is five numbers (first index, count, coarse first, coarse
// count, flags); a part is 24 floats (see parts.h). 1 on success; 0 if the
// renderer cannot start, and bb_error says why.
enum { BB_STREAM_MESH = 1, BB_STREAM_TRACE = 2 };
int bb_start(int w, int h, float *vertices, uint32_t *indices, unsigned *shapes, unsigned shapeCount, float *parts, unsigned fixed,
             const unsigned char *vox, float *uniforms, unsigned stages, unsigned lab);
// The world changed: three 64 x 16 x 64 RGBA tiles for the town, one for a room.
void bb_scene(const unsigned char *vox, int town);
// Before the frame's parts are posed. hidden: one byte per group number.
void bb_beginTown(float *uniforms, unsigned char *hidden, int refresh);
void bb_uiAtlas(const unsigned char *rgba, int width, int height);
// Ten int16 a quad: x, y, w, h, u, v, uw, vh, red | green << 8, blue | alpha << 8.
void bb_uiQuads(const int16_t *quads, unsigned count);
// Where this frame's button caps go: three int16 a cap, which button (0 the
// one that acts, 1 the one that goes back) and the x, y of its top left
// corner in the picture. The console draws them (bb_caps, below).
void bb_uiCaps(const int16_t *caps, unsigned count);
// Draw. times: sixteen doubles of timings back. pixels: in a single-stage
// run the picture is read back into it, top row first. 1 on success, 0 if
// the renderer has failed (bb_error says why) or the game is being stopped.
int bb_paint(float *uniforms, float *parts, unsigned count, unsigned char *hidden, int refresh, unsigned char *pixels, double *times);
// After the last frame of a scripted run. Nothing is left to wait for.
void bb_drain(unsigned char *pixels);
// Why the renderer stopped: the first thing that went wrong since bb_start,
// or null if nothing has. None of these functions ends the process; a
// failure is kept here and bb_start and bb_paint return 0 from then on.
const char *bb_error(void);
// Stop everything these functions started, at any time, whether or not
// bb_start succeeded: threads joined, everything made on the GPU deleted,
// memory given back. Afterwards it is as if none had been called, and
// bb_uiAtlas and bb_start may be called again. On the thread with the
// console's context, after bb_halt and the end of the game layer's thread.
void bb_stop(void);

// ---- What the module's entry calls in the renderer ---------------------------
// All on the console's thread, between gpu_begin and gpu_end (chirky_gpu.h).
// Where the picture goes: the console's framebuffer and the picture area in
// it, as chirky_gpu_frame gives them. Before every frame.
struct bb_place { unsigned framebuffer; int width, height, x, y, picture_width, picture_height; };
void bb_output(const struct bb_place *place);
// fresh: when the game layer has a thread of its own, draw the frame it has
// handed over, waiting for it once there has been a first one. Otherwise:
// the last finished picture again. 1 drawn, 0 nothing to draw yet, negative
// when there will be no more (bb_error says why, if the renderer failed).
int bb_draw(int fresh);
// The button caps of the picture bb_draw last drew, as bb_uiCaps took them:
// how many, and where they are. They stand until the next bb_draw.
unsigned bb_caps(const int16_t **caps);
// Whoever is waiting in bb_start, bb_paint or bb_draw stops waiting, and
// nobody waits again: before the game layer's thread is joined, and when it
// has ended by itself. Any thread.
void bb_halt(void);

// ---- What the game layer calls in the module's entry -------------------------
// Button states since the last call, one byte each: 1 left, 2 right, 4 up,
// 8 down, 16 A, 32 B, 64 START. Negative: the game is being stopped.
int bb_pollControls(unsigned char *data, unsigned capacity);
// The progress record. bb_saveLoad: bytes read, 0 if none, negative if there is nowhere to keep one.
int bb_saveLoad(unsigned char *data, unsigned capacity);
int bb_saveStore(const unsigned char *data, unsigned n);
int bb_soundStart(const char *pak, const char *tape);
// wave: 0 sine, 1 triangle, 2 square, 3 sawtooth.
void bb_soundTone(float freq, float length, float volume, float delay, int wave);
void bb_soundClip(unsigned first, unsigned frames, unsigned rate, float gain);
void bb_soundStop(void);
void bb_soundAdvance(double seconds);
int bb_soundState(unsigned *gaps);
#ifdef __cplusplus
}
#endif
