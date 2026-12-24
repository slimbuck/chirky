// Ember's lair: the encounter's state and rules (the storm's volleys, the
// shield, the notes that answer a puzzle), its camera, the cave it happens in,
// and the drawing of Ember, the fire, the notes and Pip.
// (Script lines 3604-4124.)
#pragma once
#include "model.h"

namespace bb { namespace {

// The arena has its own clock. A reload during the encounter puts Pip at
// the entrance with all earned equipment. No battle state leaks into town.
std::optional<Battle> battle;
static World *caveWorld = nullptr;
static const std::array<double, 6> answerSong = {392, 587, 494, 587, 784, 988};
static const Critter dragonStyle = [] {
  Critter o;
  o.name = "Ember";
  o.i = 12;
  o.kind = "dragon";
  o.fur = "4fc6ad";
  o.x = 0;
  o.z = -3;
  o.yaw = 0;
  return o;
}();
double battleWidth() {
  return clamp((innerWidth / innerHeight) * 5.04, 2.38, 4.45);
}
void enterBattle() {
  if (stage < 7 || armour != 3) return;
  route = {};
  keys = Keys();
  stick = {0, 0};
  hero.speed = 0;
  if (!caveWorld) caveWorld = buildCave();
  world = caveWorld;
  resetBattle();
  performLine(emberLines[0], true);
  save();
}
void resetBattle() {
  performances.erase(*dragonStyle.i);
  battle = Battle();
  battle->mode = "ready";
  battle->clock = 0;
  battle->dodges = 0;
  battle->verse = stage > 7 ? 6 : 3;
  battle->hits = 0;
  battle->phase = "wind";
  battle->phaseTime = 0;
  battle->round = 0;
  battle->shots = {};
  battle->zones = {};
  battle->shield = 0;
  battle->swing = 0;
  battle->hurt = 0;
  battle->flash = 0;
  battle->spark = 0;
  hero.x = 0;
  hero.z = 3.74;
  hero.yaw = PI;
  hero.speed = 0;
  opening = true;
}
void leaveBattle() {
  closeWish();
  const bool won = battle->mode == "won";
  battle = std::nullopt;
  world = exterior;
  hero.x = special.cave.x;
  hero.z = special.cave.z + .7;
  hero.yaw = yaw = orbit = 0;
  hero.speed = 0;
  tilt = 0.37;
  zoomSet = 11.36;
  opening = true;
  keys = Keys();
  stick = {0, 0};
  if (won && stage == 7) advanceQuest();
  save();
}
void battleAction() {
  Battle &b = *battle;
  if (b.mode == "won") {
    if (b.thanked) leaveBattle();
    return;
  }
  if (b.mode == "ready") {
    stopSpeech();
    b.mode = "fight";
    newVolley();
  } else if (b.mode == "fight" && b.phase == "wind" && b.shield == 0) {
    b.shield = 1;
    tone(660, 0.48);
  }
}
// The storm waits between sneezes. Correct answers release two notes,
// so every pair of notes removes a crystal from the orbit around Ember.
void deliverNotes() {
  Battle &b = *battle;
  b.phase = "song";
  b.phaseTime = 0;
  b.mode = "fight";
  b.sent = 0;
}
void newVolley() {
  Battle &b = *battle;
  b.shield = 0;
  b.phase = "wind";
  b.phaseTime = 0;
  const double size = 1.37 + 0.07 * min(3, b.round);
  b.zones = {Zone{hero.x, hero.z, size}};
  if (b.round > 0)
    b.zones.push_back(Zone{
      hero.x > 0 ? -battleWidth() * 0.58 : battleWidth() * 0.58,
      hero.z > 2.4 ? 1.13 : 3.95,
      1.29,
    });
  if (b.round > 1) b.zones.push_back(Zone{hero.x * 0.4, hero.z > 2.4 ? 0.45 : 4.74, 1.05});
  tone(156, 0.41, 0.054, 0, "triangle");
}
void updateEncounter(double dt) {
  Battle &b = *battle;
  b.clock += dt;
  b.hurt = max(0, b.hurt - dt);
  b.flash = max(0, b.flash - dt);
  b.swing = max(0, b.swing - 2.76 * dt);
  if (b.mode == "won" && !b.thanked && b.clock - b.victory > 3.05) {
    b.thanked = true;
    performLine(emberLines[1], true);
  }
  if (b.mode != "fight") {
    hero.speed = 0;
    return;
  }
  motion(dt);
  hero.x = clamp(hero.x, -battleWidth() + 0.01, battleWidth() - 0.01);
  hero.yaw = PI + atan2(hero.x, hero.z + 3);
  b.phaseTime += dt;
  // This wind is the length of the wind-up; it hides the drawing kit's.
  const double wind = 2.65 - 0.2 * b.round;
  b.progress = clamp(b.phaseTime / wind);
  if (b.phase == "wind" && b.phaseTime >= wind) {
    b.phase = "fire";
    b.phaseTime = 0;
    tone(90, 0.42, 0.09, 0, "triangle");
    bool inside = false;
    for (const Zone &p : b.zones)
      if (dist(hero, p) <= p.r) {
        inside = true;
        break;
      }
    if (b.shield || !inside) {
      b.dodges++;
      tone(784, 0.4);
    } else {
      b.hurt = 0.35;
      tone(196, 0.33, 0.04);
    }
  } else if (b.phase == "fire" && b.phaseTime > 0.52) {
    b.zones = {};
    b.shield = 0;
    b.mode = "listen";
    b.phase = "open";
    openWish(wishes[b.verse + b.round]);
    return;
  } else if (b.phase == "song") {
    if (b.sent < 2 && b.phaseTime >= b.sent * 0.4) {
      b.swing = 1;
      b.shots.push_back(Shot{hero.x, hero.z, b.clock, true});
      tone(answerSong[b.round * 2 + b.sent], 0.65, 0.078);
      b.sent++;
    }
    if (b.phaseTime > 1.34 && b.round < 2) {
      b.round++;
      newVolley();
    }
  }
  std::vector<Shot> kept;
  for (const Shot &shot : b.shots) {
    if (b.clock - shot.born < 0.36) {
      kept.push_back(shot);
      continue;
    }
    b.hits++;
    b.flash = 0.33;
    tone(answerSong[b.hits - 1] * 1.5, 0.61, 0.058);
    if (b.hits == 6) {
      b.mode = "won";
      b.victory = b.clock;
      performLine("", false, &singing.find("Ember")->second);
      for (int i = 0; i < (int)melody.size(); i++) {
        const int n = melody[i];
        tone(sounds[n] / 2, 1.1, 0.07, 0.08 + 0.54 * i, "triangle");
      }
    }
  }
  b.shots = kept;
}
void battleCamera() {
  double d = clamp((10.6 * innerHeight) / innerWidth, 18.7, 27.9);
  if (innerWidth < innerHeight) d = max(18.6, d);
  yaw = 0;
  Battle &b = *battle;
  // Ease into the face-to-face view and back as the song resumes.
  b.closeUp = mix(b.closeUp ? b.closeUp : 0, wish ? 1 : 0, 0.17);
  pitch = mix(0.488, 0.32, b.closeUp);
  zoom = d;
  focus = {0, mix(1.82, 2.22, b.closeUp), 0.33};
  eye = {0, focus[1] + d * sin(pitch), focus[2] + d * cos(pitch)};
  MatD perspective, look;
  mat4::perspectiveZO(perspective, 0.648, innerWidth / innerHeight, 0.1, 105);
  mat4::lookAt(look, eye, focus, {0, 1, 0});
  mat4::multiply(vp, perspective, look);
  opening = false;
}
World *buildCave() {
  begin(true);
  box("302a52", 0, -0.97, 0, 80, 0.66, 80);
  tube("373653", 0, -0.374, 0, 18, 0.668, 18);
  tube("666080", 0, -0.26, 0, 16.67, 0.515, 16.67);
  tube("43415f", 0, -0.09, 0, 15.9, 0.179, 15.9);
  tube("5d5e83", 0, -0.052, 0, 14.8, 0.136, 14.8);
  for (int i = 0; i < 36; i++) {
    double a = (TAU * i) / 36;
    at(0, 0, 0, a, [&] {
      soft(i % 3 == 0 ? "ffb452" : "8884a6", 0, 0.026, 7.63, 0.82, 0.041, 0.186);
      soft("797899", 0, 0.024, 5.976, 0.099, 0.016, 2.631);
      if (i % 3 == 0) soft("e8ba81", 0, 0.034, 6.37, 0.433, 0.022, 0.433, 0, 0, 0.785, 0.29);
    });
  }
  for (double r : {4.8, 6.99}) {
    for (int i = 0; i < 48; i++)
      at(0, 0, 0, (i * PI) / 24, [&] { box("9790af", 0, 0.032, r, r * 0.135, 0.018, 0.069); });
  }
  // Jagged basalt, faceted crystal clusters and seams of moonlight.
  for (int i = 0; i < 49; i++) {
    double a = ((double)i / 48 - 0.5) * 4.11;
    double r = 10.84 + rand() * 1.23,
      x = r * sin(a),
      z = -r * cos(a),
      h = 3 + rand() * 6.85;
    if (z > 0) h *= 0.33;
    // pick() draws from the generator: before the other arguments, as written.
    const char *basalt = pick({"312b55", "433967", "292843", "534274"});
    pole(basalt, x, h * 0.5 - 0.62, z, 2.81, h, 3.077, 0.108 * sin((double)i));
    if (i % 3 == 0) {
      for (double j = -1; j <= 1; j++) {
        const char *c = i % 2 ? "7467cf" : "24aabf";
        double k = 1.3 + rand() * 2.7;
        if (z > 0) k *= 0.56;
        at(
          x * 0.788 + j * 0.421,
          0.024,
          z * 0.788,
          0,
          [&] {
            pole(c, 0, k * 0.41, 0, 0.71, k * 0.82, 0.638, 0, 0, 0, 0.69);
            part("cone", i % 2 ? "b996ff" : "64f8ff", 0, k * 0.971, 0, 0.75, k * 0.329, 0.686, 0, 0, 0, 1.22);
          },
          0,
          -j * 0.274
        );
      }
      world->lights.push_back({x * 0.71, 1.6, z * 0.71, 1.16});
    }
  }
  for (double s : {-1.0, 1.0}) {
    for (double z : {-4.93, -0.48, 3.42}) {
      double x = 6.86 * s - (z < -4 ? 1.19 * s : 0);
      pole(navy, x, 0.609, z, 0.706, 1.23, 0.706);
      part("pot", trimGold, x, 1.293, z, 1.049, 0.442, 1.049);
      for (double j = -1; j <= 1; j++)
        bud("ff8543", x + j * 0.219, 1.716, z, 0.387, 0.82 + cos(j * 3) * 0.243, 0.456, -j * 0.37, 0, 0, 2.54);
      world->lights.push_back({x, 1.875, z, 3.5});
    }
  }
  world->lights.push_back({-1, 4, -1, 2.85});
  world->lights.push_back({1, 2, 4, 1.87});
  world->lights.push_back({0, 1.8, -5.4, 2.36});
  return finish();
}
// Each wing has a scalloped membrane and four jointed spars.
void setup_battle() {
  mesh("sail", [](const Grid &grid) {
    grid(32, 5, [](double u, double v) {
      const double a = 0.03 + u * 2.14,
        r = 1.99 + 0.49 * pow(abs(cos(u * PI * 3)), 4);
      return Vertex{cos(a) * r * v, sin(a) * r * v, 0.195 * sin(v * PI) * sin(u * PI * 3), 0, 0.16, 1};
    });
  });
}
void ember(double t) {
  Battle &b = *battle;
  // This wind is Ember drawing breath; it hides the drawing kit's.
  const bool free = b.mode == "won",
    wind = b.mode == "fight" && b.phase == "wind";
  double bob = sin(t * 2.91),
    wing = sin(t * 3.63),
    hit = b.flash / 0.33;
  const Colour green = hit > 0.51 ? "aaf2d8" : "4fc6ad",
    jade = "268783",
    belly = "ffdb91",
    gold = "ffae41";
  const bool speaking = currentSpeech && currentSpeech->actor == "Ember";
  Face &face = expression(dragonStyle, t, speaking ? "talk" : free ? "happy" : wind ? "wave" : "", 0);
  face.x = hero.x * 0.053;
  face.y = free ? 0.078 : wish ? -0.02 : -0.128;
  face.worry = free ? 0 : wind ? 0.79 : 0.318;
  face.focus = wind ? 0.93 : 0;
  face.smile = free ? 0.86 : 0.06;
  at(
    0,
    0.161 + 0.105 * bob,
    -3.339 - hit * 0.373,
    atan2(hero.x, hero.z + 3.34) * 0.606,
    [&] {
      for (double j = 0; j < 13; j++) {
        double x = sin(j * 0.201) * 2.933,
          z = -j * 0.26 + sin(j * 0.368 + t * 1.48) * 0.446;
        double r = 1.038 - j * 0.065;
        ball(jade, x, 0.736 + j * 0.051, z, r, r, r);
        if (mod(j, 2) == 0)
          part("cone", gold, x, 0.725 + j * 0.051 + r * 0.53, z, r * 0.463, r * 0.669, r * 0.519);
      }
      puff(jade, 0, 1.498, 0, 3.31, 3.077, 2.74);
      ball(green, 0, 1.546, 0.22, 3.22, 3.145, 2.74);
      ball(belly, 0, 1.414, 0.865, 2.616, 2.658, 1.546);
      for (double s : {-1.0, 1.0}) {
        at(s * 1.119, 2.019, -0.541, s * (0.48 + wing * 0.263), [&] {
          at(
            0,
            0,
            0,
            0,
            [&] {
              part("sail", "ee975b", 0, 0, 0, 1, 1, 1);
              for (int j = 0; j < 4; j++) {
                const double a = 0.03 + (j * 2.14) / 3;
                const Vec3 tip = {cos(a) * 2.477, sin(a) * 2.477, 0};
                rod(jade, {0, 0, 0}, tip, 0.108);
                ball(gold, tip[0], tip[1], tip[2], 0.22, 0.22, 0.221);
              }
            },
            0,
            -0.212 + wing * 0.14,
            Vec3{s * 1.31, 1.307, 1}
          );
        });
        puff(jade, s * 1.121, 0.38, 0.65, 1.16, 0.85, 1.45);
        for (double j = -1; j <= 1; j++) ball(milk, s * 1.121 + j * 0.243, 0.337, 1.298, 0.223, 0.249, 0.394);
        ball(green, s * 1.449, 1.471 + 0.151 * wing, 0.776, 0.686, 1.176, 0.687, -s * (free ? 1.85 : 0.408));
        for (double j = -1; j <= 1; j++)
          bud(milk, s * 1.344 + j * 0.151, 1.091 + 0.153 * wing, 1.042, 0.141, 0.26, 0.152);
      }
      at(
        0,
        3.09 + 0.076 * bob,
        0.596,
        0.079 * sin(t * 1.8),
        [&] {
          puff(green, 0, 0, 0, 1.54, 1.29, 1.236);
          for (double s : {-1.0, 1.0}) {
            part("cone", gold, s * 0.497, 0.672, -0.219, 0.365, 0.774, 0.463, -s * 0.473, -0.435);
            part("cone", milk, s * 0.598, 0.874, -0.274, 0.211, 0.472, 0.237, -s * 0.485, -0.435);
            puff(jade, s * 0.788, 0.15, -0.143, 0.376, 0.597, 0.277, -s * 0.971);
            puff("8de6bd", s * 0.826, 0.155, -0.045, 0.214, 0.438, 0.168, -s * 0.971);
            for (int j = 0; j < 2; j++)
              bud("2e9990", s * (0.501 + j * 0.097), 0.256 - j * 0.081, 0.544, 0.075, 0.092, 0.064);
          }
          for (double j = -1; j <= 1; j++)
            part("cone", gold, j * 0.169, 0.66, -0.024, 0.201, 0.281 - abs(j) * 0.077, 0.259, -j * 0.31);
          drawEyes(dragonStyle, face, t, bob);
          double mouth = wind
            ? 0.116 + b.progress * 0.224
            : free
              ? 0.14 + 0.119 * abs(sin((t - b.victory) * 9.24))
              : 0.157 + 0.043 * bob;
          const std::optional<MouthSample> track = speaking ? sampleSpeech(*currentSpeech) : std::nullopt;
          double width = 0.625;
          if (track) {
            // The script's a, b and k; its b hid the encounter in here too.
            const MouthShape &a = shapesOfSpeech.find(track->a)->second, &b = shapesOfSpeech.find(track->b)->second;
            const double k = track->k;
            width = 0.25 + 1.93 * mix(a[0], b[0], k);
            mouth = 2.35 * mix(a[1], b[1], k);
          }
          ball("4a203d", 0, -0.351, 0.612, width, mouth + 0.145, 0.236);
          ball(
            wind ? "ff9d42" : "f26c73",
            0,
            -0.371 - mouth * 0.259,
            0.692,
            width * 0.67,
            mouth * 0.65,
            0.095,
            0,
            0,
            0,
            wind ? 2.07 : 0
          );
          puff(belly, 0, -0.197, 0.668, 0.83, 0.247, 0.413);
          for (double s : {-1.0, 1.0}) {
            ball("794f42", 0.212 * s, -0.172, 0.862, 0.088, 0.059, 0.043, s * 0.319);
            part("cone", milk, s * 0.247, -0.346, 0.77, 0.079, 0.135, 0.084, PI);
          }
        },
        0.127 + hit * 0.28 + (wind ? -0.16 * b.progress : 0),
        0.044 * sin(t * 1.73),
        2.04
      );
    },
    0,
    0,
    1.08
  );
  for (int j = 0; j < 3; j++) {
    double a = (j * TAU) / 3 + t * 0.78;
    if (b.hits >= 2 * (j + 1)) continue;
    jewel(
      2.95 * sin(a),
      5.56 + 0.44 * sin(2 * a),
      -3.57 + 2.132 * cos(a),
      0.595,
      b.phase == "open" ? "55fcff" : "de65ff",
      1.98
    );
  }
}
void drawEncounter() {
  Battle &b = *battle;
  ember(b.clock);
  for (int i = 0; i < 54; i++) {
    double a = i * 2.4 + b.clock * 0.133;
    tiny(
      i % 2 ? moon : milk,
      sin(a) * 7.707,
      2.643 + sin(i * 3.56 + b.clock * 0.685) * 2.35,
      cos(a) * 6.567,
      0.059,
      0.074,
      0.066,
      0,
      0,
      0,
      1.49,
      6
    );
  }
  if (b.mode == "won") {
    double up = clamp((b.clock - b.victory) * 1.54);
    at(
      0,
      1.28 + 0.27 * sin(b.clock * 3),
      -0.1 + up * 1.6,
      b.clock * 1.81,
      [&] {
        bud("ffab38", 0, 0, 0, 0.736, 0.923, 0.209, 0, 0, 0, 0.56);
        for (double s : {-1.0, 1.0}) jewel(0, 0.009, 0.1 * s, 0.233, "ffefa7", 1.05);
      },
      0,
      0.21,
      0.01 + up
    );
  }
  if (b.mode == "fight")
    for (const Zone &p : b.zones) {
      double r = p.r;
      if (b.phase == "wind") {
        tube("ac3a3c", p.x, 0.064, p.z, 2 * r, 0.02, 2 * r, 0, 0, 0, 0.482, 6);
        part("ring", "ff844e", p.x, 0.103, p.z, 2 * r, 0.24, 2 * r, 0, 0, 0, 1.78, 6);
        double size = max(0.065, b.progress * 2 * r);
        part("ring", "ffce62", p.x, 0.115, p.z, size, 0.238, size, 0, 0, 0, 1.31, 6);
        double u = clamp((b.progress - 0.66) / 0.34);
        if (u > 0) {
          for (int i = 0; i < 5; i++) {
            double k = clamp(u - i * 0.043),
              d = 0.7 - i * 0.101;
            ball(
              i ? "ff7132" : "fff487",
              k * p.x,
              mix(2.919, 0.343, k) + sin(PI * k),
              mix(-0.84, p.z, k),
              d,
              d,
              d,
              0,
              0,
              0,
              2.313,
              6
            );
          }
        }
      } else {
        for (int j = 0; j < 14; j++) {
          double k = b.phaseTime / 0.52,
            radius = r * k;
          bud(
            j % 2 ? "ff763c" : "ffcc4e",
            p.x + cos(j * 2.4) * radius,
            0.213 + 1.237 * sin(k * PI) * (1 - (double)j / 25),
            p.z + sin(j * 2.4) * radius,
            0.51 * (1 - k),
            0.891 * (1 - k),
            0.43 * (1 - k),
            j,
            0,
            0,
            2.5,
            6
          );
        }
      }
    }
  for (const Shot &shot : b.shots)
    for (int i = 0; i < 6; i++) {
      double k = clamp((b.clock - shot.born) / 0.36 - i * 0.038);
      double width = 0.438 - i * 0.056;
      if (i == 0 && shot.charged) {
        at(
          mix(shot.x - 0.7, 0, k),
          1.32 + sin(k * PI) * 0.813 + 1.48 * k,
          mix(shot.z, -1.79, k),
          0,
          [&] {
            ball(moon, 0, 0, 0, 0.465, 0.336, 0.27, 0.29, 0, 0, 2.7, 6);
            soft(moon, 0.174, 0.305, 0, 0.095, 0.68, 0.097, 0, 0, 0, 2.1, 6);
            soft(moon, 0.289, 0.581, 0, 0.321, 0.128, 0.124, -0.39, 0, 0, 2.1, 6);
          },
          0,
          -0.27
        );
        continue;
      }
      ball(
        shot.charged ? moon : Colour("b7b2cf"),
        mix(shot.x - 0.7, 0, k),
        1.32 + sin(k * PI) * 0.813 + 1.48 * k,
        mix(shot.z, -1.79, k),
        width * 0.56,
        width * 0.56,
        width * 0.56,
        0,
        0,
        0,
        shot.charged ? 2.93 : 0.54,
        6
      );
    }
  if (b.shield)
    for (int i = 0; i < 3; i++)
      part(
        "ring",
        "74f8ff",
        hero.x,
        0.16 + i * 0.61 + 0.12 * sin(t * 6 + i),
        hero.z,
        2.19,
        0.14,
        2.19,
        0,
        0,
        0,
        1.72,
        6
      );
  critter(hero, t, currentSpeech && currentSpeech->actor == "Pip" ? "talk" : b.mode == "won" ? "happy" : "", "", 1);
}

// What stop() puts back (keep.h).
static const Kept kept_battle{battle, caveWorld};
} }  // namespace bb
