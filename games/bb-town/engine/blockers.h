// The shadow of an inset solid box is convex. Form its front faces and
// silhouette planes, then reject a part only if its complete bounds are
// behind all planes of the same solid. This test only affects shadow casters.
struct Hull {
  struct Side {
    V n;
    float d;
  };
  Side sides[12];
  int n = 0;
  void add(V normal, V point, V interior) {
    if (normal.dot(interior - point) < 0)
      normal = normal * (-1.f);
    normal = normal.norm();
    sides[n++] = {normal, normal.dot(point) + .035f};
  }
  void init(const Object &o, V dir) {
    V center = read3(o.m + 12);
    float r = .409f;
    V b[] = {read3(o.m) * r, read3(o.m + 4) * r, read3(o.m + 8) * r};
    bool front[3][2] = {};
    for (int i = 0; i < 3; i++) {
      for (int s = 0; s < 2; s++) {
        V v = b[i] * float(2 * s - 1);
        if (dir.dot(v) > 0.f) {
          front[i][s] = true;
          add(v, center + v, center);
        }
      }
    }
    if (!n)
      return;
    for (int i = 0; i < 3; i++) {
      int j = (i + 1) % 3, k = (i + 2) % 3;
      for (int a = 0; a < 2; a++)
        for (int bside = 0; bside < 2; bside++) {
          if (front[j][a] == front[k][bside])
            continue;
          V corner = center + b[j] * float(2 * a - 1) + b[k] * float(2 * bside - 1);
          add(b[i].cross(dir), corner, center);
        }
    }
  }
  bool hides(const Object &o, V p, float outer) const {
    if (n < 4)
      return false;
    const float *m = o.m;
    for (int i = 0; i < n; i++) {
      auto s = sides[i];
      float t = s.n.dot(p) - s.d;
      if (t <= 0)
        return false;
      if (t >= outer)
        continue;
      float extent =
          (fabsf(s.n.dot(read3(m))) + fabsf(s.n.dot(read3(m + 4))) + fabsf(s.n.dot(read3(m + 8)))) *
              ((o.fx < 0 || o.fx >= 7) ? .75f : .501f) +
          fabsf(o.wind) * (1.7f * fabsf(s.n.x) + .51f * fabsf(s.n.z));
      if (t <= extent)
        return false;
    }
    return true;
  }
};
vector<Hull> masks;
void buildMasks() {
  masks.clear();
  float sy = sinf(u[383]), cy = cosf(u[383]);
  V eye = read3(u + 48) - read3(u + 380);
  float l = sqrtf(eye.dot(eye));
  for (auto &o : houses) {
    float r = max({fabsf(o.m[0]), fabsf(o.m[5]), fabsf(o.m[10])});
    V rel = read3(o.m + 12) - read3(u + 380);
    float d = rel.x * sy + rel.z * cy;
    if (!shadowClip.accept(o) || d > l + r + 2 || d < -45 ||
        fabsf(rel.x * cy - rel.z * sy) > max(23.f, (l - d) * .36f * W / H) + r)
      continue;
    masks.emplace_back();
    masks.back().init(o, read3(u + 52));
  }
}
bool sunBlocked(const Object &o, float r) {
  V p = read3(o.m + 12);
  float outer = r * ((o.fx >= 7 || o.fx < 0) ? 1.36f : .88f) + fabsf(o.wind) * 2.f;
  for (auto &h : masks)
    if (h.hides(o, p, outer))
      return true;
  return false;
}
static const Kept keptBlockers{masks};
