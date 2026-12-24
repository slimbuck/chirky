// Scenery: how a scene is built (begin, finish, block, groupObject), the
// things a town is made of (flowers, shrubs, trees, lamps, fences, houses and
// their windows), the town itself, the room inside each building, and what
// moves in a scene every frame (a quest's reward, the postcard, the river's
// glints, fireflies and butterflies).
//
// The town and every room are generated: each rand() and pick() below is in
// the place, and in the order, the script made it. Do not move one.
#pragma once
#include "model.h"
#include "highstreet.h"

namespace bb { namespace {

const Colour wood = "965338",
  darkWood = "653e34",
  cream = "fff1c9",
  iron = "305456",
  leaf = "599e46";
World *world = nullptr,
  *exterior = nullptr;
std::unordered_map<Text, World *> worlds;
int serial = 0;

void begin(bool room) {
  seed = room ? 992 : 133;
  batch.clear();
  groupID = noGroup;
  world = &worldsMade.emplace_back();
  world->vox.assign(64 * 16 * 64 * 4, 0);
  world->room = room;
}
World *finish() {
  for (Item *o : batch) {
    auto type = world->byType.begin();
    while (type != world->byType.end() && type->first != o->mesh) ++type;
    if (type == world->byType.end()) {
      world->byType.emplace_back(o->mesh, std::vector<Item *>());
      type = world->byType.end() - 1;
    }
    type->second.push_back(o);
  }
  world->size = (int)batch.size();
  batch.clear();
  return world;
}
void block(double x, double z, double w, double d, double y, double h, const Colour &c, double opacity, bool collide) {
  if (collide) world->obstacles.push_back({x, z, w / 2, d / 2, groupID});
  Vec3 col = rgb(c);
  const uint8_t bytes[4] = {toU8(col[0] * 255), toU8(col[1] * 255), toU8(col[2] * 255), toU8(opacity * 255)};
  bool extended = world->vox.size() > townTileBytes;
  int low = extended ? -96 : -32;
  for (int j=max(low,int(floor(z-d/2))); j<min(32.,round(z+d/2)); ++j)
    for (int k=max(0.,floor(y)); k<min(16.,round(y+h)); ++k)
      for (int i=max(low,int(floor(x-w/2))); i<min(32.,round(x+w/2)); ++i) {
        int index=townVoxel(i,k,j,extended);
        if(index>=0)memcpy(&world->vox[index],bytes,4);
      }
}
void groupObject(double x, double z, double w, double d, double h, const std::function<void()> &fn, const Group &id) {
  groupID = id;
  world->groups.push_back({x, z, w, d, h, id});
  fn();
  groupID = noGroup;
}
void floral(double x, double y, double z, int n, double scale) {
  const Colour hue = pick({"ff654b", "fff5ca", "ffbd26", "fa87b0", "fffcee"});
  for (int i = 0; i < n; i++) {
    double a = rand() * TAU,
      r = rand() * 0.57 * scale,
      u = x + cos(a) * r,
      v = z + sin(a) * r,
      h = (0.19 + rand() * 0.235) * scale;
    wind = 0.026;
    const char *stem = pick({"498537", "67a236", "8ebc37"});
    double lean = rand() - 0.5;
    bud(
      stem,
      u,
      y + h * 0.43,
      v,
      0.153 * scale,
      h,
      0.184 * scale,
      lean
    );
    if (i % 2 == 0) {
      bud(hue, u, y + h, v, 0.183 * scale, 0.138 * scale, 0.175 * scale);
      tiny("ffaf14", u, y + h + 0.046 * scale, v + 0.048 * scale, 0.092 * scale, 0.078 * scale, 0.099 * scale);
    }
    wind = 0;
  }
}
void shrub(double x, double z, double s) {
  wind = 0.035;
  for (int i = 0; i < 7; i++) {
    double a = i * 2.4,
      u = i ? 0.55 : 0;
    const char *green = pick({"56983c", "8abf3f", "70af46", "478e47"});
    double tall = (0.67 + rand() * 0.48) * s;
    bud(
      green,
      x + cos(a) * u * s,
      (i ? 0.32 : 0.52) * s,
      z + sin(a) * u * s,
      0.81 * s,
      tall,
      0.86 * s
    );
  }
  wind = 0;
}
void tree(double x, double z, double s, bool fruit) {
  groupObject(x, z, 3.2 * s, 3.2 * s, 5.7 * s, [&] {
    block(x, z, 0.7 * s, 0.72 * s);
    block(x, z, 3.3 * s, 3.3 * s, s * 2.3, s * 3.4, leaf, 0.69, false);
    double turn = rand() * 6;
    at(
      x,
      0,
      z,
      turn,
      [&] {
        part("pot", "99593a", 0, 1.492, 0, 0.622, 3.1, 0.61, PI - 0.055);
        for (int i = 0; i < 4; i++)
          at(0, 0, 0, i * 1.57, [&] {
            rod("905134", {0, 1.29 + i * 0.23, 0}, {1.08, 2.85 + i * 0.14, 0}, 0.262);
            rod("995939", {0, 0.75, 0}, {0.56, 0.016, 0}, 0.27);
          });
        static const std::array<std::array<const char *, 4>, 3> palettes = {{
          {"69a832", "88ba31", "b3ce3a", "549934"},
          {"46994e", "78b33d", "98ce57", "4a9950"},
          {"97b72e", "c5cd34", "ffd84e", "9fb731"},
        }};
        const std::array<const char *, 4> &palette = pick(palettes);
        for (int i = 0; i < 16; i++) {
          double u = i * 2.4,
            r = i < 8 ? 1.183 : i < 14 ? 0.918 : 0.302,
            v = 3.013 + floor((double)i / 7) * 0.852 + rand() * 0.5,
            k = 1.46 + rand() * 0.87;
          wind = 0.083;
          const char *green = pick(palette);
          double lean = rand() - 0.5;
          bud(green, cos(u) * r, v, sin(u) * r, k, k * 1.089, k, lean);
          if (i < 9 && fruit)
            bud("f45a2d", cos(u) * (r + 0.782), v - 0.464, sin(u) * (r + 0.782), 0.35, 0.371, 0.344);
        }
        wind = 0;
      },
      0,
      0,
      s
    );
  });
}
void lamp(double x, double z) {
  groupObject(x, z, 0.61, 0.61, 3.79, [&] {
    block(x, z, 0.295, 0.295);
    pole(iron, x, 1.55, z, 0.147, 3.1, 0.147);
    pole(iron, x, 0.31, z, 0.311, 0.62, 0.311);
    for (double y : {0.14, 0.66, 2.83, 3.57}) pole(y == 0.66 ? brass : iron, x, y, z, 0.414, 0.114, 0.414);
    part("pot", "ffdc81", x, 3.21, z, 0.563, 0.697, 0.563, 0, 0, 0, 5, 5);
    part("cone", iron, x, 3.74, z, 0.803, 0.415, 0.803);
    bud(brass, x, 3.973, z, 0.167, 0.191, 0.168);
    for (double s : {-1.0, 1.0}) pole(iron, x + s * 0.184, 3.197, z + 0.15, 0.038, 0.72, 0.038, -s * 0.113);
    world->lights.push_back({x, 3.15, z, 4.58});
  });
}
void fence(double x, double z, double n, double axis) {
  at(x, 0, z, axis, [&] {
    for (double y : {0.293, 0.657}) box("e5bd89", 0, y, -0.088, n * 0.432, 0.108, 0.13);
    for (int i = 0; i < n; i++) {
      double a = (i - (n - 1) / 2) * 0.432;
      soft(cream, a, 0.423, 0, 0.326, 0.822, 0.139);
      part("cone", cream, a, 0.884, 0, 0.346, 0.154, 0.149);
    }
  });
  block(x, z, axis ? 0.154 : n * 0.432, axis ? n * 0.432 : 0.154);
}
void house(const Place &b) {
  const double x = b.x, z = b.z, dir = b.dir;
  const Colour roof = b.roof, wall = b.wall, trim = b.trim;
  const Text &theme = b.theme;
  const bool shop = theme != "home";
  const double tall = shop ? 1.21 : 0;
  const double height = 4.16 + tall;
  [[maybe_unused]] const double roofH = 2.25;
  groupObject(
    x,
    z,
    7.1,
    6.6,
    height + 2.4,
    [&] {
      block(x, z, 6.27, 5.88, 0, height + 1.3, wall);
      at(x, 0, z, dir < 0 ? PI : 0, [&] {
        soft(wall, 0, height / 2, 0, 6.32, height, 5.86);
        soft("cd9065", 0, 0.256, 0, 6.49, 0.512, 5.99);
        for (double s : {-1.0, 1.0}) {
          soft(cream, s * 3.04, height * 0.51, 2.799, 0.311, height, 0.338);
          for (double q : {-1.0, 1.0}) at(s * 3.147, 0, q * 1.356, s * PI * 0.5, [&] { windowPane(0, 1.99, trim); });
          if (shop) at(s * 3.147, 1.845, 0, s * PI * 0.5, [&] { windowPane(0, 1.972, trim, 0.78); });
        }
        for (int i = 0; i < 15; i++) box(wall, 0, height + i * 0.15, 0, 6.321 - i * 0.407, 0.164, 5.795);
        for (double s : {-1.0, 1.0}) {
          at(
            1.775 * s,
            height + 0.923,
            0,
            0,
            [&] {
              box(darkWood, 0, -0.172, 0, 4.368, 0.262, 6.547);
              box(roof, 0, 0, 0, 4.358, 0.207, 6.635);
              for (int j = 0; j < 8; j++) {
                const Colour col = j % 2 ? roof : b.id == "home" ? Colour("f27a4c") : roof;
                soft(col, s * (1.928 - j * 0.548), 0.167, 0, 0.65, 0.144, 6.711, 0.098 * s);
                if (b.id == "home" || b.id == "aunt")
                  for (int k = 0; k < 12; k++) {
                    double faded = rand();
                    soft(
                      faded < 0.22 ? Colour("fa8851") : col,
                      s * (1.917 - j * 0.548),
                      0.248,
                      (k - 5.5) * 0.55,
                      0.65,
                      0.093,
                      0.525,
                      0.1 * s
                    );
                  }
              }
              soft(cream, 0, -0.034, 3.34, 4.496, 0.328, 0.16);
            },
            0,
            -s * 0.619
          );
        }
        pole(roof, 0, height + 2.295, 0, 0.376, 6.77, 0.37, 0, PI / 2);
        soft("b56048", -1.979, height + 1.356, -1.289, 0.866, 2.714, 0.812);
        soft("f7c798", -1.979, height + 2.636, -1.289, 1.041, 0.314, 1.015);
        at(0, height + 0.743, 2.912, 0, [&] {
          tube("497687", 0, 0, 0, 1.04, 0.121, 1.04, 0, PI / 2);
          ring(cream, 0, 0, 0.043, 1.252);
          box(cream, 0, 0, 0.121, 0.075, 0.989, 0.059);
          box(cream, 0, 0, 0.121, 0.989, 0.075, 0.059);
        });
        at(0, 0, 2.934, 0, [&] {
          for (double s : {-1.0, 1.0}) {
            windowPane(s * 2.067, 1.948, trim, 0.937);
            if (shop) windowPane(s * 1.58, 4.424, trim, 0.697);
            for (int i = 0; i < 5; i++) {
              double across = s * (1.34 + rand() * 1.504),
                up = 0.555 + rand() * 0.481,
                wide = 0.228 + rand() * 0.202;
              soft(
                i % 2 ? "dfaa7b" : "ebb583",
                across,
                up,
                0.015,
                wide,
                0.138,
                0.058
              );
            }
          }
          auto arch = [&](const Colour &col, double w, double y, double z) {
            box(col, 0, (y + 0.138) / 2, z, w, y - 0.138, 0.135);
            tube(col, 0, y, z, w, 0.141, w, 0, PI / 2);
          };
          arch(cream, 2.29, 2.249, 0.025);
          arch(darkWood, 1.964, 2.218, 0.104);
          arch(trim, 1.808, 2.203, 0.157);
          for (int j = -3; j <= 3; j++) box("326164", j * 0.237, 1.135, 0.228, 0.016, 1.86, 0.012);
          tube("315669", 0, 2.184, 0.246, 0.744, 0.082, 0.744, 0, PI / 2);
          ring(cream, 0, 2.184, 0.298, 0.87);
          box(cream, 0, 2.184, 0.317, 0.701, 0.047, 0.041);
          box(cream, 0, 2.184, 0.317, 0.047, 0.701, 0.041);
          soft("6e4930", 0.603, 1.225, 0.263, 0.153, 0.33, 0.062);
          ball(brass, 0.61, 1.259, 0.339, 0.181, 0.179, 0.198);
          soft("e7be93", 0, 0.09, 0.346, 2.523, 0.18, 0.873);
          soft("f3d1a2", 0, 0.193, 0.259, 2.218, 0.114, 0.608);
          for (double s : {-1.0, 1.0}) {
            part("pot", "cb6c41", s * 1.277, 0.274, 0.644, 0.644, 0.566, 0.64);
            tube("e9935a", s * 1.277, 0.495, 0.644, 0.696, 0.154, 0.696);
            floral(s * 1.277, 0.538, 0.644, 15, 0.745);
          }
          if (shop) {
            for (int i = 0; i < 13; i++) {
              const Colour c = i % 2 ? cream : roof;
              soft(c, (i - 6) * 0.481, 3.508, 0.51, 0.485, 0.173, 1.385, 0, 0.366);
              puff(c, (i - 6) * 0.481, 3.189, 1.145, 0.49, 0.413, 0.145);
            }
          } else {
            soft(darkWood, 0, 3.855, 0.102, 0.361, 0.505, 0.261);
            puff("ffda74", 0, 3.776, 0.311, 0.378, 0.478, 0.352, 0, 0, 0, 4, 5);
            part("cone", iron, 0, 4.057, 0.31, 0.653, 0.273, 0.603);
            for (double side : {-1.0, 1.0})
              for (int j = 0; j < 22; j++) {
                double a = rand() * 2.181;
                wind = 0.026;
                const char *green = pick({"779d39", "498149", "82b747"});
                double up = 3.98 + rand() * 0.38 - 0.18 * cos(a * 6),
                  wide = 0.391 + rand() * 0.31,
                  high = 0.31 + rand() * 0.401;
                bud(
                  green,
                  side * (3.061 - a),
                  up,
                  0.15,
                  wide,
                  high,
                  0.385
                );
                wind = 0;
              }
          }
        });
      });
      world->lights.push_back({x, 3.22, z + dir * 3.76, 3.87});
    },
    b.id
  );
  for (double s : {-1.0, 1.0}) {
    shrub(x + s * 2.789, z + dir * 3.52, 0.896);
    floral(x + s * 2.432, 0, z + dir * 4.22, 17, 1.06);
  }
}
void windowPane(double x, double y, const Colour &c, double s) {
  at(
    x,
    y,
    0,
    0,
    [&] {
      soft(darkWood, 0, 0, 0, 1.566, 1.989, 0.147);
      box("4c7c92", 0, 0, 0.089, 1.32, 1.66, 0.06);
      box("ffb049", 0, 0, 0.126, 1.295, 1.632, 0.021, 0, 0, 0, 2.8, 5);
      for (double a : {-1.0, 1.0}) {
        soft(cream, a * 0.671, 0, 0.145, 0.102, 1.77, 0.132);
        soft(cream, 0, a * 0.868, 0.138, 1.511, 0.125, 0.138);
        soft(c, a * 0.868, 0, 0.056, 0.26, 1.831, 0.141);
        for (int k = -3; k < 4; k++) box(c, a * 0.87, k * 0.22, 0.14, 0.221, 0.087, 0.062);
      }
      box(cream, 0, 0.078, 0.16, 1.302, 0.084, 0.081);
      box(cream, 0, 0, 0.162, 0.087, 1.665, 0.082);
      soft(cream, 0, -0.969, 0.136, 1.795, 0.18, 0.455);
      soft(cream, 0, 0.999, 0.055, 1.691, 0.159, 0.26);
    },
    0,
    0,
    s
  );
}
World *town() {
  begin();
  world->vox.resize(3*townTileBytes);
  // River and green banks
  box("258f9b", 1, -0.355, 0, 6, 0.22, 89, 0, 0, 0, 0, 1);
  for (auto [x, w] : {std::pair<double, double>{-23, 42}, {25, 42}}) {
    // The old 42 x 87 bank could vanish on VC4. Keep the same extent,
    // top surface, noise coordinates and material, with smaller triangles.
    for (int i = 0; i < 6; i++) for (int j = 0; j < 12; j++) {
      box("95c653", x + (i - 2.5) * (w / 6), -0.86, (j - 5.5) * 7.25,
        w / 6, 1.71, 7.25, 0, 0, 0, 0, 2);
    }
    box("bd915d", x < 0 ? -2 : 4, -0.595, 0, 0.25, 0.983, 85);
    for (double z : {-10.0, 10.0}) {
      const double parts_ = 6;
      for (int j = 0; j < parts_; j++) {
        double rx = x + ((j + 0.5) / parts_ - 0.5) * w;
        box("ebc393", rx, 0.008, z, w / parts_, 0.018, 6.63, 0, 0, 0, 0, 3);
        box("b98e71", rx, 0.018, z, w / parts_, 0.029, 4.88, 0, 0, 0, 0, 3);
      }
    }
  }
  for (double x : {-15.0, 15.0}) {
    const double parts_ = 8;
    for (int j = 0; j < parts_; j++) {
      double rz = ((j + 0.5) / parts_ - 0.5) * 56;
      box("eac08d", x, 0.006, rz, 6.54, 0.015, 56 / parts_, 0, 0, 0, 0, 3);
      box("b98e71", x, 0.023, rz, 4.88, 0.017, 56 / parts_, 0, 0, 0, 0, 3);
    }
    for (double s : {-1.0, 1.0})
      for (int j = -24; j <= 24; j++) {
        if (abs(abs(j) - 10) > 3) {
          soft("f8d6ab", x + s * 2.493, 0.036, j, 0.226, 0.114, 0.964);
          if (j % 3 == 0) box("ffe6ae", x, 0.04, j, 0.119, 0.018, 1.061);
        }
      }
  }
  for (double z : {-10.0, 10.0}) {
    for (int j = -31; j <= 27; j++)
      if (abs(j - 1) > 3 && abs(abs(j) - 15) > 3) {
        for (double s : {-1.0, 1.0}) soft("ffdbab", j, 0.041, z + s * 2.467, 0.949, 0.112, 0.24);
        if (j % 3 == 0) box("ffebb9", j, 0.041, z, 1.121, 0.015, 0.113);
        for (int k = 0; k < 3; k++) {
          const char *pebble = pick({"c2997d", "b1886d"});
          double along = j + rand(),
            across = z + rand() * 4.52 - 2.26,
            wide = 0.13 + rand() * 0.287,
            deep = 0.084 + rand() * 0.134;
          box(
            pebble,
            along,
            0.038,
            across,
            wide,
            0.009,
            deep
          );
        }
      }
    for (int i = 0; i < 14; i++)
      soft(i % 2 ? "ce814d" : "c17643", 1 + (i - 6.5) * 0.501, 0.004, z, 0.492, 0.17, 6.592);
    for (double s : {-1.0, 1.0}) {
      for (int i = 0; i < 5; i++) {
        double u = 1 + (i - 2) * 1.659,
          v = z + s * 3.096;
        soft(wood, u, 0.48, v, 0.284, 1.297, 0.282);
        soft(cream, u, 1.162, v, 0.356, 0.181, 0.356);
      }
      for (double y : {0.429, 0.915}) soft("a45937", 1, y, z + s * 3.096, 6.795, 0.169, 0.15);
    }
  }
  for (auto [z, d] : {std::pair<double, double>{0, 14}, {-20, 14}, {20, 14}})
    block(1, z, 6.1, d);
  for (int k = 0; k < 100; k++) {
    double z = rand() * 52 - 26;
    if (abs(abs(z) - 10) < 3.35) continue;
    double s = rand() < 0.5 ? -1 : 1,
      x = 1 + s * 2.852;
    const char *stone = pick({"958975", "dac5a0", "8f8776"});
    double wide = 0.36 + rand() * 0.53,
      high = rand() * 0.69,
      deep = 0.397 + rand() * 0.72;
    bud(
      stone,
      x,
      -0.185,
      z,
      wide,
      high,
      deep
    );
    if (k % 3 == 0) floral(x + s * 0.58, 0, z, 6, 0.922);
    if (k % 4 == 0) tube("81b743", x - s * 0.854, -0.217, z, 0.597, 0.043, 0.687);
  }
  for (const Place &b : places) {
    if (!b.sign.empty()) {
      shopfront(b);
      continue;
    }
    house(b);
    for (int i = 0; i < 5; i++) {
      for (double s : {-1.0, 1.0}) {
        const char *slab = pick({"f9daaa", "ffdfa9", "e8bd8a"});
        double across = b.x + 0.55 * s + rand() * 0.104,
          askew = (rand() - 0.5) * 0.102;
        soft(
          slab,
          across,
          0.041,
          b.z + b.dir * (3.72 + 0.652 * i),
          1.026,
          0.086,
          0.596,
          0,
          0,
          askew
        );
      }
    }
    if (b.id == "home" || b.id == "aunt") {
      for (double s : {-1.0, 1.0}) fence(b.x + s * 2.789, b.z + b.dir * 4.865, 6);
      double x = b.x + 1.48,
        z = b.z + b.dir * 5.117;
      pole(wood, x, 0.685, z, 0.15, 1.37, 0.15);
      puff("c83833", x, 1.313, z, 0.616, 0.493, 0.639);
      soft("ff6842", x, 1.338, z + 0.306, 0.517, 0.397, 0.073);
      soft("712f33", x, 1.39, z + 0.351, 0.35, 0.069, 0.032);
      pole(cream, x + 0.319, 1.547, z, 0.043, 0.567, 0.043);
      soft(brass, x + 0.425, 1.793, z, 0.219, 0.159, 0.042);
      block(x, z, 0.45, 0.438);
    }
  }
  for (double x : {-11.9, -4.0, 5.7, 18.0}) for (double z : {-13.13, -6.833, 6.883, 13.192}) lamp(x==-4 && z==-13.13 ? -2.53 : x, z);
  for (const Vec3 &where : {
    Vec3{-4.916, 2.788, 0.984},
    {-13.12, 2.57, 1.141},
    {-4.8, -4, 1.34},

    {-30.8, -5.2, 1},
    {-18.12, -4, 1.17},
    {6, 2.2, 0.99},
    {5.74, -4, 1.33},
    {24.3, 4, 1.23},
    {18, -4.5, 1.1},
    {-5, -16, 1.28},
    {25, -14, 1.03},
    {-25, -15, 1.22},
    {6, 17, 1.09},
    {24, 16, 1.35},
    {-6, 18, 1.19},
    {-30.1, 12.6, .94},
  })
    tree(where[0]==-5 && where[1]==-16 ? -12.8 : where[0], where[1], where[2], true);
  for (int j = -26; j <= 26; j += 4) {
    {
      double z = -23 - rand() * 2,
        s = 1 + rand() * 0.83;
      // Open a sightline upstream. Keep every seeded tree and its draws
      // from the town generator so the rest of the town stays in place.
      if (abs(j) <= 6) tree(j < 0 ? j-7 : j+6, z-4, .72*s);
      else tree(j, z, s);
    }
    tree(j, 24, 1.44);
    {
      double s = 1 + rand() * 0.57;
      tree(j>=-6 && j<=14 ? -43 : -34.6, j, j > 0 && j < 14 ? 1. : s);
    }
    if (abs(j - 10) > 4) {
      double s = 1 + rand() * 0.56;
      tree(26, j, s);
    }
    for (double side : {-1.0, 1.0}) {
      double z = side * (35 + rand() * 5),
        high = 10 + rand() * 17;
      // Clear the wider park camera at the southern edge of town.
      if (j < -6 && side > 0) z += 12;
      if (side < 0 && abs(j) <= 10) z -= 53;
      bud("88bc64", j * 1.5, 0, z, 17, high, 18);
    }
  }
  // A low western ridge closes the view past the end of High Street.
  for (int j=-2; j<=2; j++) bud("85b968", -50, 0, j*14, 16, 13+3*cos(j*4), 20);
  tree(-30, 24, 1.32);
  tree(-30, -24, 1.32);
  parkGrounds();
  for (int i = 0; i < 950; i++) {
    double x = rand() * 50 - 25,
      z = rand() * 44 - 22;
    bool built = false;
    for (const Place &b : places)
      if (abs(b.x - x) < (b.sign.empty() ? 1.104 : 2.5) && abs(b.z - z) < 7) { built = true; break; }
    if (
      (abs(x - park.x) < 6.5 && abs(z - park.z) < 4.15) ||
      (abs(x - 8.55) < 2.4 && abs(z + 16) < 2.13) ||
      abs(abs(z) - 10) < 3.393 ||
      abs(abs(x) - 15) < 3.415 ||
      abs(x - 1) < 3.03 ||
      built
    )
      continue;
    if (i % 14 == 0) floral(x, 0, z, 6);
    else {
      wind = 0.027;
      for (int j = -1; j <= 1; j++) {
        const char *blade = pick({"c0d93e", "78b537", "8abd42"});
        double high = 0.141 + rand() * 0.171;
        tiny(
          blade,
          x + j * 0.075,
          0.078,
          z,
          0.064,
          high,
          0.061,
          -j * 0.39
        );
      }
      wind = 0;
    }
  }
  for (int i = 0; i < 55; i++) {
    double side = rand() > 0.5 ? 1 : -1;
    double x = -9 + side * (1.434 + rand() * 2.4),
      z = 5.21 + rand() * 1.411;
    if (i % 6 == 0) floral(x, 0, z, 6, 0.74);
    else {
      const char *bloom = pick({"fbe17e", "f9f5d2", "afd438"});
      bud(bloom, x, 0.109, z, 0.101, 0.107, 0.111);
    }
  }
  buildAdventureSites();
  // Walled garden and gate
  for (double x : {5.2, 11.9}) fence(x, -17.65, 21, PI / 2);
  fence(8.56, -22, 16);
  world->groups.push_back({8.55, -13.36, 3.129, 0.52, 3.41, "arch"});
  for (double s : {-1.0, 1.0}) {
    fence(8.55 + s * 2.26, -13.367, 5);
    groupID = "arch";
    soft(wood, 8.55 + s * 1.116, 1.46, -13.37, 0.24, 2.92, 0.24);
    for (int i = 0; i < 10; i++) {
      double across = 8.55 + s * 1.11 + rand() * 0.264 - 0.13;
      bud(leaf, across, i * 0.291, -13.33, 0.458, 0.458, 0.43);
    }
    groupID = noGroup;
    for (int i = 0; i < 8; i++) floral(8.55 + s * 2.34, 0, -14.21 - i * 0.975, 13, 1.3);
  }
  groupID = "arch";
  soft(wood, 8.55, 2.954, -13.38, 2.981, 0.241, 0.447);
  for (int j = -5; j <= 5; j++) {
    bud(leaf, 8.55 + j * 0.25, 3.073, -13.39, 0.62, 0.61, 0.61);
    petal(8.55 + j * 0.25, 3 + sin(j) * 0.14, -13.083, j % 2 ? rose : milk, 1.25);
  }
  groupID = noGroup;
  groupObject(
    8.55,
    -19.8,
    1.2,
    1.81,
    3.2,
    [&] {
      soft(wood, 8.55, 1.5, -20.3, 0.266, 3, 0.266);
      soft(wood, 8.55, 2.97, -19.8, 0.254, 0.203, 1.41);
      part("pot", brass, 8.55, 2.285, -19.35, 1.186, 1.098, 1.186, PI);
      tube("fda418", 8.55, 1.74, -19.35, 1.28, 0.138, 1.28);
      petal(8.55, 2.39, -18.818, milk, 1.65);
      block(8.55, -19.89, 1.18, 1.69);
    },
    "bell"
  );
  world->lights.push_back({8.55, 2.68, -18, 4.4});
  hillScenery();
  upstreamRidge();
  return finish();
}
World *inside(const Place &b) {
  begin(true);
  const Colour c = b.trim;
  box("724439", 0, -0.46, 0, 10, 0.85, 9);
  for (int i = 0; i < 18; i++) soft(i % 2 ? "e1a767" : "eab479", 0, -0.071, i * 0.5 - 4.25, 9.96, 0.14, 0.493);
  box(b.wall, 0, 2.4, -4.55, 10, 4.8, 0.28);
  for (double s : {-1.0, 1.0}) {
    box(b.wall, s * 4.99, 1.1, 0, 0.19, 2.22, 9.1);
    soft(c, s * 4.99, 2.211, 0, 0.25, 0.153, 9.1);
    at(s * 2.77, 0, -4.39, 0, [&] { windowPane(0, 2.873, c, 1.32); });
    soft(wood, s * 4.84, 0.205, 0, 0.16, 0.401, 9.1);
    part("pot", "c66341", s * 4.16, 0.47, -3.57, 0.98, 0.919, 0.98);
    floral(s * 4.16, 0.859, -3.57, 30, 1.7);
  }
  box(cream, 0, 0.191, -4.331, 9.834, 0.392, 0.18);
  box(c, 0, 0.028, 4.012, 2.342, 0.061, 0.853);
  for (int j = -1; j <= 1; j++) box(cream, 0, 0.066, 4.017 + j * 0.22, 1.992, 0.03, 0.047);
  tube(c, 0, 0.021, 0.724, 5.43, 0.037, 3.499);
  tube(milk, 0, 0.043, 0.724, 5.114, 0.021, 3.32);
  tube(c, 0, 0.055, 0.724, 4.887, 0.02, 3.09);
  world->lights.push_back({0, 3.2, 1.04, 3.46});
  world->lights.push_back({-3, 2.3, -2, 3.4});
  world->lights.push_back({3.6, 2, -3.1, 3.2});
  soft(wood, 0, 3.409, -4.283, 1.879, 1.567, 0.149);
  soft("96cdd6", 0, 3.409, -4.186, 1.666, 1.377, 0.063);
  ball(brass, 0.318, 3.643, -4.111, 0.59, 0.59, 0.07);
  for (double j : {-1.0, 1.0}) bud("73ac5f", j * 0.315, 3.154, -4.113, 0.922, 0.634, 0.111);
  bool home = b.theme == "home";
  for (double s : {-1.0, 1.0}) {
    double x = 2.53 * s;
    if (home && s < 0) {
      puff(wood, x, 0.403, -2.343, 2.579, 0.827, 3.386);
      puff(milk, x, 0.879, -2.343, 2.542, 0.489, 3.345);
      puff(c, x, 1.084, -1.769, 2.593, 0.425, 2.228);
      puff(milk, x, 1.198, -3.291, 1.994, 0.351, 0.934);
      soft(wood, x, 0.992, -3.987, 2.55, 1.975, 0.225);
      block(x, -2.34, 2.64, 3.44);
    } else {
      soft(wood, x, 0.566, -3.039, 2.799, 1.157, 1.165);
      soft("f4c186", x, 1.214, -3.039, 2.957, 0.147, 1.237);
      for (double j : {-1.0, 1.0}) {
        soft(b.roof, x + j * 0.67, 0.612, -2.451, 1.219, 0.897, 0.086);
        ball(brass, x + j * 0.607, 0.679, -2.349, 0.113, 0.121, 0.142);
      }
      block(x, -3.039, 2.802, 1.237);
      if (b.theme == "music") {
        at(x - s*.59, 1.3, -3, 0, [&] { drum(b.trim); });
        at(x + s*.48, 1.3, -3, 0, [&] { ukulele(s < 0 ? "e94e44" : "ffac2f"); }, 0, -s*.16, .85);
      } else if (b.theme == "greens" || b.theme == "art") {
        for (int j=-1;j<=1;j++)
          at(x + j*.77, 1.31, -3, 0, [&] { produce(b.theme, j+1); });
      } else if (b.theme == "bike") {
        double wide = 0.951 + rand();
        ring(ink, x, 1.966, -3, wide, 1.335);
      } else if (b.theme == "cafe")
        for (int j = -2; j <= 2; j++) {
          bud("da812d", x + j * 0.495, 1.447, -3.071, 0.479, 0.415, 0.75);
          for (int k = -1; k <= 1; k++)
            bud("ffc67d", x + j * 0.495, 1.613, -3.071 + k * 0.166, 0.256, 0.075, 0.068, 0.02, 0, 0.35);
        }
      else if (b.theme == "home") {
        tube("eeb565", x, 1.582, -3.069, 0.191, 0.587, 0.193);
        part("pot", "ffdd89", x, 2.033, -3, 0.975, 0.716, 0.984, PI, 0, 0, 0.81);
      } else
        for (int j = -4; j <= 4; j++) {
          double h = 0.4 + rand() * 0.56;
          const Colour spine = pick<Colour>({cream, "dd6542", "508187", "ecaa3a", "b1bd69"});
          soft(
            spine,
            x + j * 0.264,
            1.29 + h * 0.5,
            -3,
            0.229,
            h,
            0.704
          );
        }
    }
  }
  if (b.price) shopCounter(b);
  if (b.theme == "bike") {
    Ride display;
    display.x = 2.74;
    display.z = 0;
    display.yaw = 1.57;
    display.spin = 0;
    display.i = 2;
    display.type = "bike";
    vehicle(display);
  } else if (b.theme == "art") {
    easel();
  } else if (b.theme == "music") {
    uprightPiano();
  } else {
    tube(wood, 2.873, 0.542, 0.137, 0.394, 1.108, 0.39);
    tube("cd8041", 2.873, 1.136, 0.137, 2.359, 0.168, 2.359);
    block(2.87, 0.137, 2.186, 2.186);
    tube(milk, 2.749, 1.284, 0.245, 0.911, 0.103, 0.911);
    for (int j = 0; j < 4; j++)
      ball(
        j % 2 ? rose : brass,
        2.749 + 0.239 * sin(j * 1.6),
        1.448,
        0.245 + 0.231 * cos(j * 1.6),
        0.361,
        0.362,
        0.365
      );
  }
  return finish();
}
// Quest rewards pop up above Pip, then fall away as glints.
void reward(double t) {
  double age = t - rewardTime;
  if (age > 2.48 || indoor || dialog) return;
  double u = clamp(age / 2.48),
    size = clamp(u * 9) * clamp((1 - u) * 4);
  if (size <= 0) return;
  at(
    hero.x,
    3.54 + 0.257 * sin(u * PI),
    hero.z,
    yaw + u * TAU,
    [&] {
      if (stage == 1) drawPick();
      else if (stage == 6) jewel(0, 0, 0, 0.93);
      else if (stage == 7) drawSword();
      else if (stage == 2) bud("bcdbe8", 0, 0, 0, 0.77, 0.63, 0.66);

      for (int i = 0; i < 24; i++) {
        double h = i * 2.399;
        tiny(
          i % 3 ? "ffdb44" : "ffffff",
          cos(h) * (0.84 + u),
          sin(h) * (0.771 + u) - u * u * 2,
          sin(i * 35),
          0.061,
          0.17,
          0.067,
          h + u * 7,
          0,
          0,
          1.44,
          6
        );
      }
    },
    0,
    -0.584 + sin(u * 4) * 0.29,
    size
  );
}
void details(double t) {
  reward(t);
  if (world->room) {
    if (!includes(cards, indoor->id)) {
      at(
        0,
        1.37 + 0.125 * sin(t * 3.15),
        -2.42,
        0.34 * sin(t * 1.51),
        [&] {
          soft("fff5ca", 0, 0, 0, 1.124, 0.724, 0.083);
          for (double s : {-1.0, 1.0}) soft("d9a269", s * 0.227, 0.114, 0.049, 0.618, 0.037, 0.033, s * 0.676);
          ball(rose, 0, -0.052, 0.077, 0.211, 0.211, 0.04);
          for (int i = 0; i < 6; i++)
            tiny(
              "ffdb55",
              cos(t + i) * 0.714,
              sin(t * 2 + i * 2) * 0.596,
              0.12,
              0.041,
              0.088,
              0.036,
              0,
              0,
              0,
              1.27
            );
        },
        0,
        0.086
      );
    }
    return;
  }
  for (int j = 0; j < 84; j++) {
    double z = mod(j * 7.163 + t * 0.72, 56) - 28;
    if (abs(abs(z) - 10) < 3.4) continue;
    bud(
      "acf4ef",
      1 + sin(j * 15.33) * 2.24,
      -0.221,
      z,
      0.03 + 0.055 * abs(sin(j + t)),
      0.016,
      0.212 + 0.435 * abs(cos(j)),
      0,
      0,
      0,
      0.19
    );
  }
  adventureDetails(t);
  ball(brass, 8.55, 1.512, -19.35, 0.395, 0.464, 0.398);
  for (int j = 0; j < 46; j++) {
    double x = hero.x + mod(j * 4.287 - hero.x + 120 + sin(t * 0.522 + j), 20) - 10;
    double z = hero.z + mod(j * 1.38 - hero.z + 120, 20) - 10;
    bool night = hour > 18 || hour < 6;
    if (hypot(x - focus[0], z - focus[2]) < 2.29) continue;
    tiny(
      night ? "fff381" : "fff6ad",
      x,
      2.04 + sin(j * 37 + t * 0.44) * 1.69,
      z,
      0.049,
      0.053,
      0.05,
      0,
      0,
      0,
      night ? 3.7 : 0.284,
      6
    );
  }
  for (int j = 0; j < 6; j++) {
    double x = 8.6 + sin(t * 0.76 + j * 11) * 2.73,
      z = -17 + cos(t * 0.483 + j * 4) * 2.59;
    if (j < 2) {
      x = -9 + cos(t * 0.54 + j * 3) * 3.3;
      z = 5 + sin(t * 0.67 + j * 9);
    }
    for (double s : {-1.0, 1.0})
      bud(
        j % 2 ? "fff485" : "ff9056",
        x + 0.067 * s,
        1.213 + 0.433 * cos(t * 1.41 + j),
        z,
        0.172,
        0.038,
        0.149,
        s * sin(t * 21 + j),
        0,
        0,
        -0.27
      );
  }
}

// What stop() puts back (keep.h).
static const Kept kept_scenery{world, exterior, worlds, serial};
} }  // namespace bb
