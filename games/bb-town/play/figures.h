// The figures: the named colours they share, the flower (petal), every
// character (critter: legs, body, arms, what Pip carries and wears, head,
// ears, hats, face) and the bikes and cars (vehicle). Each is drawn from
// parts in the space of whatever it is inside of, so the order of the parts
// and of the nested at(...) calls here is the picture.
#pragma once
#include "model.h"

namespace bb { namespace {

const Colour ink = "382639",
  milk = "fff9e3",
  rose = "ff8073",
  brass = "ffb528",
  leather = "864028";
void petal(double x, double y, double z, const Colour &color, double size) {
  at(
    x,
    y,
    z,
    0,
    [&] {
      // i is a number, as it was: the first petal's turn is -0, not 0.
      for (double i = 0; i < 6; i++)
        bud(color, sin((i * PI) / 3) * 0.08, cos((i * PI) / 3) * 0.08, 0, 0.116, 0.14, 0.075, (-i * PI) / 3);
      bud("ffbc21", 0, 0, 0.045, 0.11, 0.11, 0.07);
    },
    0,
    0,
    size);
}
void critter(const Critter &o, double t, const Text &mode, const Text &riding, double mood) {
  const Colour fur = o.fur, coat = o.coat, accent = o.accent;
  const Text &kind = o.kind;
  const int i = o.i.value_or(13);
  const double scale = o.scale;
  const bool pip = o.name == hero.name;
  if (pip) pipStart = (int)batch.size();
  double moving = clamp(abs(o.speed) / 2),
    phase = o.step,
    walk = sin(phase) * moving,
    breath = sin(t * 3.35 + i * 1.5);
  Face &face = expression(o, t, mode, moving);
  if (!pip && !hasArg("--full-faces")) {
    // Estimate the projected width of an eye. Hysteresis avoids flicker
    // when a resident stands on the threshold. Keep speech close-ups full.
    const double depth = project(o.x, 1.6*scale, o.z)[2];
    const double pixels = innerHeight * .334 * scale / max(.1, depth);
    face.far = !dialog && pixels < (face.far ? 10.5 : 9.);
  }
  bool talk = mode == "talk",
    wave = mode == "wave",
    happy = mode == "happy";
  double jump = happy && riding.empty() ? max(0, sin(t * 6)) : 0;
  double bounce = (1 - abs(cos(phase))) * 0.082 * moving + breath * 0.016 + jump * 0.31;
  bool worry = mode == "talk" && dialog && dialog->advance && stage == 4;
  bool car = riding == "car",
    bike = riding == "bike";
  double stamp = t + i * 7.23;
  at(
    o.x - (car ? 0.172 : bike ? 0.196 : 0) * sin(o.yaw),
    elevation(o.z) + (car ? 0.696 : bike ? 0.413 : 0),
    o.z - (car ? 0.172 : bike ? 0.196 : 0) * cos(o.yaw),
    o.yaw,
    [&] {
      for (double s : {-1.0, 1.0}) {
        double z = s * walk * 0.28,
          y = 0.155 + max(0, -cos(phase) * s) * 0.19 * moving + jump * 0.31;
        if (riding == "swing") {
          y = .14 + .17 * cos(phase);
          z = .57 + .09 * cos(phase);
        } else if (bike) {
          y = 0.12 + s * cos(phase) * 0.16;
          z = 0.1 + s * sin(phase) * 0.16;
        }
        rod(coat, {0.19 * s, 0.58 + bounce, 0}, {0.205 * s, y, z}, 0.208, "tube");
        puff(
          pip && armour >= 1 ? Colour(plate) : leather,
          0.205 * s,
          y,
          z + 0.046,
          0.318,
          0.26,
          0.43,
          0,
          -walk * s * 0.19);
        puff(
          pip && armour >= 1 ? trimGold : Colour("633943"),
          0.205 * s,
          y - 0.084,
          z + 0.052,
          0.32,
          0.102,
          0.436,
          0,
          -walk * s * 0.19);
      }
      at(
        0,
        0.65 + bounce,
        0,
        0,
        [&] {
          if (!(pip && crafted && reflective && armour >= 2)) puff(coat, 0, -0.014, 0, 0.89, 0.86, 0.75);
          ball(fur, 0, -0.12, -0.393, 0.34, 0.34, 0.33);
          puff(milk, 0, 0.14, 0.168, 0.62, 0.43, 0.44);
          puff(coat, 0, -0.015, 0.28, 0.5, 0.44, 0.29);
          for (double s : {-1.0, 1.0}) {
            soft(coat, 0.235 * s, 0.16, 0.382, 0.098, 0.354, 0.073, -s * 0.09);
            ball(brass, 0.23 * s, 0.047, 0.435, 0.082, 0.082, 0.045);
            bool reach = (wave || talk) && s == 1;
            double theta = reach ? 1.79 + 0.23 * sin(t * 9) : happy ? 2 : 0.29 + 0.07 * breath;
            if (!riding.empty()) theta = 0.38;
            double x = (0.387 + sin(theta) * (reach ? 0.58 : 0.398)) * s,
              y = 0.135 - cos(theta) * 0.42,
              z = !riding.empty() ? (bike ? 0.644 : 0.528) : reach ? 0.384 : -walk * s * 0.31 + 0.054;
            if (riding == "swing") { x = s*.85; y = .14; z = 0; }
            if (riding == "roundabout") { x = s*.75; y = .36; z = -.32; }
            if (pip && s == 1 && riding.empty() && (stage == 1 || stage >= 7)) {
              double swing = mining ? sin(clamp((t - mining->start) / 0.72) * PI) : battle && battle->swing ? battle->swing : 0;
              const double extendedPick = crafted && reflective && stage == 1 ? 1 - swing : 0;
              x = 0.681 + 0.139 * swing + 0.263 * extendedPick;
              y = 0.042 + swing * 0.237 + 0.025 * extendedPick;
              z = 0.285 + swing * 0.413;
              // The script handed at() the function itself: `stage === 1 ?
              // drawPick : drawSword`, the sword called with no argument.
              at(
                x,
                y,
                z,
                0,
                [&] {
                  if (stage == 1) drawPick();
                  else drawSword();
                },
                0.11 + swing * 1.243,
                -0.45 + 0.18 * swing - 0.302 * extendedPick);
            }
            if (pip && crafted && reflective && armour >= 2 && riding.empty() && !reach && s == -1) {
              x *= 1.18;
              y += 0.047;
            }
            rod(coat, {0.35 * s, 0.166, 0}, {x, y, z}, 0.218, "tube");
            ball(coat, 0.39 * s, 0.128, 0, 0.263, 0.28, 0.29);
            ball(fur, x, y, z, 0.259, 0.268, 0.27);
            ball(fur, x - s * 0.1, y + 0.039, z + 0.05, 0.123, 0.145, 0.135);
          }
          if (kind == "fox") foxTail(t);
          if (i == 7) {
            puff("784236", 0, -0.047, 0.323, 0.749, 0.673, 0.311);
            soft("f8a546", 0, 0.025, 0.488, 0.381, 0.132, 0.025);
          }
          if (pip && armour >= 2) kitBody();
          else if (pip) {
            puff("b06532", 0, 0.063, -0.398, 0.718, 0.74, 0.392);
            puff("f1a832", 0, 0.059, -0.435, 0.676, 0.666, 0.39);
            puff("ffc347", 0, 0.207, -0.567, 0.661, 0.288, 0.194);
            ball(leather, 0, 0.124, -0.673, 0.11, 0.115, 0.055);
            for (double s : {-1.0, 1.0}) soft("de8932", s * 0.344, 0.165, 0.24, 0.103, 0.45, 0.157, s * 0.14);
          }
          puff(accent, 0, 0.327, 0.015, 1.002, 0.254, 0.91);
          puff(accent, 0.391, 0.199, 0.38, 0.19, 0.389, 0.128, 0.38);
          ball(accent, 0.311, 0.298, 0.425, 0.228, 0.214, 0.175);
          double nod = (talk ? 0.046 * sin(t * 14) : 0.033 * breath) + walk * 0.027;
          at(
            0,
            0.89 + 0.018 * breath,
            0,
            face.head + 0.019 * sin(stamp * 1.6) * (1 - moving),
            [&] {
              puff(fur, 0, 0, 0, 1.54, 1.285, 1.236);
              for (double s : {-1.0, 1.0}) {
                double bend = -s * ((worry ? 0.51 : 0.18) + 0.077 * sin(stamp * 3.35 + s) + 0.14 * abs(walk));
                if (kind == "bun") {
                  at(
                    0.345 * s,
                    0.46,
                    0,
                    0,
                    [&] {
                      puff(fur, 0, 0.358, 0, 0.426, 0.919, 0.384);
                      puff("ffaaa0", 0, 0.378, 0.15, 0.245, 0.663, 0.117);
                    },
                    -0.16 + sin(phase) * moving * 0.22,
                    bend);
                } else if (kind == "fox") foxEars(s);
                else if (kind == "cat") {
                  part("cone", fur, s * 0.51, 0.631, 0, 0.63, 0.66, 0.684, -s * 0.32);
                  part("cone", "f88884", s * 0.541, 0.69, 0.152, 0.335, 0.36, 0.343, -s * 0.32);
                  for (int j = 0; j < 2; j++)
                    bud(
                      "8d5840",
                      s * 0.68,
                      -0.076 + j * 0.12,
                      0.409,
                      0.21,
                      0.048,
                      0.05,
                      -s * 0.16,
                      0,
                      s * 0.9);
                } else {
                  ball(fur, s * 0.536, 0.526, 0, 0.51, 0.527, 0.35);
                  ball("814435", s * 0.544, 0.567, 0.127, 0.311, 0.314, 0.137);
                }
              }
              if (pip && armour >= 3) drawHelm();
              if (i == 7) {
                for (double s : {-1.0, 1.0}) {
                  tube(navy, 0.316 * s, 0.513, 0.374, 0.364, 0.288, 0.364, 0, PI / 2);
                  tube("61b7cb", 0.316 * s, 0.513, 0.528, 0.267, 0.06, 0.267, 0, PI / 2);
                }
              }
              if (i == 0 || i == 1 || i == 6) petal(0.54, 0.51, 0.411, accent, 2.15);
              if (i == 2 || i == 7 || i == 4) {
                ball(accent, 0, 0.545, -0.037, 1.35, 0.454, 1.12);
                puff(accent, 0, 0.551, 0.492, 1.06, 0.111, 0.59);
                ball(brass, 0, 0.774, 0, 0.135, 0.1, 0.135);
              }
              if (i == 8) {
                for (int s : {-1,1}) {
                  rod(navy, {s*.73,.02,0}, {s*.55,.52,0}, .097);
                  rod(navy, {s*.55,.52,0}, {0,.706,0}, .097);
                  puff(navy, s*.697, .015, .02, .275, .56, .482);
                  puff(accent, s*.776, .015, .02, .284, .46, .41);
                  ball(brass, s*.897, .015, .02, .074, .221, .215);
                }
              }
              if (i == 11) {
                puff(coat, -.09, .63, .16, 1.21, .36, 1.02, .18);
                bud(coat, -.1, .84, .16, .115, .19, .12, -.2);
              }
              drawEyes(o, face, t, breath);
              if (i == 3) rod("95634f", {-0.062, 0.084, 0.734}, {0.062, 0.084, 0.734}, 0.026);
              ball(kind == "bear" ? "56303a" : "9d4343", 0, -0.081, 0.629, 0.121, 0.08, 0.078);
              drawMouth(o, face, mode, mood, t);
            },
            // Keep Pip looking ahead while the seat tips through the arc.
            nod - 0.065 - face.tilt + (riding == "swing" ? .55 * o.lean : 0),
            (talk ? 0.083 * sin(t * 5.7) : 0.044 * sin(stamp * 2.2)) - 0.065 * walk);
        },
        0,
        walk * 0.064);
    },
    0,
    0,
    scale * (car ? 0.79 : 1));
}
void vehicle(const Ride &v, bool active, double) {
  bool car = v.type == "car";
  const Colour paint = v.i == 2 ? "409d9d" : "eb503b",
    frame = v.i == 1 ? "eb695b" : "3aacc2";
  // The script's `car ? [-1, 1] : [0]`: a wheel each side, or one in the middle.
  const double sides[2] = {car ? -1.0 : 0.0, 1};
  const int sideCount = car ? 2 : 1;
  at(
    v.x,
    elevation(v.z),
    v.z,
    v.yaw,
    [&] {
      for (double s : {-1.0, 1.0}) {
        for (int n = 0; n < sideCount; n++) {
          const double side = sides[n];
          at(
            side * 0.826,
            car ? 0.38 : 0.41,
            s * (car ? 0.939 : 0.775),
            0,
            [&] {
              part("tyre", "383246", 0, 0, 0, 0.805, car ? 0.68 : 0.275, 0.805, PI / 2);
              part("ring", milk, 0, 0, 0, 0.627, car ? 0.74 : 0.221, 0.627, PI / 2);
              if (car) {
                tube("5a5360", 0, 0, 0, 0.518, 0.303, 0.518, PI / 2);
                tube(brass, side * 0.166, 0, 0, 0.332, 0.063, 0.332, PI / 2);
              } else for (int j = 0; j < 6; j++) pole("dbd6bb", 0, 0, 0, 0.016, 0.65, 0.016, 0, (j * PI) / 6);
              tube("825751", 0, 0, 0, 0.136, car ? 0.42 : 0.202, 0.136, PI / 2);
            },
            v.spin);
        }
      }
      if (car) {
        puff(paint, 0, 0.676, 0, 1.92, 0.733, 2.979);
        puff(paint, 0, 0.938, 0.946, 1.875, 0.442, 1.09);
        puff("663642", 0, 1.046, -0.194, 1.57, 0.19, 1.487);
        puff("f6ac6e", 0, 1.18, -0.694, 1.286, 0.76, 0.239);
        for (double s : {-1.0, 1.0}) {
          soft(milk, 0, 0.62, s * 1.48, 1.88, 0.19, 0.169);
          for (double j : {-1.0, 1.0})
            tube(
              s == 1 ? "fff1a6" : "ff6726",
              j * 0.626,
              0.926,
              s * 1.454,
              0.322,
              0.104,
              0.322,
              0,
              PI / 2,
              0,
              s == 1 ? 1 : 0.29);
          soft(paint, s * 0.868, 1.072, -0.215, 0.17, 0.29, 1.59);
          rod(milk, {s * 0.798, 1.117, 0.72}, {s * 0.741, 1.539, 0.496}, 0.087);
        }
        soft(milk, 0, 1.539, 0.496, 1.566, 0.081, 0.085);
        puff("512f39", 0, 0.857, 1.49, 0.626, 0.177, 0.057);
        for (int k = -2; k <= 2; k++) soft(milk, k * 0.102, 0.856, 1.52, 0.036, 0.148, 0.031);
        ring("573539", 0, 1.21, 0.36, 0.476, 0.476, 0.374, 0, 1);
      } else {
        const Vec3 a = {0, 0.428, -0.775},
          b = {0, 0.412, -0.075},
          c = {0, 0.933, -0.29},
          d = {0, 0.98, 0.598};
        const Vec3 pairs[6][2] = {
          {a, b},
          {a, c},
          {b, c},
          {b, d},
          {d, {0, 0.407, 0.775}},
          {d, {0, 1.217, 0.536}},
        };
        for (const auto &pair : pairs)
          rod(frame, pair[0], pair[1], 0.086);
        rod(leather, {-0.456, 1.256, 0.514}, {0.456, 1.256, 0.514}, 0.071);
        puff(leather, 0, 0.973, -0.273, 0.39, 0.119, 0.503);
        tube(brass, 0.294, 1.343, 0.522, 0.118, 0.103, 0.118);
        for (double s : {-1.0, 1.0})
          pole(
            leather,
            0.15 * s,
            0.411 + s * 0.179 * cos(v.spin),
            -0.05 + s * 0.179 * sin(v.spin),
            0.075,
            0.19,
            0.075,
            PI / 2);
        part("pot", "cf8c4b", 0, 1.0, 0.87, 0.561, 0.42, 0.537);
        tube("e6b764", 0, 1.17, 0.87, 0.59, 0.088, 0.56);
        for (double j = -1; j < 2; j++) petal(j * 0.14, 1.26 + 0.068 * cos(j * 3), 0.921, j ? milk : rose, 0.94);
      }
    },
    0,
    active ? -(v.lean ? v.lean : 0.0) : 0);
}
} }  // namespace bb
