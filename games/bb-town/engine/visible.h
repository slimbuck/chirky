// Each static triangle retains a plane and conservative allowances for
// the projected edge round-off and wind. Index order never changes.
struct Facing {
  V n;
  float plane, error, angle;
};
Facing makePlane(const Vertex &a, const Vertex &b, const Vertex &c) {
  V e = b.p - a.p, f = c.p - a.p;
  V n = e.cross(f);
  float le = sqrtf(e.dot(e)), lf = sqrtf(f.dot(f));
  float w = fabsf(a.wind);
  auto motion = [&](V r, float bend) {
    float dp = fabsf(.6f * r.x + .4f * r.z);
    float dx = 1.38f * fabsf(bend - a.n[3]) + 1.874f * dp * min(fabsf(bend), fabsf(a.n[3]));
    return w * sqrtf(dx * dx + .1225f * dp * dp);
  };
  float de = motion(e, b.n[3]), df = motion(f, c.n[3]);
  float angular = de * lf + df * le + de * df;
  float shift = w * (1.38f * fabsf(a.n[3]) + 0.5f);
  return {n, n.dot(a.p) - shift * (sqrtf(n.dot(n)) + angular), le + lf + de + df,
          angular + .0041f * sqrtf(n.dot(n))};
}
