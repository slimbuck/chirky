// Faces: the eye and mouth meshes, each performer's attention and expression
// (where it looks, when it blinks, how its brows and lids sit) and the
// drawing of its eyes and mouth. critter() and ember() call expression() once
// a frame for a character and hand the Face it returns to drawEyes and
// drawMouth.
#pragma once
#include "model.h"

namespace bb { namespace {

// Parametric eye surfaces. x is longitude, y spans the moving rim to the pole.
// All three surfaces share the same meridians, including where both lids meet.
// A single contiguous WebGPU patch, shared by all characters. More samples
// near the corners keep the silhouette smooth even on a closed-lip smile.
struct FaceMeshes { int dome, lid, iris, brow, mouth; };
static FaceMeshes patches[2];
void setup_faces(bool small) {
  mesh(small ? "domeFar" : "dome", [=](const Grid &grid) {
    grid(small ? 8 : 16, small ? 5 : 10, [](double u, double v) {
      const double a = (u - 0.5) * PI,
                   b = (v - 0.5) * PI,
                   n[3] = {sin(a), cos(a) * sin(b), cos(a) * cos(b)};
      return Vertex{n[0] * 0.5, n[1] * 0.5, n[2] * 0.5, n[0], n[1], n[2]};
    });
  });
  mesh(small ? "lidFar" : "lid", [=](const Grid &grid) { grid(small ? 8 : 16, small ? 4 : 7, [](double u, double v) { return Vertex{u, v * v, 0, 0, 0, 1}; }); });
  mesh(small ? "irisFar" : "iris", [=](const Grid &grid) { grid(small ? 8 : 16, small ? 2 : 4, [](double u, double v) { return Vertex{v * cos(u * TAU), v * sin(u * TAU), 0, 0, 0, 1}; }); });
  mesh(small ? "browFar" : "brow", [=](const Grid &grid) { grid(small ? 6 : 12, small ? 4 : 6, [](double u, double v) { return Vertex{u, cos(v * TAU), sin(v * TAU), 0, 0, 1}; }); });
  if (small) meshes.back().flags = 4; // brows are two-sided
  // The mouth (1816).
  mesh(small ? "mouthFar" : "mouth", [=](const Grid &grid) {
    grid(small ? 10 : 20, small ? 3 : 6, [](double u, double v) {
      const double a = PI * u;
      return Vertex{-cos(a), sin(a) * (2 * v - 1), 0, 0, 0, 1};
    });
  });
  auto &ids = patches[small];
  ids = {meshId(small ? "domeFar" : "dome"), meshId(small ? "lidFar" : "lid"),
         meshId(small ? "irisFar" : "iris"), meshId(small ? "browFar" : "brow"),
         meshId(small ? "mouthFar" : "mouth")};
}

// Per-performer attention and expression tracks. A conversation temporarily
// recreates each actor's pose, so retain timing by cast index rather than object.
std::unordered_map<int, Face> performances;
double smooth(double a, double b, double x) {
  double k = clamp((x - a) / (b - a));
  return k * k * (3 - 2 * k);
}
double beat(double age, double attack, double hold, double release) {
  return smooth(0, attack, age) * (1 - smooth(hold, release, age));
}
Face &expression(const Critter &o, double t, const Text &mode, double moving) {
  const int id = o.i.value_or(13);
  const bool player = !o.i;
  auto found = performances.find(id);
  if (found == performances.end()) {
    Face made;
    made.seed = (uint32_t)(389 + id * 1009);
    made.clock = t;
    made.since = t;
    made.x = 0;
    made.y = 0.04;
    made.head = 0;
    made.tilt = 0;
    made.blinkAt = t + 1.05 + mod(id * 1.711, 2.57);
    made.blinkStart = -8;
    made.glanceAt = t + 0.64 + id * 0.054;
    made.glanceX = 0.01;
    made.glanceY = 0.04;
    made.lookAway = 0;
    made.smile = 0;
    made.worry = 0;
    made.wow = 0;
    made.raise = 0;
    made.query = 0;
    made.focus = 0;
    found = performances.emplace(id, made).first;
  }
  Face &f = found->second;
  // Each face has its own generator: not rand(), and not host.h's random().
  auto random = [&]() {
    f.seed = f.seed * 1664525u + 1013904223u;
    return f.seed / 4294967296.0;
  };
  double dt = clamp(t - f.clock, 0, 0.09);
  f.clock = t;
  bool talk = mode == "talk",
       greet = mode == "wave",
       happy = mode == "happy",
       listening = player && !!dialog && !talk;
  // dialog?.lines[dialog.i] || wish?.w.line || ''
  Text line;
  if (dialog && dialog->i >= 0 && dialog->i < (int)dialog->lines.size()) line = dialog->lines[dialog->i];
  if (line.empty() && wish) line = wish->w->line;
  double age = dialog ? t - dialog->start : t - f.since;
  bool thought = talk && (line.find('?') != Text::npos || line.find("…") != Text::npos);
  bool worried = talk && dialog && dialog->advance && stage == 4;
  bool excited = talk && line.find('!') != Text::npos;
  bool newLine = dialog && !(f.start && *f.start == dialog->start);
  if (newLine || !(f.mode && *f.mode == mode)) {
    f.mode = mode;
    if (dialog) f.start = dialog->start;
    else f.start.reset();
    f.since = t;
    if (talk || listening || greet) {
      f.glanceAt = t + 1.1 + random() * 1.05;
      f.lookAway = 0;
      if (talk && random() < 0.39 && t - f.blinkStart > 0.86) f.blinkAt = t + 0.04;
    }
  }
  if (t >= f.glanceAt) {
    f.glanceX = (random() - 0.5) * 0.62;
    f.glanceY = (random() - 0.39) * 0.37;
    f.lookAway = t + 0.26 + random() * 0.48;
    f.glanceAt = t + 1.18 + random() * 2.16;
  }
  bool glancing = t < f.lookAway;
  double tx = f.glanceX,
         ty = f.glanceY;
  // Darts end in held fixations. In dialogue each performer looks inward.
  if ((talk && dialog && dialog->who != &hero) || listening) {
    double side = dialog->side * (player ? 1 : -1);
    tx = side * (talk ? 0.274 : 0.303);
    ty = player ? 0.071 : -0.036;
    if (thought && age < 0.71) {
      tx = -side * 0.205;
      ty = 0.319;
    } else if (glancing) {
      tx = tx * 0.42;
      ty += talk ? 0.173 : -0.133;
    }
  } else if (talk) {
    tx = thought && age < 0.9 ? -0.241 : 0.105;
    ty = worried ? 0.269 : thought ? 0.173 : 0.045;
  } else if (moving > 0.16) {
    tx = 0;
    ty = 0.02;
    if (player && route.size() > 1) {
      const Point &next = route[(size_t)min((double)route.size() - 1, 3)];
      tx = clamp(sin(atan2(next.x - o.x, next.z - o.z) - o.yaw) * 0.46, -0.33, 0.33);
    }
  } else if (greet) {
    tx = clamp(sin(atan2(hero.x - o.x, hero.z - o.z) - o.yaw) * 0.55, -0.36, 0.36);
    ty = -0.035;
    if (glancing) {
      tx *= 0.69;
      ty = 0.081;
    }
  } else if (player) {
    if (!glancing) {
      tx = clamp(sin(yaw - o.yaw) * 0.51, -0.32, 0.32);
      ty = 0.082;
      if (near && !ride && dist(hero, *near) > 0.42) {
        double turn = atan2(near->x - o.x, near->z - o.z) - o.yaw;
        if (cos(turn) > -0.18) {
          tx = clamp(sin(turn) * 0.55, -0.36, 0.36);
          ty = near->who ? 0.02 : !near->type.empty() ? -0.25 : -0.046;
        }
      }
    } else if (!indoor && f.glanceX < 0) {
      const Critter *friend_ = nullptr;
      for (const Critter &r : residents)
        if (dist(r, hero) < 3.9) { friend_ = &r; break; }
      if (friend_) {
        tx = clamp(sin(atan2(friend_->x - o.x, friend_->z - o.z) - o.yaw) * 0.68, -0.38, 0.38);
        ty = 0.082;
      }
    }
  }
  // Follow the object while the key or chime is above Pip's head.
  if (
    player &&
    !dialog &&
    !indoor &&
    !moving &&
    (stage == 1 || stage == 4 || stage == 6 || stage == 7) &&
    t - rewardTime < 1.87
  ) {
    tx = 0;
    ty = 0.38;
  }
  double first = beat(t - f.since, 0.103, 0.25, 0.65);
  double emphasis = beat(age - 0.064, 0.102, 0.33, 0.71) + 0.58 * beat(age - 1.04, 0.14, 0.31, 0.68);
  double wonder = beat(age, 0.12, 0.36, 0.86);
  auto follow = [&](double &k, double value, double speed) {
    k = mix(k, value, ease(speed, dt));
  };
  follow(f.x, tx, 37);
  follow(f.y, ty, 34);
  follow(f.head, f.x * 0.405, 6.2);
  follow(f.tilt, f.y * 0.37, 5.8);
  follow(f.worry, worried ? 1 : 0, 13);
  follow(
    f.smile,
    happy ? 1 : greet ? 0.58 : excited ? 0.58 : talk ? 0.08 : listening ? 0.27 : player ? 0.16 : 0.09,
    10
  );
  follow(
    f.wow,
    talk
      ? (worried ? 0.66 : excited ? 1 : 0.39) * wonder
      : greet
        ? first * 0.83
        : listening
          ? 0.54 * beat(age - 0.37, 0.14, 0.39, 0.77)
          : 0,
    17
  );
  follow(
    f.raise,
    talk ? emphasis : greet ? 0.74 * first : listening ? 0.54 * beat(age - 0.25, 0.12, 0.31, 0.71) : 0,
    18
  );
  follow(f.query, thought && !worried ? 0.48 + 0.52 * wonder : glancing && !moving ? 0.64 : 0, 12);
  follow(f.focus, moving, 11);

  if (t >= f.blinkAt) {
    f.blinkStart = t;
    f.duration = 0.193 + random() * 0.072;
    bool twice = !f.second && random() < 0.145;
    f.blinkAt = t + (twice ? 0.331 + random() * 0.071 : 2.34 + random() * 3.12);
    f.second = twice;
  }
  // A laugh lifts the lower lids and arches the seam.
  f.squeeze = happy ? beat(mod(t - f.since, 1.42), 0.13, 0.38, 0.63) : 0;
  return f;
}
void drawEyes(const Critter &o, Face &f, double t, double breath) {
  const auto &grids = patches[f.far];
  const int id = o.i.value_or(13);
  const Vec3 fur = rgb(o.fur);
  const Colour tint = Vec3{fur[0] * 0.925, fur[1] * 0.755, fur[2] * 0.697};
  static const char *const irises[9] = {"80452a", "6e3822", "533333", "48607e", "275b69", "633947", "523c67", "514744", "44614d"};
  const Colour iris = id >= 0 && id < 9 ? irises[id] : "76432a";
  for (double side : {-1.0, 1.0}) {
    const double upper = clamp(
      0.908 + 0.09 * f.wow - 0.082 * f.focus - 0.104 * f.worry + 0.059 * f.y - 0.05 * side * f.query,
      0.69,
      0.995
    );
    const double lower = clamp(
      -0.938 + 0.471 * f.smile + 0.026 * f.focus - 0.096 * f.wow + 0.077 * f.y,
      -0.998,
      -0.44
    );
    // The closing stroke is shorter than reopening. Offset each eye by 6 ms.
    const double closure = max(
      f.squeeze,
      beat((t - f.blinkStart - (side > 0 ? 0.006 : 0)) / (f.duration ? f.duration : 0.2), 0.34, 0.466, 1)
    );
    const double seam = -0.204 + 0.29 * f.smile + 0.325 * f.squeeze;
    const double cant = -side * (0.044 * f.query + 0.129 * f.worry + 0.046 * f.focus);
    const double curl = -0.14 * f.smile - 0.063 * f.squeeze;
    at(0.314 * side, 0.061, 0.608, side * 0.091, [&] {
      // Fixed eye volume, with a recessed dark rim around the whites.
      ball("54303a", 0, 0.002, -0.024, 0.468, 0.549, 0.145);
      part(grids.dome, "fffefa", 0, 0, 0, 0.448, 0.519, 0.183, 0, 0, 0, -0.29);
      const double gx = f.x - side * 0.114,
                   gy = f.y + 0.006;
      auto patch = [&](const Colour &c, double x, double y, double r, double z, double em) {
        sculpt(part(grids.iris, c, 0, 0, 0, 0.448, 0.519, 0.183, 0, 0, 0, em, 7), x, y, r, z);
      };
      patch(iris, gx, gy, 0.64, 0.018, -0.06);
      patch("261e2d", gx, gy + 0.035, 0.552, 0.033, -0.43);
      patch("fffefa", gx * 0.84 - 0.212, gy * 0.86 + 0.305, 0.189, 0.044, 0.54);
      patch("fff9ec", gx * 0.9 + 0.194, gy * 0.94 - 0.201, 0.083, 0.047, 0.43);
      auto lid = [&](double kind, double y, double bank, double bend) {
        sculpt(part(grids.lid, tint, 0, 0, 0, 0.458, 0.532, 0.222, 0, 0, 0, 0, kind), y, bank, bend, 0);
      };
      lid(8, mix(upper, seam - 0.006, closure), cant, mix(0.018, curl, closure));
      lid(9, mix(lower, seam + 0.006, closure), cant * closure, mix(-0.02, curl, closure));
      if (id == 3) ring("95634f", 0, 0, 0.147, 0.57, 0.604, 0.33);
    });
    // Separate inner/outer heights make a question, a worried pinch and a
    // relaxed smile visibly different, even when a character is silent.
    const double bias = side * (id % 2 == 0 ? 1 : -1);
    const double height =
      0.332 +
      0.005 * breath +
      0.048 * f.raise +
      0.022 * f.wow +
      0.031 * f.query * bias -
      0.024 * f.focus -
      0.021 * closure;
    const double inner = 0.013 + 0.057 * f.worry - 0.035 * f.focus + 0.022 * bias * f.query;
    const double outer = -0.019 - 0.041 * f.worry - 0.021 * f.smile + 0.016 * f.focus;
    const double arch = 0.031 + 0.018 * f.raise + 0.009 * f.smile + 0.022 * f.query * bias;
    const double depth = 0.61 - max(0, height - 0.33) * 0.47;
    sculpt(
      part(
        grids.brow,
        id == 3 ? "5d4456" : id == 9 ? "ffebcf" : "65382e",
        side * (0.319 - 0.033 * f.worry),
        0.061 + height,
        depth,
        1,
        1,
        1,
        -side * 0.016,
        -0.215,
        side * 0.097,
        -0.065,
        10
      ),
      inner,
      outer,
      arch,
      side
    );
    ball(
      "ff9181",
      side * 0.503,
      -0.177 + 0.025 * f.smile,
      0.571,
      0.228,
      0.105,
      0.047,
      0.03,
      0,
      side * 0.478,
      -0.13
    );
  }
}

// Half width, half opening, corner lift, upper teeth, tongue height,
// lower teeth, and amount of Pip's front tooth. Distances use head units.
const std::unordered_map<Text, MouthShape> shapesOfSpeech = {
  {"rest", {0.158, 0.016, 0.038, 0, 0, 0, 0}},
  {"smile", {0.19, 0.074, 0.061, 0, 0.856, 0, 1}},
  {"laugh", {0.215, 0.106, 0.059, 0.37, 0.88, 0, 1}},
  {"worry", {0.139, 0.033, -0.049, 0, 0.4, 0, 0.39}},
  {"surprise", {0.092, 0.108, 0.006, 0, 0.47, 0, 0}},
  {"MBP", {0.145, 0.014, 0.009, 0, 0, 0, 0}},
  {"FV", {0.149, 0.047, 0.014, 1.37, 0.19, 0, 1}},
  {"TH", {0.149, 0.058, 0.009, 0.75, 1.2, 0, 1}},
  {"DTN", {0.148, 0.054, 0.021, 0.83, 0.64, 0.34, 1}},
  {"KG", {0.153, 0.077, 0.018, 0.4, 0.52, 0, 1}},
  {"SH", {0.107, 0.059, 0.006, 0.9, 0.18, 0.68, 1}},
  {"SZ", {0.176, 0.047, 0.024, 1.01, 0.08, 0.78, 1}},
  {"L", {0.138, 0.08, 0.02, 0.53, 1.39, 0, 1}},
  {"R", {0.111, 0.068, 0.008, 0.24, 0.39, 0, 0.55}},
  {"W", {0.072, 0.053, 0.002, 0, 0.08, 0, 0}},
  {"EE", {0.201, 0.063, 0.041, 0.92, 0.45, 0.34, 1}},
  {"IH", {0.168, 0.068, 0.036, 0.64, 0.59, 0.14, 1}},
  {"EH", {0.183, 0.087, 0.042, 0.49, 0.74, 0, 1}},
  {"AE", {0.203, 0.099, 0.048, 0.33, 0.78, 0, 1}},
  {"AH", {0.155, 0.113, 0.027, 0.18, 0.74, 0, 0.92}},
  {"UH", {0.111, 0.081, 0.01, 0.17, 0.49, 0, 0.36}},
  {"ER", {0.126, 0.074, 0.006, 0.36, 0.5, 0, 0.75}},
  {"AW", {0.111, 0.12, 0.004, 0, 0.59, 0, 0.14}},
  {"OH", {0.096, 0.098, 0.004, 0, 0.36, 0, 0}},
  {"OO", {0.072, 0.069, 0.001, 0, 0.2, 0, 0}},
  {"H", {0.146, 0.084, 0.025, 0.18, 0.57, 0, 0.83}},
};
// shapesOfSpeech[name]. The script would have stopped on a name it lacks.
static const MouthShape &faces_shape(const Text &name) {
  auto it = shapesOfSpeech.find(name);
  if (it == shapesOfSpeech.end()) {
    fail("No mouth shape " + name);
    static const MouthShape shut = {};
    return shut;
  }
  return it->second;
}
void drawMouth(const Critter &o, Face &f, const Text &mode, double mood, double t) {
  const bool active = mode == "talk" && currentSpeech.has_value();
  std::optional<MouthSample> track;
  if (active) track = sampleSpeech(*currentSpeech);
  const Text idle = mood != 0 || f.smile > 0.33 ? "smile" : "rest";
  const Text neutral = f.worry > 0.45 ? "worry" : idle;
  MouthShape pose = faces_shape(neutral);
  if (track) {
    const MouthShape &a = faces_shape(track->a), &b = faces_shape(track->b);
    const double k = track->k;
    for (size_t i = 0; i < pose.size(); i++) pose[i] = mix(a[i], b[i], k);
  } else if (mode == "happy") pose = faces_shape("laugh");
  else if (mode == "wave" || f.wow > 0.45) pose = faces_shape(f.wow > 0.54 ? "surprise" : "smile");
  const double dt = clamp(t - f.lipTime.value_or(t), 0, 0.09);
  f.lipTime = t;
  if (!f.lips) f.lips = pose;
  else for (size_t i = 0; i < pose.size(); i++) (*f.lips)[i] = mix((*f.lips)[i], pose[i], ease(track ? 71 : 15, dt));
  const MouthShape &lips = *f.lips;
  const double width = lips[0], height = lips[1], lift = lips[2], top = lips[3], tongue = lips[4], bottom = lips[5], tooth = lips[6];
  const double tilt = 0.012 * f.query - 0.006 * f.worry + 0.003 * sin(t * 3.5 + o.i.value_or(0));
  const double curl = lift + (0.014 * f.smile - 0.024 * f.worry) * clamp((width - 0.1) * 12);
  const double jaw = -0.226 - 0.38 * height - 0.011 * f.worry;
  Item &patch = part(patches[f.far].mouth, Vec3{top, tongue, bottom}, 0, jaw, 0.617, 1, 1, 1, 0, 0, 0, o.kind == "bun" ? tooth : 0, -1);
  sculpt(patch, width, height, curl, tilt);
}

// What stop() puts back (keep.h).
static const Kept kept_faces{performances, patches};
} }  // namespace bb
