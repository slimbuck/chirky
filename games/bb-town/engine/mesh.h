struct Pt {
  V p, n;
};
struct Object {
  float m[16];
  F4 color;
  float wind, fx, group, mesh;
};
#include "book.h"
#include "lettering.h"
enum MeshFlags { SoftEdge = 1, Leaf = 2, DoubleSided = 4 };
struct Shape {
  unsigned flags;
  vector<Pt> points;
  vector<uint16_t> ix, coarse;
  // The mesh topology never animates. Keep both winding orders,
  // including reversed copies for double-sided face components.
  vector<uint16_t> order[2], reduced[2];
  vector<Pt> lowPoints;
  void precompute() {
    for (int reverse = 0; reverse < 2; ++reverse) {
      auto append = [&](const vector<uint16_t> &v, int flip) {
        auto &dst = order[reverse];
        for (size_t i = 0; i < v.size(); i += 3) {
          dst.push_back(v[i]);
          dst.push_back(v[i + 1 + flip]);
          dst.push_back(v[i + 2 - flip]);
        }
      };
      for (auto src : {&ix, &coarse}) {
        append(*src, reverse);
        if (flags & DoubleSided)
          append(*src, !reverse);
      }
      // A single compact local vertex table for shadow/low detail only.
      // Keep original vertex and triangle order, including reversed sheets.
      auto &in=order[reverse];
      int first=ix.size()*((flags&DoubleSided)?2:1);
      vector<int> remap(points.size(),-1);
      int n=0;
      for(int j=first;j<int(in.size());j++){
        auto id=in[j];
        if(remap[id]<0){
          remap[id]=n++;
          if(!reverse)lowPoints.push_back(points[id]);
        }
      }
      if(reverse){
        // Reverse winding uses the identical point array.
        n=0;fill(remap.begin(),remap.end(),-1);
        for(int j=first;j<int(in.size());j++){
          auto id=order[0][j];if(remap[id]<0)remap[id]=n++;
        }
      }
      for(int j=first;j<int(in.size());j++)reduced[reverse].push_back(remap[in[j]]);
    }
  }
};
vector<Shape> shapes;
// Mesa VC4 expands half attributes on the CPU. Keep these native.
struct Vertex {
  V p;
  float wind;
  float n[4], col[4], opt[4];
  Vertex(V pos, float w, V normal, float bend, const F4 &c, const F4 &o) : p(pos), wind(w) {
    n[0] = normal.x;
    n[1] = normal.y;
    n[2] = normal.z;
    n[3] = bend;
    for (int i = 0; i < 4; i++) {
      col[i] = c[i];
      opt[i] = o[i];
    }
  }
};
// Live bodies need the lid rim and two palette coordinates. Keep full
// floating-point precision. The separate mouth stream retains all 16 floats.
struct BodyVertex {
  V p;
  float fx;
  V n;
  float rim, col, row;
  BodyVertex(V pos,float,V normal,float,const F4 &code,const F4 &opt)
    :p(pos),fx(opt[0]),n(normal),rim(opt[2]),col(code[0]),row(code[1]){}
};
static_assert(sizeof(BodyVertex)==40);
template<class T>
void buildObject(const Object &o, vector<T> &out,const F4 &code,bool reduced) {
  const float *m = o.m;
  V i = read3(m), j = read3(m + 4), k = read3(m + 8), org = read3(m + 12);
  V I = i * (1 / max(i.dot(i), 1e-20f)), J = j * (1 / max(j.dot(j), 1e-20f)),
    K = k * (1 / max(k.dot(k), 1e-20f));
  float a = m[3], b = m[7], c = m[11], d = m[15];
  V h = {}, v = {}, front = {};
  if (o.fx == 7) {
    h = {cosf(a), 0, -sinf(a)};
    v = {-sinf(a) * sinf(b), cosf(b), -cosf(a) * sinf(b)};
    front = h.cross(v);
  }
  auto &shape=shapes[int(o.mesh)];
  for (auto pt : reduced?shape.lowPoints:shape.points) {
    V p = pt.p, n = pt.n;
    float x = p.x, y = p.y, rim = 0;
    F4 opt = {o.fx, o.wind, 0, 0};
    switch (int(o.fx)) {
    case -2: {
      int glyph=int(o.color[3]);
      opt={(32*(glyph%8)+16+32*x)/256.f,(64*(glyph/8)+32-44*y)/256.f,0,0};
      break;
    }
    case 7: {
      x *= c;
      y *= c;
      n = h * x + v * y + front * sqrtf(max(0.f, 1 - x * x - y * y));
      p = n * (.5f + d);
      break;
    }
    case 8:
    case 9: {
      float side = o.fx == 8 ? 1.f : -1.f, ang = (x - .5f) * 3.141593f, span = cosf(ang);
      x = sinf(ang);
      float edge = asinf(clamp(a + b * x + c * x * x, -.9999f, .9999f));
      float lat = edge + (side * 1.5707963f - edge) * y;
      n = {x, span * sinf(lat), span * cosf(lat)};
      rim = fabsf(lat - edge);
      float lip = expf(-rim * rim * 190);
      p = {x * .505f, n.y * .505f, n.z * (.5f + .038f * lip)};
      n = (n + V{0, cosf(lat), -sinf(lat)} * (side * lip * .18f)).norm();
      opt[2] = rim;
      break;
    }
    case 10: {
      float phi = x * 3.141593f;
      x = -cosf(phi);
      float rad = powf(max(0.f, sinf(phi)), .68f) * (1 - .22f * x);
      float z = a + (b - a) * (.5f + .5f * x) + c * (1 - x * x), s = .5f * (b - a) - 2 * c * x;
      V tangent = V{d * .147f, s, -.015f * x}.norm(), up = V{-d * s, .147f, 0}.norm(),
        fr = tangent.cross(up) * d;
      n = (up * y + fr * p.z + tangent * (x * .34f)).norm();
      p = V{d * .147f * x, z, -.009f * x * x} + (up * (.034f * y) + fr * (.037f * p.z)) * rad;
      break;
    }
    case -1: {
      float r = x * x, curve = c * (1.28f * r - .28f * r * r) + d * x;
      p = {x * a, b * y + curve,
           .011f + .017f * clamp((.155f - a) * 14, 0.f, 1.f) + .007f * (1 - r) + .003f * y * y};
      n = V{x * .13f, -.12f * y, 1}.norm();
      opt = {x, y, a, b};
      break;
    }
    case 11:
    case 12:
      // Silver plate (shaded again by silver.h). A very shallow crown keeps
      // broad plates from acting like flat mirrors.
      n = (n + p * .66f).norm();
      break;
    case 13:
    case 14:
      // Sculpted silver stores cavity shading in the normal's length.
      opt[2] = sqrtf(n.dot(n));
      break;
    }
    out.push_back({org + i * p.x + j * p.y + k * p.z, o.wind, (I * n.x + J * n.y + K * n.z).norm(),
                   p.y + .72f, code, opt});
  }
}
struct Clip {
  F4 planes[6];
  void init(float *m) {
    for (int k = 0; k < 6; k++)
      for (int j = 0; j < 4; j++)
        planes[k][j] = (k == 5 ? 0.f : m[j * 4 + 3]) + (k % 2 ? 1 : -1) * m[j * 4 + k / 2];
  }
  bool accept(const Object &o) {
    const float *m = o.m;
    V p = read3(m + 12);
    float scale = (o.fx >= 7 || o.fx < 0) ? .75f : .501f;
    for (auto a : planes) {
      V n = {a[0], a[1], a[2]};
      float dist = n.dot(p) + a[3];
      if (dist >= 0)
        continue;
      float e =
          scale * (fabsf(n.dot(read3(m))) + fabsf(n.dot(read3(m + 4))) + fabsf(n.dot(read3(m + 8))));
      if (dist + e + fabsf(o.wind) * (1.7f * fabsf(n.x) + .51f * fabsf(n.z)) + .0001f < 0)
        return false;
    }
    return true;
  }
};
Clip viewClip, shadowClip;
#include "walls.h"
#include "footprint.h"
struct Segment {
  Object obj;
  unsigned first, n, low, nLow;
  unsigned char mask;
  F4 code{};
  Footprint footprint{};
  unsigned cell=0;
  float radius=0;
};
// Live chunks stay small enough for a helper thread to build one each.
constexpr unsigned liveLimit = 6144;
// Set with two frames in flight: an in-place update would wait for every
// queued job that still reads the buffer, so take fresh storage instead.
static bool orphanStorage;
struct Storage {
  size_t capacity = 0;
  void write(GLenum target, GLuint name, size_t bytes, const void *data) {
    glBindBuffer(target, name);
    if (orphanStorage) {
      glBufferData(target, bytes, data, GL_STREAM_DRAW);
      return;
    }
    if (bytes >= capacity) {
      // Leave slack so VC4 can update in place and avoid a whole-buffer discard.
      capacity = (bytes + 16384) & ~size_t(16383);
      glBufferData(target, capacity, nullptr, GL_STREAM_DRAW);
    }
    glBufferSubData(target, 0, bytes, data);
  }
};
struct IndexList {
  Storage storage;
  vector<uint16_t> list;
  GLuint buf = 0;
  bool dirty = true;
  void upload() {
    if (!buf)
      glGenBuffers(1, &buf);
    if (!dirty)
      return;
    storage.write(GL_ELEMENT_ARRAY_BUFFER, buf, list.size()*2, list.data());
    dirty = false;
  }
};
#include "blockers.h"
#include "receivers.h"
#include "shadow-mask.h"
#include "visible.h"
bool hiddenChanged;
// Rooms and the cave are a few hundred parts and arrive as live ones. The
// town's resident scenery is then left out of the camera and the shadows.
static bool sceneryOn = true, sceneryChanged = false, sceneAsked = false;
// The same choice as the GL thread's frame sees it, a frame or two later.
static bool sceneScenery = true;
void applyScene();
#include "scenery-shadow.h"
#include "packets.h"
#include "cells.h"
// Optional per-frame CPU diagnostics. Selection finishes before submission.
struct CpuTrace {
  bool enabled = false;
  double select, prepared, joined, queued;
  double expand, camera, shadow, projected, vbo, ibo;
  size_t vertices, bytes, indices;
};
static CpuTrace cpu;
struct Chunk {
  double selectMs=0, cameraMs=0, shadowMs=0, projectMs=0;
  vector<SunStrip> projected;
  vector<uint16_t> previousCamera;
  void filterCamera(){
    if(!fixedMesh){
      filter<false>(camera.list);
      return;
    }
    // Camera motion invalidates the tests, but often leaves a whole
    // chunk's ordered index stream identical to the buffer on the GPU.
    previousCamera.swap(camera.list);
    filter<false>(camera.list);
    if(camera.list==previousCamera)camera.dirty=false;
  }
  vector<FacePacket> lists[2];
  vector<Cell> bins;
  GridCentre marked;
  float oldFocus[4] = {};
  float oldVP[16] = {};
  V oldSun = {};
  vector<Facing> planes;
  vector<V> positions;
  bool fixedMesh = false;
  vector<Segment> seg;
  vector<uint16_t> sunIndex;
  vector<uint16_t> all;
  vector<Vertex> verts;
  vector<BodyVertex> live;
  bool compactBody=false;
  Storage storage;
  GLuint vbo = 0, shadowVbo = 0;
  int stride = sizeof(Vertex);
  unsigned capacity=0;
  uint64_t potential[1024]{};
  IndexList camera, shadow, metal;
  void reset() {
    metal.list.clear();
    capacity=0;
    selectMs=cameraMs=shadowMs=projectMs=0;
    seg.clear();
    verts.clear();
    live.clear();
    all.clear();
    camera.dirty = shadow.dirty = true;
  }
  // A block starts as transforms and palette codes only. Visibility
  // workers build its vertices, faces and welded depth stream on demand.
  struct Recipe { Object obj; F4 code; };
  vector<Recipe> source;
  unsigned sourceVertices=0;
  bool generated=false;
  unsigned unused=0;
  void buildPage() {
    verts.reserve(sourceVertices);
    seg.reserve(source.size());
    for (auto &item : source) append(item.obj,true,&item.code);
    upload(true);
    generated=true;
  }
  Page page;
  Cell bounds{};
  bool paged = false, asleep = false;
  vector<float> packed;
  vector<F4> packedDepth;
  size_t pageBytes() const {
    return packed.size()*sizeof(float) + packedDepth.size()*sizeof(F4);
  }
  void resident(bool needed, size_t &budget) {
    const float distance = page.distance(u[380],u[382]);
    if (page.expire(needed, distance) && vbo) {
      glDeleteBuffers(1, &vbo);
      if (shadowVbo) glDeleteBuffers(1, &shadowVbo);
      vbo = shadowVbo = 0;
      // A returning page can produce the same list as its last visit.
      // Clear the CPU copy too, so filterCamera cannot suppress re-upload.
      for (IndexList *idx : {&camera, &shadow}) {
        if (idx->buf) glDeleteBuffers(1, &idx->buf);
        *idx = {};
      }
      streaming.geometry.drop(pageBytes());
    }
    // CPU work is needed for culling even when it produces no draw.
    // A shadow-only block wakes on every shadow rebuild. Do not let the
    // shorter GPU lifetime force its expansion again on every rebuild.
    if (!asleep || distance < 36) unused=0;
    else if (unused<240) ++unused;
    if (unused==240 && !packed.empty()) {
      // Workers keep stable Chunk pointers, not pointers into its data.
      Chunk empty;
      empty.page=page;
      empty.bounds=bounds;
      empty.source.swap(source);
      empty.sourceVertices=sourceVertices;
      empty.fixedMesh=empty.paged=empty.asleep=true;
      *this=std::move(empty);
    }
    if (packed.empty() || vbo || (!needed && (distance > 20 || pageBytes() > budget))) return;
    vbo = buffer(GL_ARRAY_BUFFER, packed.data(), packed.size()*sizeof(float));
    if (!packedDepth.empty())
      shadowVbo = buffer(GL_ARRAY_BUFFER, packedDepth.data(), packedDepth.size()*sizeof(F4));
    streaming.geometry.load(pageBytes());
    budget -= min(budget,pageBytes());
  }
  void upload(bool fixed) {
    if (!vbo && !paged)
      glGenBuffers(1, &vbo);
    if (!fixed) {
      stride = compactBody ? sizeof(BodyVertex) : sizeof(Vertex);
      if (compactBody) storage.write(GL_ARRAY_BUFFER, vbo, live.size()*stride, live.data());
      else storage.write(GL_ARRAY_BUFFER, vbo, verts.size()*stride, verts.data());
      return;
    }
    if (!paged) glBindBuffer(GL_ARRAY_BUFFER, vbo);
    // Scenery stores two floats for material. Mouths and eyelids keep
    // every attribute in the regular stream.
    bool lean = !verts.empty();
    for (const auto &s : seg) {
      if (!lean) break;
      if (s.obj.fx < 0 || s.obj.fx == 8 || s.obj.fx == 9) lean = false;
    }
    if (lean) {
      bool wind = verts.front().wind != 0;
      bool road=seg.front().obj.fx==2 || seg.front().obj.fx==3;
      stride = road ? 24 : wind ? 40 : 32;
      vector<float> stream;
      stream.reserve(verts.size() * (stride / sizeof(float)));
      for (const auto &v : verts) {
        CHECK((v.wind != 0) == wind);
        if(road){
          // All terrain in this scene consists of aligned box faces.
          // Store two normal codes and one material ramp coordinate.
          float x=v.n[2]<0?1:v.n[0], y=v.n[2]<0?1:v.n[1];
          stream.insert(stream.end(),{v.p.x,v.p.y,v.p.z,v.col[1],
                         (x*127+128)/255.f,(y*127+128)/255.f});
          continue;
        }
        // Wind uses both W lanes, otherwise reuse them for palette UVs.
        stream.insert(stream.end(), {v.p.x,v.p.y,v.p.z,wind ? v.wind : v.col[0],
                                    v.n[0],v.n[1],v.n[2],wind ? v.n[3] : v.col[1]});
        if (wind) stream.insert(stream.end(), {v.col[0],v.col[1]});
      }
      if (paged) packed.swap(stream);
      else glBufferData(GL_ARRAY_BUFFER, stream.size()*sizeof(float), stream.data(), GL_STATIC_DRAW);
      if (!paged) fprintf(stderr,"Scenery %zu vertices, stride %d\n",verts.size(),stride);
    } else {
      CHECK(!paged);
      glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(Vertex), verts.data(), GL_STATIC_DRAW);
    }
    // Precompute triangle planes when we first upload the static town.
    {
      fixedMesh = true;
      map<pair<int,int>,size_t> lookup;
      for(auto &s:seg){
        const float *m=s.obj.m;
        auto key=make_pair(int(floorf(m[12]/4)),int(floorf(m[14]/4)));
        auto result=lookup.emplace(key,bins.size());
        if(result.second)bins.emplace_back();
        s.cell=result.first->second;
        bins[s.cell].add(s.obj);
        V x=read3(m),y=read3(m+4),z=read3(m+8);
        s.radius=sqrtf(max({x.dot(x),y.dot(y),z.dot(z)}));
      }
      for(auto &bank:lists)bank.resize(seg.size());
      // Fixed geometry needs only positions during shadow projection.
      if(!verts.empty() && !verts.front().wind){
        vector<F4> pos;pos.reserve(verts.size());
        // Merge vertices at hard seams for depth only. The camera still
        // sees each authored colour, normal, material and winding.
        map<array<float,3>,uint16_t> unique;
        for(auto &v:verts){
          auto result=unique.emplace(array<float,3>{v.p.x,v.p.y,v.p.z},pos.size());
          if(result.second)pos.push_back({v.p.x,v.p.y,v.p.z,0});
          sunIndex.push_back(result.first->second);
        }
        if (paged) packedDepth.swap(pos);
        else shadowVbo=buffer(GL_ARRAY_BUFFER,pos.data(),pos.size()*sizeof(F4));
      }
      if (!verts.empty() && verts.front().wind == 0) {
        positions.reserve(verts.size());
        for (auto &v : verts)
          positions.push_back(v.p);
      }
      planes.reserve(all.size() / 3);
      for (unsigned i = 0; i < all.size(); i += 3) {
        const auto &a = verts[all[i]];
        const auto &b = verts[all[i + 1]];
        const auto &c = verts[all[i + 2]];
        Facing p = makePlane(a, b, c);
        if (a.wind) {
          auto q = makePlane(b, c, a), r = makePlane(c, a, b);
          if (q.angle + .006f * q.error < p.angle + .006f * p.error)
            p = q;
          if (r.angle + .006f * r.error < p.angle + .006f * p.error)
            p = r;
        }
        planes.push_back(p);
      }
      vector<Vertex>().swap(verts);
    }
  }
  void append(const Object &o,bool stable,const F4 *code=nullptr) {
    auto &shape = shapes[int(o.mesh)];
    seg.push_back({o, (unsigned)all.size(), (unsigned)shape.ix.size(),
                   unsigned(all.size() + shape.ix.size()), unsigned(shape.coarse.size()), 0});
    capacity+=shape.points.size();
    seg.back().code=code ? *code : book.encode(o,stable);
    // Live parts are expanded only once they are known to be drawn.
    if(!stable)return;
    expand(seg.back(),false);
    {
      V lo={1e6f,1e6f,1e6f}, hi=lo*(-1);
      for(unsigned j=capacity-shape.points.size();j<capacity;j++){
        auto &v=verts[j];
        float x=fabsf(v.wind*v.n[3])*1.39f,z=fabsf(v.wind)*.51f;
        lo={min(lo.x,v.p.x-x),min(lo.y,v.p.y),min(lo.z,v.p.z-z)};
        hi={max(hi.x,v.p.x+x),max(hi.y,v.p.y),max(hi.z,v.p.z+z)};
      }
      seg.back().footprint.set((lo+hi)*.5f,(hi-lo)*.5f);
    }
  }
  void expand(Segment &part,bool reduced,bool fullOnly=false){
    auto &o=part.obj;
    auto &shape=shapes[int(o.mesh)];
    part.first=all.size();
    part.low=part.first+(reduced?0:part.n);
    unsigned start = compactBody?live.size():verts.size();
    bool sheet = shape.flags & DoubleSided;
    bool reverse = read3(o.m).cross(read3(o.m + 4)).dot(read3(o.m + 8)) < 0;
    reverse ^= (o.fx == 7 || o.fx == 9);
    if (sheet) {
      part.n *= 2;
      if(!reduced)part.low+=shape.ix.size();
      part.nLow *= 2;
    }
    // The only per-frame index adjustment is the local base vertex.
    const auto &src = reduced?shape.reduced[reverse]:shape.order[reverse];
    const auto old = all.size();
    const size_t size=fullOnly?part.n:src.size();
    all.resize(old + size);
    auto *dst = all.data() + old;
    for (size_t j = 0; j < size; j++)
      dst[j] = start + src[j];
    if(compactBody)buildObject(o,live,part.code,reduced);
    else buildObject(o,verts,part.code,reduced);
  }
  void select(unsigned char *hidden) {
    double t0 = !fixedMesh && cpu.enabled ? ms() : 0;
    float sy = sinf(u[383]), cy = cosf(u[383]);
    bool sameView = fixedMesh && !memcmp(u, oldVP, sizeof oldVP) &&
                    !memcmp(oldFocus, u + 380, sizeof oldFocus) && !hiddenChanged;
    const bool cached = fixedMesh && sceneryShadow.pending == ShadowPlan::Reuse;
    if (paged) {
      // Skip all segment work for a page outside both passes, even if
      // its buffers are still warm. Rebuild lists on the first frame back.
      if (!sceneryOn || (!bounds.intersects(viewClip) && (cached || !bounds.intersects(shadowClip)))) {
        asleep = true;
        return;
      }
      if (packed.empty()) buildPage();
      if (asleep) {
        sameView = asleep = false;
        camera.dirty = shadow.dirty = true;
      }
    }
    if (marked != selectionGrid.plan.visible) { marked = selectionGrid.plan.visible; sameView = false; }
    if(cached && sameView)return;
    if(!sameView)memset(potential,0,sizeof potential);
    bool receiverChanged = false;
    V light = read3(u + 52), turn = light - oldSun;
    memcpy(oldFocus, u + 380, sizeof oldFocus);
    V relative = read3(u + 48) - read3(u + 380);
    float length = sqrtf(relative.dot(relative));
    for(auto &bin:bins){
      bin.camera=!sameView && bin.intersects(viewClip);
      bin.shadow=bin.intersects(shadowClip);
    }
    for (auto &s : seg) {
      auto &o = s.obj;
      const Cell *bin=bins.empty()?nullptr:&bins[s.cell];
      if(bin && (!bin->shadow || cached) && !bin->camera && (!sameView||!(s.mask&1))){
        receiverChanged |= bool(s.mask&16);
        camera.dirty |= bool(s.mask&5);
        shadow.dirty |= bool(s.mask&10);
        s.mask=0;
        continue;
      }
      // Match Buttonbrook's original distance/side rejection before tighter box tests.
      V x = read3(o.m), y = read3(o.m + 4), z = read3(o.m + 8);
      float r = bin?s.radius:sqrtf(max({x.dot(x), y.dot(y), z.dot(z)}));
      float dx = o.m[12] - u[380], dz = o.m[14] - u[382];
      float d = dx * sy + dz * cy;
      bool broad = (sceneryOn || !fixedMesh) &&
                   (r >= 7 || (d <= length + r + 2 && d >= -45 &&
                               fabsf(dx * cy - dz * sy) <= max(23.f, (length - d) * .36f * W / H) + r));
      bool cam = sameView
                     ? (s.mask & 1)
                     : broad && (!bin||bin->camera) && !hidden[int(o.group)] && viewClip.accept(o) &&
                           !behindWall(read3(o.m + 12), r * (o.fx >= 7 || o.fx < 0 ? 1.35f : .87f) +
                                                            fabsf(o.wind) * 2 + .02f);
      if(cam && !sameView){
        if(!fixedMesh){
          // Live patches, articulated bodies, particles and vehicles.
          float size=(o.fx>=7 || o.fx<0) ? 1.4f : .91f;
          float m=r*size+2.f*fabsf(o.wind)+.01f;
          s.footprint.set(read3(o.m+12),{m,m,m});
        }
        s.footprint.mark(potential,marked);
      }
      bool sun = !cached && broad && (!bin||bin->shadow) && o.fx != 1 && o.fx != 6 && shadowClip.accept(o) && !sunBlocked(o, r);
      bool reaches = sun && receivers.needed(o, r);
      // Keep the broad test for the face update schedule. The finer
      // mask determines which casters actually need an index range.
      bool used = reaches && shadowMask.needed(o,r);
      unsigned flags = shapes[int(o.mesh)].flags;
      bool lod = sameView ? (s.mask & 4)
                          : cam && r * 330.f < ((flags & SoftEdge) ? 19.f
                                                : (flags & Leaf)   ? 28.f
                                                                   : 6.f) *
                                                   (length - d);
      bool caster = sun && r < ((flags & SoftEdge) ? 4.f : (flags & Leaf) ? 2.7f : 1.65f);
      unsigned next = cam + sun * 2 + lod * 4 + caster * 8 + used * 16;
      receiverChanged |= bool((s.mask ^ next) & 16);
      camera.dirty |= bool((s.mask ^ next) & 5);
      shadow.dirty |= bool((s.mask ^ next) & 10);
      s.mask = next;
      // The shadow mask can reject a potential caster after the
      // receiver test. Expand only the LODs that have a draw consumer.
      if(!fixedMesh && (cam || used)){
        bool full=(cam && !lod) || (used && !caster);
        bool low=(cam && lod) || (used && caster);
        expand(s,!full,!low);
      }
    }
    const bool measure = !fixedMesh && cpu.enabled;
    double mark = measure ? ms() : 0;
    if (memcmp(oldVP, u, sizeof oldVP) != 0) {
      camera.dirty = true;
      memcpy(oldVP, u, sizeof oldVP);
    }
    if (cached) {
      if (camera.dirty) filterCamera();
      return;
    }
    // The angular guard in makePlane covers the small change in
    // sun direction between index-list updates. Live meshes render every frame.
    if (turn.dot(turn) > 0.000016f || shadow.dirty) {
      oldSun = light;
      shadow.dirty = true;
    }
    if (camera.dirty) filterCamera();
    if (measure) {
      double now = ms();
      cameraMs = now - mark;
      selectMs = mark - t0;
      mark = now;
    }
    // Changing the receiver mask must not change the direction used to
    // filter backfaces. Preserve the original angular update schedule.
    shadow.dirty |= receiverChanged;
    if (shadow.dirty)
      filter<true>(shadow.list);
    if (measure) shadowMs = ms() - mark;
  }
  template <bool sun> void filter(vector<uint16_t> &dst) {
    V eye = read3(u + 48), v = sun ? oldSun : eye;
    dst.clear();
    // Silver is shaded again from exactly the triangles the camera keeps.
    const bool silverRuns = !sun && !fixedMesh;
    long silverFrom = -1;
    auto closeSilver = [&] {
      if (silverFrom >= 0) metal.list.insert(metal.list.end(), dst.begin() + silverFrom, dst.end());
      silverFrom = -1;
    };
    if (silverRuns) metal.list.clear();
    const bool samples = sun && !fixedMesh;
    if (samples) {
      size_t n = compactBody ? live.size() : verts.size();
      double start = cpu.enabled ? ms() : 0;
      projected.resize(n);
      for (size_t i = 0; i < n; ++i)
        projected[i].project(compactBody ? live[i].p : verts[i].p);
      if(cpu.enabled) projectMs = ms()-start;
    }
    for (auto &s : seg)
      if (s.mask & (sun ? 16 : 1)) {
        if (silverRuns) {
          closeSilver();
          if (s.obj.fx >= 11) silverFrom = dst.size();
        }
        bool coarse = s.mask & (sun ? 8 : 4);
        unsigned first = coarse ? s.low : s.first;
        const uint16_t *src = all.data() + first;
        unsigned count = coarse ? s.nLow : s.n;
        if (!fixedMesh && s.obj.wind != 0) {
          dst.insert(dst.end(), src, src + count);
          continue;
        }
        auto m = s.obj.m;
        V delta = eye - read3(m + 12);
        float dist = sun ? 1.f
                         : sqrtf(delta.dot(delta)) +
                               .87f * sqrtf(max({read3(m).dot(read3(m)), read3(m + 4).dot(read3(m + 4)),
                                                 read3(m + 8).dot(read3(m + 8))})) +
                               .25f;
        float e = sun ? .10f * 44.f / shadowSize : dist * .14f / 330.f;
        float scale = dist * e;
        if (!fixedMesh) {
          for (unsigned j = 0; j < count; j += 3) {
            if (samples && projected[src[j]].empty(projected[src[j+1]], projected[src[j+2]]))
              continue;
            auto position=[&](int i){return compactBody?live[src[i]].p:verts[src[i]].p;};
            V a=position(j), b=position(j+1), c=position(j+2);
            V n = (b - a).cross(c - a);
            float bound = fabsf((b - a).x) + fabsf((b - a).y) + fabsf((b - a).z) + fabsf((c - a).x) +
                          fabsf((c - a).y) + fabsf((c - a).z);
            if (n.dot(sun ? v : v - a) < -(scale * (bound + e) + 1.e-5f))
              continue;
            dst.push_back(src[j]);
            dst.push_back(src[j + 1]);
            dst.push_back(src[j + 2]);
          }
          continue;
        }
        if(count>=48){
          FacePacket &cache=lists[sun][&s-seg.data()];
          auto &stable=cache.indices;
          auto append=[&](vector<uint16_t> &out,unsigned j){
            for(unsigned k=j;k<j+3;k++)
              out.push_back(sun && !sunIndex.empty()?sunIndex[src[k]]:src[k]);
          };
          if(!cache.contains(first,v)){
            cache.center=v;
            cache.radius=sun?.025f:.65f;
            cache.start=first;
            stable.clear();
            cache.edges.clear();
            // Distance and the nonnegative tolerance grow monotonically.
            // Re-evaluate any triangle that might cross the threshold.
            float lo=sun?1.f:max(0.f,dist-cache.radius);
            float hi=sun?1.f:dist+cache.radius;
            for(unsigned j=0;j<count;j+=3){
              if(src[j]==src[j+1])continue;
              const Facing &p=planes[(first+j)/3];
              auto guard=[&](float t){
                float h=sun?e:t*.14f/330.f;
                return p.angle*t+t*h*(p.error+h)+1.e-5f;
              };
              float d=p.n.dot(v)-(sun?0.f:p.plane);
              float variation=(cache.radius+.0001f)*sqrtf(p.n.dot(p.n))+1.e-5f;
              if(d+variation < -guard(hi))continue;
              if(d-variation >= -guard(lo))append(stable,j);
              else cache.edges.push_back({unsigned(stable.size()),j});
            }
          }
          // Interleave fixed runs and edge cases in original draw order.
          unsigned cursor=0;
          for(const auto &test:cache.edges){
            if(cursor<test.prefix)
              dst.insert(dst.end(),stable.begin()+cursor,stable.begin()+test.prefix);
            cursor=test.prefix;
            const Facing &p=planes[(first+test.offset)/3];
            float d=p.n.dot(v)-(sun?0.f:p.plane);
            if(d>=-(p.angle*dist+scale*(p.error+e)+1.e-5f))append(dst,test.offset);
          }
          if(cursor<stable.size())dst.insert(dst.end(),stable.begin()+cursor,stable.end());
          continue;
        }
        const Facing *p = planes.data() + first / 3;
        for (unsigned j = 0; j < count; j += 3, p++) {
          // Reject only strictly back-facing triangles. Account for moving
          // leaves, rounding to the raster grid and changes in the sun angle.
          if(src[j]==src[j+1]) continue;
          float d = p->n.dot(v) - (sun ? 0 : p->plane);
          if (d < -(p->angle * dist + scale * (p->error + e) + 1.e-5f))
            continue;
          if (sun && !sunIndex.empty()){
            dst.push_back(sunIndex[src[j]]);
            dst.push_back(sunIndex[src[j+1]]);
            dst.push_back(sunIndex[src[j+2]]);
          } else {
            dst.push_back(src[j]);dst.push_back(src[j+1]);dst.push_back(src[j+2]);
          }
        }
      }
    if (silverRuns) {
      closeSilver();
      metal.dirty = true;
    }
  }
};
struct Pool {
  vector<Chunk> chunks;
  unsigned used = 0;
  void append(const Object &o,bool stable) {
    unsigned limit = stable ? 32000 : liveLimit;
    if (!used || chunks[used - 1].capacity + shapes[int(o.mesh)].points.size() > limit) {
      if (used == chunks.size())
        chunks.emplace_back();
      chunks[used++].reset();
    }
    chunks[used - 1].append(o,stable);
  }
};
enum Family { Body, Ground, Water, Lips, Foliage, Enamel, FamilyCount };
Pool pools[2][FamilyCount];
void prepare(Object *obs, int count, bool fixed) {
  if(!fixed){book.live.clear();book.liveLids=0;}
  auto P = pools[fixed];
  for (int f = 0; f < FamilyCount; f++)
    P[f].used = 0;
  for (int k = 0; k < count; k++) {
    auto &o = obs[k];
    CHECK(o.mesh >= 0 && o.mesh < shapes.size() && o.group >= 0 && o.group < 4096);
    if (!fixed && !viewClip.accept(o) && !shadowClip.accept(o))
      continue;
    int f = o.wind != 0              ? Foliage
            : o.fx == -2             ? Enamel
            : o.fx == -1             ? Lips
            : o.fx == 2 || o.fx == 3 ? Ground
            : o.fx == 1              ? Water
                                     : Body;
    P[f].append(o,fixed);
    if(!fixed && f==Body)P[f].chunks[P[f].used-1].compactBody=true;
  }
  if (fixed)
    for (int f = 0; f < FamilyCount; f++)
      for (unsigned j = 0; j < P[f].used; j++)
        P[f].chunks[j].upload(true);
}
void setupGeometry(float *pts, uint32_t *indices, unsigned *desc, int n, Object *objects, int count) {
  for (int i = 0; i < n; i++) {
    shapes.emplace_back();
    auto &s = shapes.back();
    s.flags = desc[5 * i + 4];
    auto first = indices + desc[5 * i], end = first + desc[5 * i + 1];
    auto bounds = minmax_element(first, end);
    for (auto p = *bounds.first; p <= *bounds.second; p++)
      s.points.push_back({read3(pts + p * 6), read3(pts + p * 6 + 3)});
    for (auto p = first; p < end; p++)
      s.ix.push_back(*p - *bounds.first);
    auto low = indices + desc[5 * i + 2];
    auto lowEnd = low + desc[5 * i + 3];
    // Most reduced meshes share the original vertices. A separate proxy
    // (the closed box for bevelled parts) has its own contiguous range.
    auto range = minmax_element(low, lowEnd);
    unsigned base = *bounds.first, offset = 0;
    if (low != lowEnd && (*range.first < base || *range.second > *bounds.second)) {
      base = *range.first;
      offset = s.points.size();
      for (auto p = base; p <= *range.second; p++)
        s.points.push_back({read3(pts + p * 6), read3(pts + p * 6 + 3)});
    }
    for (auto p = low; p < lowEnd; ++p)
      s.coarse.push_back(offset + (*p - base));
    s.precompute();
  }
  for (int j = 0; j < count; j++) {
    auto &o = objects[j];
    if ((shapes[int(o.mesh)].flags & SoftEdge) && !o.wind && fabsf(o.m[0]) > 6 && fabsf(o.m[5]) > 4 &&
        fabsf(o.m[10]) > 5)
      houses.push_back(o);
  }
  if (streaming.mesh) {
    // The base landscape, water and distant silhouettes stay resident.
    // Sort detail into spatial pages, preserving author order within a page.
    using Key = pair<int,int>;
    map<Key,vector<Object>> tiles;
    vector<Object> base;
    for (int k=0;k<count;k++) {
      auto &o = objects[k];
      CHECK(o.mesh >= 0 && o.mesh < shapes.size() && o.group >= 0 && o.group < 4096);
      const float *m = o.m;
      if (o.fx == 1 || o.fx == 2 || o.fx == 3 || o.fx < 0 || o.fx == 8 || o.fx == 9 ||
          read3(m).dot(read3(m)) >= 49 || read3(m+4).dot(read3(m+4)) >= 49 ||
          read3(m+8).dot(read3(m+8)) >= 49) base.push_back(o);
      else tiles[{int(floorf(m[12]/16)),int(floorf(m[14]/16))}].push_back(o);
    }
    prepare(base.data(),base.size(),true);
    size_t total=0;
    for (const auto &tile : tiles) {
      for (int f : {Body,Foliage}) {
        auto &pool = pools[1][f];
        unsigned first = pool.used;
        for (auto &o : tile.second) {
          if ((o.wind != 0) != (f == Foliage)) continue;
          if (pool.used == first || pool.chunks.back().sourceVertices + shapes[int(o.mesh)].points.size() > 32000) {
            pool.chunks.emplace_back();
            pool.used++;
          }
          auto &c = pool.chunks.back();
          c.source.push_back({o, book.encode(o,true)});
          c.bounds.add(o);
          c.sourceVertices += shapes[int(o.mesh)].points.size();
        }
        for (unsigned i=first; i<pool.used; ++i) {
          auto &c = pool.chunks[i];
          c.page = {tile.first.first,tile.first.second};
          c.paged = c.fixedMesh = c.asleep = true;
          total += c.source.size()*sizeof(Chunk::Recipe);
        }
      }
    }
    fprintf(stderr,"Stream %zu terrain tiles, %zu KiB detail recipes\n",tiles.size(),total/1024);
  } else prepare(objects, count, true);
  error("fixed buffers");
}
#include "parallel.h"
#include "rigid.h"
struct FrameJobs {
  TownJobs work;
  TownVisibility town{work}, second{work};
  bool early=false;
  float view[384];
  unsigned char cut[4096];
};
// Made, with its two helper threads, when a frame first needs it: stop()
// (video.cpp) ends them.
static unique_ptr<FrameJobs> jobsNow;
FrameJobs &frameJobs(){
  if(!jobsNow) jobsNow.reset(new FrameJobs);
  return *jobsNow;
}
// What was hidden in the frame before.
static unsigned char hiddenBefore[4096];
void waitUpload();
void startTown(unsigned char *hidden, bool refresh) {
  waitUpload();
  cpu = {};
  cpu.enabled = getenv("BB_CPU") != nullptr;
  auto &jobs=frameJobs();

  hiddenChanged = memcmp(hiddenBefore, hidden, sizeof hiddenBefore) != 0;
  if (hiddenChanged)
    memcpy(hiddenBefore, hidden, sizeof hiddenBefore);
  selectionGrid.select(u, refresh, sceneryChanged, sceneryOn);
  hiddenChanged |= sceneryChanged;
  sceneryChanged = false;
  sceneryShadow.plan(refresh, hiddenChanged);
  viewClip.init(u);
  receivers.init(refresh);
  shadowClip.init(u + 16);
  curtains(hidden);
  buildMasks();
  shadowMask.init(refresh);
  jobs.work.reset();
  jobs.town.begin(hidden);
  jobs.second.begin(hidden);
}
// Schedule the fixed scene before the game poses the actors. Neither its
// buffers nor the actor contact uniforms can be retained by the workers.
static void beginTown(float *view,unsigned char *hidden,int refresh){
  auto &jobs=frameJobs();
  CHECK(!jobs.early);
  memcpy(jobs.view,view,sizeof jobs.view);
  memcpy(jobs.cut,hidden,sizeof jobs.cut);
  u=jobs.view;
  jobs.early=true;
  startTown(jobs.cut,refresh);
}
void selectGeometry(Object *actors, int n, unsigned char *hidden) {
  auto &jobs=frameJobs();
  CHECK(jobs.early);
  if (sceneryShadow.pending == ShadowPlan::Reuse)
    memcpy(u + 16, jobs.view + 16, 16*sizeof(float));
  if(cpu.enabled)cpu.select=ms();
  prepare(actors, n, false);
  if(cpu.enabled)cpu.prepared=ms();
  jobs.work.publish(hidden);
  jobs.work.process(hidden);
  jobs.town.joinFrame();
  jobs.second.joinFrame();
  if(cpu.enabled){
    cpu.joined=ms();
    for(auto &pool:pools[0]) for(unsigned i=0; i<pool.used; ++i) {
      auto &c=pool.chunks[i];
      cpu.expand+=c.selectMs;
      cpu.camera+=c.cameraMs;
      cpu.shadow+=c.shadowMs;
      cpu.projected+=c.projectMs;
    }
  }
  jobs.early=false;
}
struct Batch {
  GLuint vbo, ib;bool compact, fixed;
  int count, stride;
};
vector<Batch> commands[2][FamilyCount];
struct MetalBatch {
  GLuint vbo, ib;
  int count;
};
static vector<MetalBatch> metalCommands;
void uploadGeometry(bool deferPalette = false) {
  drawGrid = selectionGrid.plan;
  metalCommands.clear();
  sceneryShadow.draw = sceneryShadow.pending;
  // Only cache the contiguous fixed Body/Ground interval. A future
  // animated ground batch would interrupt that interval, so bypass it.
  rigid.dirty = hiddenChanged || pools[0][Ground].used != 0;
  if(!deferPalette)book.update();
  memset(demand.visible,0,sizeof demand.visible);
  for (auto &pass : commands)
    for (auto &v : pass)
      v.clear();
  size_t prefetch = 1024*1024;
  for (int fixed = 0; fixed < 2; fixed++)
    for (int f = 0; f < FamilyCount; f++) {
      auto &pool = pools[fixed][f];
      for (unsigned k = 0; k < pool.used; k++) {
        auto &chunk = pool.chunks[k];
        if (fixed && chunk.paged) {
          if (chunk.generated) { ++streaming.built; chunk.generated=false; }
          if (chunk.asleep) {
            if (sceneScenery) chunk.resident(false, prefetch);
            continue;
          }
          const bool needed = !chunk.camera.list.empty() ||
                              (sceneryShadow.draw != ShadowPlan::Reuse && !chunk.shadow.list.empty());
          chunk.resident(needed, prefetch);
          if (!needed) {
            chunk.camera.dirty = false;
            if (sceneryShadow.draw != ShadowPlan::Reuse) chunk.shadow.dirty = false;
            continue;
          }
        }
        for(int row=0;row<1024;row++)demand.visible[row]|=chunk.potential[row];
        if (!fixed && !(chunk.camera.list.empty() && chunk.shadow.list.empty() && chunk.metal.list.empty())) {
          double t=cpu.enabled?ms():0;
          chunk.upload(false);
          if (cpu.enabled) {
            size_t n=chunk.compactBody?chunk.live.size():chunk.verts.size();
            cpu.vbo+=ms()-t;
            cpu.vertices+=n;
            cpu.bytes+=n*chunk.stride;
          }
        }
        for (int sun = 0; sun < 2; sun++) {
          if (fixed && sun && sceneryShadow.draw == ShadowPlan::Reuse) continue;
          auto &idx = sun ? chunk.shadow : chunk.camera;
          if (idx.list.empty()) {
            // Empty chunks have no pending upload. Keeping the flag set
            // would invalidate the entire visibility cache every frame.
            idx.dirty = false;
            continue;
          }
          bool measure=cpu.enabled && idx.dirty;
          double t=measure?ms():0;
          idx.upload();
          if (measure) {
            cpu.ibo+=ms()-t;
            cpu.indices+=idx.list.size()*sizeof(uint16_t);
          }
          bool compact=sun&&f!=Foliage&&chunk.shadowVbo;
          commands[sun][f].push_back({compact?chunk.shadowVbo:chunk.vbo,idx.buf,compact,bool(fixed),int(idx.list.size()),chunk.stride});
        }
        if (!fixed && chunk.compactBody && !chunk.metal.list.empty()) {
          chunk.metal.upload();
          metalCommands.push_back({chunk.vbo, chunk.metal.buf, int(chunk.metal.list.size())});
        }
      }
    }
  if (!metalCommands.empty()) {
    // The reflection probe reads bounce light up to two cells from Pip.
    Footprint reach;
    reach.set({u[320], 1.48f+float(!volumeNow ? trailHeight(u[321]) : 0), u[321]}, {2, 2, 2});
    reach.mark(demand.visible,drawGrid.visible);
  }
}
static Target lattice;
GLuint leanProg[FamilyCount],roadProg,bodyProg;
GLuint depthProg[2], programs[FamilyCount];
// Draws the selected batches of families [first, end). fixed: 1 scenery
// only, 0 live parts only, -1 both.
int geometry(bool shadow, int fixed = -1, int first = 0, int end = FamilyCount) {
  int tris = 0;
  // The camera target is not flipped, the shadow map is.
  glFrontFace(shadow ? GL_CW : GL_CCW);
  glEnable(GL_CULL_FACE);
  attrs(shadow ? 2 : 4);
  for (int f = first; f < end; f++) {
    if (commands[shadow][f].empty())
      continue;
    GLuint prog = shadow ? depthProg[f == Foliage] : programs[f];
    GLuint bound=0;
    for (auto b : commands[shadow][f]) {
      if(fixed>=0 && b.fixed!=fixed)continue;
      GLuint next = shadow ? prog : (f==Body && b.stride==40) ? bodyProg : b.stride==24 ? roadProg : b.stride==32 ? leanProg[f] : prog;
      if (next != bound) {
        scene(next);
        if (!shadow && f==Enamel) lettering.use(next,7,"paint");
        if (!shadow && lattice.texture && next == roadProg) lattice.use(next, 7, "lattice");
        bound = next;
      }
      int count = b.count;
      glBindBuffer(GL_ARRAY_BUFFER, b.vbo);
      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, b.ib);
      int stride=b.compact ? 16 : b.stride;
      int slots=b.compact ? 1 : shadow ? 2 : (stride+15)/16;
      attrs(slots);
      for (int a=0;a<slots;a++)
        glVertexAttribPointer(a,min(4,(stride-16*a)/4),GL_FLOAT,GL_FALSE,stride,(void *)(intptr_t)(16*a));
      error("before call");
      glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_SHORT, 0);
      tris += count / 3;
    }
  }
  glDisable(GL_CULL_FACE);
  return tris;
}
static const Kept keptMesh{shapes, viewClip, shadowClip, orphanStorage, hiddenChanged, hiddenBefore, sceneryOn, sceneryChanged,
                           sceneAsked, sceneScenery, cpu, pools, commands, metalCommands, lattice, leanProg, roadProg,
                           bodyProg, depthProg, programs};
