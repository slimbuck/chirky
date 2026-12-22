// Use convex regions proved hidden by the solid centre of a house.
// Build side planes through the eye and each edge of an inset face.
// These tests apply only to the camera, never to shadow casters.
struct Blocker {
  V n[5];
  float offset[5];
  bool covers(V p, float r) const {
    for (int i = 0; i < 5; i++)
      if (n[i].dot(p) < offset[i] + r)
        return false;
    return true;
  }
};
vector<Blocker> blockers;
vector<Object> houses;
// The town's houses while another scene is shown: nothing of theirs may
// hide a room's parts or block its light.
vector<Object> housesAway;
void curtains(unsigned char *hidden) {
  blockers.clear();
  V e = read3(u + 48);
  for (auto &o : houses) {
    if (hidden[int(o.group)] || !viewClip.accept(o))
      continue;
    V c = read3(o.m + 12);
    V b[] = {read3(o.m) * .46f, read3(o.m + 4) * .46f, read3(o.m + 8) * .46f};
    for (int i = 0; i < 3; i++) {
      V v = b[i];
      if ((e - c).dot(v) < 0)
        v = v * (-1);
      if ((e - c - v).dot(v) < .1f)
        continue;
      V a = b[(i + 1) % 3], d = b[(i + 2) % 3], face = c + v;
      V corners[] = {face + a + d, face + d - a, face - a - d, face + a - d};
      Blocker f;
      f.n[0] = v.norm() * -1;
      f.offset[0] = f.n[0].dot(face);
      for (int j = 0; j < 4; j++) {
        V n = (corners[j] - e).cross(corners[(j + 1) % 4] - e).norm();
        if (n.dot(face - e) < 0)
          n = n * (-1);
        f.n[j + 1] = n;
        f.offset[j + 1] = n.dot(e);
      }
      blockers.push_back(f);
    }
  }
}
bool behindWall(V p, float r) {
  for (auto &f : blockers)
    if (f.covers(p, r))
      return true;
  return false;
}
static const Kept keptWalls{blockers, houses, housesAway};
