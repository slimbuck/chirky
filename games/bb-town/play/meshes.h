// Meshes: every shape the game draws is built once, at start, from a few
// lines of maths. A mesh is a run of triangles in one shared vertex list
// (position and normal, six numbers a vertex); its number is the order it
// was made in, which the compiled town's records also hold.
//
//   mesh("lid", [](const Grid &grid) { grid(16, 7, [](double u, double v) { return Vertex{u, v * v, 0, 0, 0, 1}; }); });
//
// After the last mesh: finishMeshes() welds seams, adds the coarse versions
// far-off parts use and turns every solid triangle to face outward.
#pragma once
#include "js.h"
#include "keep.h"

namespace bb { namespace {

using Vertex = std::array<double, 6>;
using Surface = std::function<Vertex(double u, double v)>;
// grid(w, h, surface): a sheet of w by h cells over u, v in 0..1.
using Grid = std::function<void(int w, int h, const Surface &)>;
struct Shape { Text name; int start = 0, count = 0, low = -1, nLow = -1, flags = 0; };

inline std::vector<double> vertices;
inline std::vector<uint32_t> indices;
inline std::vector<Shape> meshes;
inline std::unordered_map<Text, int> meshIds;

// A mesh's number, or -1 if there is none of that name.
inline int meshId(std::string_view name) { auto it = meshIds.find(Text(name)); return it == meshIds.end() ? -1 : it->second; }
inline Shape &meshNamed(std::string_view name) {
  int id = meshId(name);
  if (id >= 0) return meshes[id];
  fail("No mesh " + Text(name));
  // Something to carry on with until the step ends: any mesh, or one made up.
  if (meshes.empty()) meshes.emplace_back();
  return meshes[0];
}

inline void mesh(const char *name, const std::function<void(const Grid &)> &build) {
  int start = (int)indices.size();
  build([](int w, int h, const Surface &fn) {
    uint32_t i = (uint32_t)(vertices.size() / 6);
    for (int y = 0; y <= h; y++)
      for (int x = 0; x <= w; x++) {
        Vertex p = fn((double)x / w, (double)y / h);
        vertices.insert(vertices.end(), p.begin(), p.end());
        uint32_t a = i + x + y * (w + 1), b = a + w + 1;
        if (x < w && y < h) indices.insert(indices.end(), {a, a + 1, b, b, a + 1, b + 1});
      }
  });
  meshIds[name] = (int)meshes.size();
  meshes.push_back({name, start, (int)indices.size() - start});
}

// The plain shapes everything is assembled from. All are unit-sized, +Y up.
inline void plainMeshes() {
  struct Box { const char *name; double r; int n; };
  for (Box m : {Box{"box", 0, 1}, {"soft", 0.085, 3}, {"puff", 0.28, 5}, {"puffSmall", 0.28, 3}}) {
    const double r = m.r; const int n = m.n;
    mesh(m.name, [&](const Grid &grid) {
      for (int i = 0; i < 3; i++)
        for (int s : {-1, 1})
          grid(n, n, [&](double u, double v) {
            double p[3];
            p[i] = s * 0.5;
            auto edge = [&](double t) { return n == 1 ? t - 0.5 : t < 0.5 ? -0.5 + (2 * r * t * n) / (n - 1) : 0.5 - (2 * r * (1 - t) * n) / (n - 1); };
            p[(i + 1) % 3] = edge(u) * s;
            p[(i + 2) % 3] = edge(v);
            double q[3], d[3];
            for (int k = 0; k < 3; k++) { q[k] = clamp(p[k], r - 0.5, 0.5 - r); d[k] = p[k] - q[k]; }
            double l = hypot(d[0], d[1], d[2]);
            if (!l) { d[i] = s; l = 1; }
            return Vertex{q[0] + (r * d[0]) / l, q[1] + (r * d[1]) / l, q[2] + (r * d[2]) / l, d[0] / l, d[1] / l, d[2] / l};
          });
    });
  }
  struct Ball { const char *name; int n; };
  for (Ball m : {Ball{"ball", 12}, {"round", 8}, {"pearl", 6}, {"seed", 5}, {"speck", 4}, {"bud", 9}, {"tiny", 6}}) {
    const int n = m.n;
    mesh(m.name, [&](const Grid &grid) {
      grid(n, n >= 12 ? 8 : n >= 9 ? 6 : n >= 6 ? 4 : n == 5 ? 3 : 2, [](double u, double v) {
        double a = TAU * u, b = (v - 0.5) * PI, N[3] = {sin(a) * cos(b), sin(b), cos(a) * cos(b)};
        return Vertex{N[0] * 0.5, N[1] * 0.5, N[2] * 0.5, N[0], N[1], N[2]};
      });
    });
  }
  struct Tube { const char *name; int n; double r; };
  for (Tube m : {Tube{"tube", 10, 1}, {"pole", 6, 1}, {"cone", 8, 0.04}, {"pot", 8, 1.35}}) {
    const int n = m.n; const double r = m.r;
    mesh(m.name, [&](const Grid &grid) {
      double slope = ((1 - r) * 0.5) / max(r, 1), l = hypot(1, slope);
      grid(n, 1, [&](double u, double v) {
        double a = u * TAU, d = (0.5 * mix(1, r, v)) / max(1, r);
        return Vertex{sin(a) * d, v - 0.5, cos(a) * d, sin(a) / l, slope / l, cos(a) / l};
      });
      for (int s : {-1, 1})
        grid(n, 1, [&](double u, double v) {
          double d = (0.5 * v * (s > 0 ? r : 1)) / max(1, r);
          return Vertex{sin(u * TAU) * d, 0.5 * s, cos(u * TAU) * d, 0, (double)s, 0};
        });
    });
  }
  struct Ring { const char *name; double r; };
  for (Ring m : {Ring{"ring", 0.065}, {"tyre", 0.103}}) {
    const double r = m.r;
    mesh(m.name, [&](const Grid &g) {
      g(16, 6, [&](double u, double v) {
        double a = TAU * u, b = TAU * v, d = 0.5 - r + r * cos(b);
        return Vertex{sin(a) * d, sin(b) * r, cos(a) * d, sin(a) * cos(b), sin(b), cos(a) * cos(b)};
      });
    });
  }
}

// Weld periodic seams and poles. Leave normal discontinuities in place.
inline void compact() {
  std::vector<double> src; src.swap(vertices);
  std::vector<uint32_t> ix; ix.swap(indices);
  for (Shape &shape : meshes) {
    std::map<std::array<double, 6>, uint32_t> m;
    int start = (int)indices.size();
    auto intern = [&](uint32_t v) {
      std::array<double, 6> key;
      for (int k = 0; k < 6; k++) key[k] = round(src[v * 6 + k] * 1e6);
      auto it = m.find(key);
      if (it != m.end()) return it->second;
      uint32_t id = (uint32_t)(vertices.size() / 6);
      m[key] = id;
      vertices.insert(vertices.end(), src.begin() + v * 6, src.begin() + v * 6 + 6);
      return id;
    };
    for (int j = shape.start; j < shape.start + shape.count; j += 3) {
      uint32_t a = intern(ix[j]), b = intern(ix[j + 1]), c = intern(ix[j + 2]);
      if (a != b && a != c && b != c) indices.insert(indices.end(), {a, b, c});
    }
    shape.start = start;
    shape.count = (int)indices.size() - start;
  }
}

// A coarser index list references the very same vertex data. Match the
// normals at bevels, so that changing detail keeps the same flat faces.
inline void level(const char *name, const char *src) {
  Shape &first = meshNamed(name), alt = meshNamed(src);
  std::vector<uint32_t> candidates;
  {
    std::vector<bool> seen(vertices.size() / 6);
    for (int i = first.start; i < first.start + first.count; i++)
      if (!seen[indices[i]]) { seen[indices[i]] = true; candidates.push_back(indices[i]); }
  }
  std::unordered_map<uint32_t, uint32_t> remap;
  auto nearest = [&](uint32_t i) {
    auto it = remap.find(i);
    if (it != remap.end()) return it->second;
    double d = INFINITY; uint32_t v = 0;
    for (uint32_t c : candidates) {
      double s = 0;
      for (int k = 0; k < 6; k++) { double e = vertices[6 * i + k] - vertices[6 * c + k]; s += (k < 3 ? 1 : .025) * (e * e); }
      if (s < d) { d = s; v = c; }
    }
    remap[i] = v;
    return v;
  };
  first.low = (int)indices.size();
  for (int i = alt.start; i < alt.start + alt.count; i += 3) {
    uint32_t a = nearest(indices[i]), b = nearest(indices[i + 1]), c = nearest(indices[i + 2]);
    if (a != b && a != c && c != b) indices.insert(indices.end(), {a, b, c});
  }
  first.nLow = (int)indices.size() - first.low;
}

// Which mesh a part of this size is drawn with: small ones need fewer triangles.
inline int detail(int mesh, double r) {
  static const int puff = meshId("puff"), puffSmall = meshId("puffSmall"), bud = meshId("bud"), tiny = meshId("tiny"), ball = meshId("ball"),
                   soft = meshId("soft"), box = meshId("box"), speck = meshId("speck"), seed = meshId("seed"), pearl = meshId("pearl"), round_ = meshId("round");
  if (mesh == puff) return r > .79 ? puff : puffSmall;
  if (mesh == bud || mesh == tiny || mesh == ball) return r < .105 ? speck : r < .245 ? seed : r < .48 ? pearl : r < .86 ? round_ : mesh;
  if (mesh == soft) return r < .38 ? box : soft;
  return mesh;
}

inline void finishMeshes() {
  compact();
  for (auto [shape, proxy] : std::initializer_list<std::pair<const char *, const char *>>{
         {"puff", "puffSmall"}, {"bud", "pearl"}, {"round", "speck"}, {"pearl", "speck"}, {"ball", "pearl"}, {"puffSmall", "box"}})
    level(shape, proxy);
  // Face winding in the authored two-sided grids varies (notably cap fans).
  // Orient solid surfaces by the authored normals. Facial patches and
  // deforming sheets intentionally keep both sides.
  for (Shape &m : meshes) {
    bool solid = false;
    for (const char *name : {"box", "soft", "puff", "puffSmall", "ball", "bud", "tiny", "round", "pearl", "seed", "speck", "pole", "tube", "pot", "cone", "tyre", "ring"}) solid |= m.name == name;
    if (!solid) continue;
    for (auto [off, size] : {std::pair{m.start, m.count}, std::pair{m.low, m.nLow}}) {
      if (off < 0) continue;
      for (int j = off; j < off + size; j += 3) {
        uint32_t a = indices[j] * 6, b = indices[j + 1] * 6, c = indices[j + 2] * 6;
        double d = 0;
        for (int k = 0; k < 3; k++) {
          int h = (k + 1) % 3, i = (k + 2) % 3;
          d += ((vertices[b + h] - vertices[a + h]) * (vertices[c + i] - vertices[a + i]) - (vertices[b + i] - vertices[a + i]) * (vertices[c + h] - vertices[a + h])) *
               (vertices[a + 3 + k] + vertices[b + 3 + k] + vertices[c + 3 + k]);
        }
        if (d < 0) std::swap(indices[j + 1], indices[j + 2]);
      }
    }
  }
  // Use the closed box itself for distant bevelled parts. Matching each
  // face by normal picks different points around the same bevel and opens
  // all twelve edges, visible as slits through the park fence.
  Shape &soft = meshNamed("soft");
  const Shape &box = meshNamed("box");
  soft.low = box.start;
  soft.nLow = box.count;
  // How the renderer treats each: soft shading, leaves, two-sided sheets, clouds, spheres.
  for (Shape &m : meshes) {
    auto is = [&](std::initializer_list<const char *> names) { for (const char *n : names) if (m.name == n) return true; return false; };
    m.flags = is({"soft"}) ? 9 : is({"bud"}) ? 34 : is({"brow", "sail"}) ? 4 : is({"puff", "puffSmall"}) ? 16 : is({"ball", "round", "pearl", "seed", "speck", "tiny"}) ? 32 : 0;
  }
}

// What stop() puts back (keep.h).
static const Kept kept_meshes{vertices, indices, meshes, meshIds};
} }  // namespace bb
