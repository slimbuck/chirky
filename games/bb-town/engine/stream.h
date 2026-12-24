#include "../world.h"
// CPU-side sources stay available for cuts and reversals. GPU
// pages are immutable once submitted, so a refill never overwrites a buffer
// the VC4 is still using. All residency changes happen on the GL thread.
struct Residency {
  bool mesh = false, trace = false;
  unsigned frame = 0, built = 0;
  struct Stats {
    unsigned loads = 0, drops = 0;
    size_t size = 0, peak = 0;
    void load(size_t n) { loads++; size += n; peak = max(peak, size); }
    void drop(size_t n) { drops++; size -= n; }
  } geometry, lighting;
  void tick() {
    if (trace && (++frame % 120 == 0 || frame == 1)) {
      fprintf(stderr, "Stream %u built %u VBO %zu/%zu KiB +%u -%u GI %zu/%zu KiB +%u -%u\n",
        frame, built, geometry.size/1024, geometry.peak/1024, geometry.loads, geometry.drops,
        lighting.size/1024, lighting.peak/1024, lighting.loads, lighting.drops);
    }
  }
};
static Residency streaming;
static const Kept keptStreaming{streaming};

// Nearby pages survive a turn. A cold page gets a grace period before
// retirement, so a camera hovering on a boundary cannot thrash the cache.
struct Page {
  int x = 0, z = 0;
  unsigned cold = 0;
  float distance(float px, float pz) const {
    return max(fabsf(px - (16*x+8)), fabsf(pz - (16*z+8)));
  }
  bool expire(bool needed, float distance) {
    if (needed || distance < 26) cold = 0;
    else if (cold < 120) ++cold;
    return cold == 120;
  }
};

// The centre is an integer offset from the original world-space grid.
// Keep separate snapshots: selection may be one frame ahead of the GPU.
struct GridCentre {
  int x = 0, z = 0;
  static GridCentre near(float x, float z) {
    return {4*int(roundf(x*.25f)), 4*int(roundf(z*.25f))};
  }
  bool operator!=(GridCentre b) const { return x != b.x || z != b.z; }
};
struct GridPlan {
  GridCentre visible;
  bool stage = false;
};
struct GridTracker {
  GridPlan plan;
  bool ready = false;
  float lastSun[4]{}, lastFocus[4]{};
  void select(const float *view, bool refresh, bool changed, bool moving) {
    bool smooth = ready && !plan.stage && !changed;
    for (int i=0; i<4; ++i) {
      if (fabsf(lastSun[i]-view[52+i]) > .003f ||
          fabsf(lastFocus[i]-view[380+i]) > (i==3 ? .12f : .75f)) smooth = false;
      lastSun[i] = view[52+i];
      lastFocus[i] = view[380+i];
    }
    plan.stage = refresh && smooth;
    if (refresh) {
      ready = true;
    }
    // For the rolling volume the published grid can move independently
    // of the shadow refresh, including on a cut between two refreshes.
    plan.visible = moving ? GridCentre::near(view[380],view[382]) : GridCentre{};
  }
};
static GridTracker selectionGrid;
static GridPlan drawGrid;
static const Kept keptGrids{selectionGrid, drawGrid};

// Refresh six interleaved world-space stripes. Prefer frames reusing the
// static shadow map, but finish even on a continuous turn. A world row's
// stripe is independent of the current grid centre.
struct ProbeRefresh {
  static constexpr int Stripes=6;
  int next=0, age=0;
  void begin(){next=Stripes;age=0;}
  void advance(uint64_t *valid, int centreZ, bool busy) {
    if(!next)return;
    ++age;
    if(age<24-next && (busy || age < (Stripes-next)*3+2))return;
    --next;
    for(int y=0;y<16;y++) {
      int start=((next-centreZ-y)%Stripes+Stripes)%Stripes;
      for(int z=start;z<64;z+=Stripes)valid[64*y+z]=0;
    }
  }
};

// The same translation as the texture copy. Never carry a validity bit
// across a height slice, or mistake a clamped border sample for a new cell.
static void shiftValidity(uint64_t *valid,int dx,int dz) {
  uint64_t moved[1024]{};
  if(abs(dx)<64 && abs(dz)<64) {
    for(int y=0;y<16;++y)
      for(int z=max(0,-dz);z<min(64,64-dz);++z) {
        uint64_t bits=valid[64*y+z+dz];
        moved[64*y+z]=dx>=0 ? bits>>dx : bits<<-dx;
      }
  }
  memcpy(valid,moved,sizeof moved);
}
