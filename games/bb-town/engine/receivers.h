// Project the whole camera pyramid onto the light plane. Only objects
// overlapping this convex footprint can shadow its points. The volume
// includes air in front of surfaces, since light shafts sample there too.
struct ReceiverBounds {
  struct Edge {
    V normal;
    float limit;
  };
  Edge planes[10];
  V right, up;
  float offsetX, offsetY;
  int count = 0;
  void init(bool refresh) {
    count = 0;
    if (refresh)
      return; // Radiance probes sample the complete shadow map.
    auto m = u + 16, inv = u + 32;
    right = V{m[0], m[4], m[8]} * 22;
    up = V{m[1], m[5], m[9]} * 22;
    offsetX = m[12] * 22;
    offsetY = m[13] * 22;
    V p[5] = {read3(u + 48)};
    // The near plane is at .1 and the far plane is at 105. Extend
    // the far corners a little to guard against reconstruction error.
    for (int i = 0; i < 4; i++) {
      float x = (i & 1) ? 1 : -1, y = (i & 2) ? 1 : -1;
      V at = (read3(inv + 12) + read3(inv) * x + read3(inv + 4) * y) *
             (1 / (inv[15] + inv[3] * x + inv[7] * y));
      p[i + 1] = p[0] + (at - p[0]) * 1150;
    }
    // Every projected edge gives a valid support plane. Tighten it
    // against all corners even if the projection degenerates.
    V axis = right.cross(up);
    for (int i = 0; i < 5; i++)
      for (int j = i + 1; j < 5; j++) {
        V n = axis.cross(p[j] - p[i]);
        if (n.dot(n) < 1e-8f)
          continue;
        n = n.norm();
        float lo = n.dot(p[i]), hi = lo;
        for (auto q : p) {
          lo = min(lo, n.dot(q));
          hi = max(hi, n.dot(q));
        }
        float d = n.dot(p[i]);
        // Receiver normal offset, PCF footprint and coordinate rounding.
        float guard = .20f + 3.5f * 44.f / shadowSize;
        if (d >= hi - .01f)
          planes[count++] = {n, hi + guard};
        else if (d <= lo + .01f)
          planes[count++] = {n * (-1), -lo + guard};
      }
  }
  bool needed(const Object &o, float r) const {
    if (!count)
      return true;
    V c = read3(o.m + 12);
    float outer = r * ((o.fx >= 7 || o.fx < 0) ? 2.26f : 1.51f) + fabsf(o.wind) * 2.6f + .04f;
    // CLAMP_TO_EDGE can turn an out-of-bounds sample into a border read.
    if (max(fabsf(right.dot(c) + offsetX), fabsf(up.dot(c) + offsetY)) + outer >=
        22.f - 2 * 44.f / shadowSize)
      return true;
    for (int j = 0; j < count; j++)
      if (planes[j].normal.dot(c) > planes[j].limit + outer)
        return false;
    return true;
  }
};
static ReceiverBounds receivers;
static const Kept keptReceivers{receivers};
