// A bit per 8x8 shadow texels. Mark every possible PCF and shaft lookup
// before the workers select their caster lists. GI refreshes bypass this.
struct ShadowMask {
  static constexpr int N = 64;
  uint64_t rows[N];
  bool active = false;
  V right, up;
  float ox, oy;
  static int cell(float v) { return clamp(int(v), 0, N - 1); }
  static uint64_t range(float lo, float hi) { return (~0ULL << cell(lo)) & (~0ULL >> (N - 1 - cell(hi))); }
  // The four corner rays enclose every point sampled by a screen tile.
  // Only shorten a tile behind a house if the entire tile lies inside
  // the same face's silhouette and the eye is outside that face.
  float limit(V eye, const V *ray) const {
    float maxSlope = -1e6f;
    for (int j = 0; j < 4; j++)
      maxSlope = max(maxSlope, ray[j].y);
    // The lowest surface in the street is above -2. Allow for sky
    // pixels, whose light shafts can reach 24 units from the eye.
    float floorLimit = maxSlope < -.001f ? (eye.y + 2.5f) / -maxSlope : 110.f;
    float far = min(110.f, max(floorLimit, u[55] > .02f && u[58] == 0.f ? 24.5f : 0.f));
    for (auto &b : blockers) {
      float dist = b.offset[0] - b.n[0].dot(eye);
      float speed = 1e6f;
      for (int j = 0; j < 4; j++) {
        speed = min(speed, b.n[0].dot(ray[j]));
        for (int k = 1; k < 5; k++)
          if (b.n[k].dot(ray[j]) < .004f) {
            speed = 0;
            break;
          }
        if (speed <= .001f)
          break;
      }
      if (speed > .001f)
        far = min(far, dist / speed + .35f);
    }
    return far;
  }
  void init(bool refresh) {
    active = !refresh;
    if (!active)
      return;
    memset(rows, 0, sizeof rows);
    auto m = u + 16, inv = u + 32;
    right = V{m[0], m[4], m[8]} * 32;
    up = V{m[1], m[5], m[9]} * 32;
    ox = 32 * (1 + m[12]);
    oy = 32 * (1 + m[13]);
    V eye = read3(u + 48);
    float sx = right.dot(eye) + ox, sy = up.dot(eye) + oy;
    float guard = (.12f + 3.f * 44.f / shadowSize) * 64 / 44.f;
    constexpr int X = 16, Y = 12;
    V rays[Y + 1][X + 1];
    for (int y = 0; y <= Y; y++)
      for (int x = 0; x <= X; x++) {
        float a = 2.f * x / X - 1, b = 2.f * y / Y - 1;
        V near = (read3(inv + 12) + read3(inv) * a + read3(inv + 4) * b) *
                 (1 / (inv[15] + inv[3] * a + inv[7] * b));
        rays[y][x] = (near - eye) * 10;
      }
    for (int y = 0; y < Y; y++)
      for (int x = 0; x < X; x++) {
        V ray[] = {rays[y][x], rays[y + 1][x], rays[y][x + 1], rays[y + 1][x + 1]};
        float far = limit(eye, ray);
        float l = 1e6f, r = -1e6f, b = 1e6f, t = -1e6f;
        for (auto v : ray) {
          float dx = right.dot(v), dy = up.dot(v);
          l = min(l, dx);
          r = max(r, dx);
          b = min(b, dy);
          t = max(t, dy);
        }
        // Project successive slabs into the light plane. Saturating both
        // ends of each interval also marks clamped shadow border reads.
        for (float d = 0; d < far; d += 3.f) {
          float e = min(far, d + 3.f);
          auto mask = range(sx + l * (l < 0 ? e : d) - guard, sx + r * (r < 0 ? d : e) + guard);
          int bottom = cell(sy + b * (b < 0 ? e : d) - guard), top = cell(sy + t * (t < 0 ? d : e) + guard);
          for (int j = bottom; j <= top; j++)
            rows[j] |= mask;
        }
      }
  }
  bool needed(const Object &o, float r) const {
    if (!active)
      return true;
    V c = read3(o.m + 12);
    float size = (r * ((o.fx >= 7 || o.fx < 0) ? 2.26f : 1.51f) + fabsf(o.wind) * 2.6f + .05f) * 64 / 44.f;
    float x = right.dot(c) + ox, y = up.dot(c) + oy;
    auto span = range(x - size, x + size);
    int top = cell(y + size);
    for (int j = cell(y - size); j <= top; j++)
      if (rows[j] & span)
        return true;
    return false;
  }
};
static ShadowMask shadowMask;
static const Kept keptShadowMask{shadowMask};

// Raster coordinates snap to a sixteenth of a pixel on VC4. Leave
// a guard on both sides of every sample column and row.
struct SunStrip {
  int x, y;
  static int strip(float a) {
    int k = int(a + 1024.5f);
    return fabsf(a + 1024.f - k) < .43f ? k : -1;
  }
  void project(V p) {
    auto m = u + 16;
    float r = .5f * shadowSize;
    x = strip((p.x * m[0] + p.y * m[4] + p.z * m[8] + m[12]) * r);
    y = strip((p.x * m[1] + p.y * m[5] + p.z * m[9] + m[13]) * r);
  }
  bool empty(SunStrip b, SunStrip c) const {
    return (x >= 0 && x == b.x && x == c.x) || (y >= 0 && y == b.y && y == c.y);
  }
};
