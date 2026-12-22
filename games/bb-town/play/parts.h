// The drawing kit. A picture is a list of parts: a mesh, a colour and a
// transform each. Drawing code places parts in the space of whatever it is
// inside of, so a hand is drawn the same wherever the arm is:
//
//   at(x, y, z, turn, [&] {            // everything inside is relative
//     soft("f3c9a3", 0, .2, 0, .3, .3, .3);
//     at(0, .4, 0, 0, [&] { ball("2d2b2a", 0, 0, 0, .1, .1, .1); }, tilt);
//   });
//
// Colours are six hex digits (sRGB, as painted), a linear {r, g, b}, or one
// of the metals. While a frame is being posed (framePose) parts go straight
// into the renderer's records; while scenery is being built they are kept as
// objects and packed later.
#pragma once
#include "matrix.h"
#include "meshes.h"

namespace bb { namespace {

// What a visibility group is called: a place's id, or a number ("#12").
using Group = Text;
inline const Group noGroup = "#0";
inline Group groupNumber(int n) { return "#" + std::to_string(n); }

// A metal sets how the renderer shades the part as well as its colour.
struct Metal { Text colour; int kind; };
struct Colour {
  Vec3 c; int kind = 0;
  static double channel(int v) { static double table[256]; static bool made = false; if (!made) { for (int i = 0; i < 256; i++) table[i] = pow(i / 255.0, 2.2); made = true; } return table[v]; }
  static Vec3 hex(std::string_view s) {
    auto digit = [](char h) { return h <= '9' ? h - '0' : (h | 32) - 'a' + 10; };
    if (s.size() != 6) { fail("Colour " + Text(s)); return {0, 0, 0}; }
    return {channel(digit(s[0]) * 16 + digit(s[1])), channel(digit(s[2]) * 16 + digit(s[3])), channel(digit(s[4]) * 16 + digit(s[5]))};
  }
  Colour(const char *s) : c(hex(s)) {}
  Colour(const Text &s) : c(hex(s)) {}
  Colour(const Vec3 &linear) : c(linear) {}
  Colour(const Metal &m) : c(hex(m.colour)), kind(m.kind) {}
};
inline Vec3 rgb(const Colour &c) { return c.c; }

struct Item {
  float *m = nullptr;       // 16 floats: in the renderer's records, or its own
  int mesh = 0; Vec3 c{}; double em = 0, fx = 0, wind = 0; Group g; double r = 0;
  std::unique_ptr<Mat> own;
};

const int partLimit = 38000;
// The renderer's part records, 24 floats each: matrix, colour, emission, wind, effect, group, mesh.
inline std::vector<float> parts(partLimit * 24);
inline std::vector<Item *> batch;
inline double wind = 0;
inline Group groupID = noGroup;
inline bool framePose = false;

inline Mat rootMatrix = mat4::create();
inline Mat *root = &rootMatrix;
inline std::deque<Mat> poseStack;
inline int poseDepth = 0;
inline std::deque<Item> frameParts, builtParts;

inline std::vector<Group> groups;
inline std::unordered_map<Group, int> groupNumbers;
inline int groupIndex(const Group &g) {
  auto it = groupNumbers.find(g);
  if (it != groupNumbers.end()) return it->second;
  if (groups.size() >= 4096) { fail("Too many visibility groups"); return 0; }
  groups.push_back(g);
  return groupNumbers[g] = (int)groups.size() - 1;
}

template <class F> void atScaled(double x, double y, double z, double ry, F &&fn, double rx, double rz, const Vec3 *s) {
  Mat *old = root;
  if ((int)poseStack.size() <= poseDepth) poseStack.push_back(mat4::create());
  root = &poseStack[poseDepth++];
  mat4::copy(*root, *old);
  mat4::translate(*root, *root, {x, y, z});
  if (ry) mat4::rotateY(*root, *root, ry);
  if (rx) mat4::rotateX(*root, *root, rx);
  if (rz) mat4::rotateZ(*root, *root, rz);
  if (s) mat4::scale(*root, *root, *s);
  fn();
  root = old;
  poseDepth--;
}
template <class F> void at(double x, double y, double z, double ry, F &&fn, double rx = 0, double rz = 0, double s = 1) {
  Vec3 v{s, s, s};
  atScaled(x, y, z, ry, fn, rx, rz, s != 1 ? &v : nullptr);
}
template <class F> void at(double x, double y, double z, double ry, F &&fn, double rx, double rz, const Vec3 &s) { atScaled(x, y, z, ry, fn, rx, rz, &s); }

inline Item &part(int mesh, const Colour &c, double x, double y, double z, double w, double h, double d, double rz = 0, double rx = 0, double ry = 0, double em = 0, double fx = 0) {
  // Each animated transform is already in its native object record.
  const int n = (int)batch.size(), i = n * 24;
  Item *item;
  if (framePose) {
    if (n >= partLimit) {
      // Nothing more is drawn: the frame is not sent (renderFrame). The
      // caller gets the first part to write to instead.
      fail("Too many parts");
      if (frameParts.empty()) { frameParts.emplace_back(); frameParts.back().m = &parts[0]; }
      return frameParts.front();
    }
    // The batch can run ahead of the items made so far (a parked ride's
    // records are copied in without any): make them up to this one.
    while ((int)frameParts.size() <= n) { frameParts.emplace_back(); frameParts.back().m = &parts[(frameParts.size() - 1) * 24]; }
    item = &frameParts[n];
  } else {
    item = &builtParts.emplace_back();
    item->own = std::make_unique<Mat>(mat4::create());
    item->m = item->own->v;
  }
  float *m = item->m;
  const Mat &r = *root;
  if (framePose && !rx && !ry && !rz) {
    for (int k = 0; k < 4; k++) {
      m[k] = r[k] * w;
      m[4 + k] = r[4 + k] * h;
      m[8 + k] = r[8 + k] * d;
      m[12 + k] = (double)r[k] * x + (double)r[4 + k] * y + (double)r[8 + k] * z + (double)r[12 + k];
    }
  } else {
    mat4::translate(m, r, {x, y, z});
    if (ry) mat4::rotateY(m, m, ry);
    if (rx) mat4::rotateX(m, m, rx);
    if (rz) mat4::rotateZ(m, m, rz);
    mat4::scale(m, m, {w, h, d});
  }
  if (c.kind) fx = c.kind;
  item->mesh = mesh;
  item->c = c.c;
  item->em = em;
  item->fx = fx;
  item->wind = wind;
  item->g = groupID;
  item->r = max(w, h, d);
  if (framePose) {
    parts[i + 16] = item->c[0];
    parts[i + 17] = item->c[1];
    parts[i + 18] = item->c[2];
    parts[i + 19] = em;
    parts[i + 20] = wind;
    parts[i + 21] = fx;
    parts[i + 22] = groupIndex(groupID);
    parts[i + 23] = detail(mesh, item->r);
  }
  batch.push_back(item);
  return *item;
}
inline Item &part(const char *mesh, const Colour &c, double x, double y, double z, double w, double h, double d, double rz = 0, double rx = 0, double ry = 0, double em = 0, double fx = 0) {
  int id = meshId(mesh);
  // Mesh 0 stands in for one that is missing, until the step ends.
  if (id < 0) { fail(Text("Invalid part ") + mesh); id = 0; }
  return part(id, c, x, y, z, w, h, d, rz, rx, ry, em, fx);
}
#define SHAPE(name) \
  inline Item &name(const Colour &c, double x, double y, double z, double w, double h, double d, double rz = 0, double rx = 0, double ry = 0, double em = 0, double fx = 0) { \
    static const int id = meshId(#name); return part(id, c, x, y, z, w, h, d, rz, rx, ry, em, fx); }
SHAPE(box) SHAPE(soft) SHAPE(puff) SHAPE(ball) SHAPE(bud) SHAPE(tiny) SHAPE(tube) SHAPE(pole)
#undef SHAPE
// A bar from a to b, r thick.
inline Item &rod(const Colour &c, const Vec3 &a, const Vec3 &b, double r, const char *shape = "pole") {
  double x = b[0] - a[0], y = b[1] - a[1], z = b[2] - a[2];
  double length = hypot(x, y, z);
  return part(shape, c, a[0] + x * 0.5, a[1] + y * 0.5, a[2] + z * 0.5, r, length ? length : 0.001, r, atan2(-hypot(x, z), y), 0, atan2(-z, x));
}
inline Item &ring(const Colour &c, double x, double y, double z, double w, double h, double d, double rz = 0, double rx = PI / 2, double ry = 0) {
  return part("ring", c, x, y, z, w, d, h, rz, rx, ry);
}
inline Item &ring(const Colour &c, double x, double y, double z, double w) { return ring(c, x, y, z, w, w, w); }
inline Item &ring(const Colour &c, double x, double y, double z, double w, double h) { return ring(c, x, y, z, w, h, w); }

// GPU deformations use the four unused elements of the affine matrix's bottom
// row. Set these only on the completed leaf transform, never on a parent.
inline void sculpt(Item &item, double a, double b, double c, double d) {
  item.m[3] = a; item.m[7] = b; item.m[11] = c; item.m[15] = d;
}

// Built parts into renderer records, from record number `count` on.
inline int pack(const std::vector<Item *> &objects, int count, float *into = parts.data()) {
  for (const Item *o : objects) {
    float *p = into + (size_t)count++ * 24;
    for (int k = 0; k < 16; k++) p[k] = o->m[k];
    p[16] = o->c[0]; p[17] = o->c[1]; p[18] = o->c[2];
    p[19] = o->em; p[20] = o->wind; p[21] = o->fx;
    p[22] = groupIndex(o->g);
    p[23] = detail(o->mesh, o->r);
  }
  return count;
}

// What stop() puts back (keep.h).
static const Kept kept_parts{batch, wind, groupID, framePose, rootMatrix, root, poseStack, poseDepth, groups, groupNumbers};
static const Emptied emptied_parts{frameParts, builtParts};
static const Zeroed zeroed_parts{parts};
} }  // namespace bb
