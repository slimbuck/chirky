// Pip's silver: the flags that say which finish is worn, the metals, and the
// sculpted armour (the shells built from cross-sections, the crest, the plume
// and the pick's head) with the three things assembled from them: the
// helmet, the body and the pick.
#pragma once
#include "model.h"

namespace bb { namespace {

// Single-bounce reflections for equipped silver. Rough surfaces share a
// filtered ray-traced probe. Perfect mirrors use per-fragment rays.
static const double satinDefault = 0.31;
double roughness = satinDefault;
int pipStart = 0;
bool reflective = true,
     crafted = false,
     silverFinish = true;
Metal polished = {"bedbea", 12},
      plate = {"6791b2", 11};

// Turn a stack of cross-sections into a tailored metal shell. Each row holds
// height, radius and an occlusion factor for that seam. Normals follow the
// actual curved profile, including the rolled edges and central breast ridge.
void shell(const char *name, double width, double depth, double power, const std::vector<ShellRow> &rows, Deform deform, int segments) {
  const auto point = [&](double a, int i) -> Vec3 {
    const double y = rows[i].y, r = rows[i].r,
                 sx = sin(a),
                 sz = cos(a);
    const double scale = r / pow(pow(abs(sx), power) + pow(abs(sz), power), 1 / power);
    const double x = width * scale * sx,
                 z = depth * scale * sz;
    return deform ? deform(x, y, z, a, r) : Vec3{x, y, z};
  };
  mesh(name, [&](const Grid &grid) {
    grid(segments, (int)rows.size() - 1, [&](double u, double v) {
      const int i = (int)round(v * (double)((int)rows.size() - 1));
      const double a = u * TAU;
      const Vec3 p = point(a, i);
      const Vec3 across = vec3::subtract(point(a + 0.0001, i), point(a - 0.0001, i));
      const Vec3 before = vec3::normalize(vec3::subtract(p, point(a, (int)max(0, i - 1))));
      const Vec3 after = vec3::normalize(vec3::subtract(point(a, (int)min((int)rows.size() - 1, i + 1)), p));
      const Vec3 normal = vec3::normalize(vec3::cross(across, vec3::add(before, after)));
      // Store cavity shading in the normal length, restored before interpolation.
      const Vec3 n = vec3::scale(normal, rows[i].shade);
      return Vertex{p[0], p[1], p[2], n[0], n[1], n[2]};
    });
  });
}
Metal brightRim = {"dde2e4", 14},
      silverShell = {"b9bec3", 13};
const Colour undercut = "28303c",
             antique = "94622b";
void piece(const char *name, const Colour &metal, double x, double y, double z, double rz, double rx, double ry) {
  part(name, metal, x, y, z, 1, 1, 1, rz, rx, ry);
}
Vec3 browCurve(double x, double y, double z, double a, double) {
  return {
    x,
    y - 0.086 * x * x + 0.026 * z + 0.173 * pow(max(0, cos(a)), 1.6) * clamp((0.94 - y) / 0.53),
    z,
  };
}
Vec3 chestCurve(double x, double y, double z, double a, double r) {
  return {
    x,
    y - 0.055 * pow(cos(a), 4) * r,
    z + sign(z) * 0.035 * r * exp(-abs(x) * 13),
  };
}

// The sculpted meshes, which the script made as it loaded, between the
// functions here. Their order is their numbers.
void setup_armour() {
  shell(
    "helm",
    0.866,
    0.716,
    3.25,
    {
      {0.471, 0.76, 0.36},
      {0.491, 0.96, 0.45},
      {0.509, 0.998, 0.56},
      {0.536, 1, 0.72},
      {0.578, 0.997},
      {0.627, 0.983},
      {0.687, 0.948},
      {0.749, 0.896},
      {0.806, 0.813},
      {0.856, 0.706},
      {0.9, 0.56},
      {0.928, 0.36},
      {0.944, 0.15},
      {0.946, 0.001},
    },
    browCurve,
    64);
  shell(
    "browLip",
    0.866,
    0.716,
    3.25,
    {
      {0.427, 0.89, 0.32},
      {0.426, 0.992, 0.42},
      {0.435, 1.017, 0.8},
      {0.454, 1.027},
      {0.469, 1.025},
      {0.482, 1.016},
      {0.488, 0.982, 0.42},
    },
    browCurve,
    64);
  shell(
    "hatLine",
    0.866,
    0.716,
    3.25,
    {
      {0.479, 0.97},
      {0.482, 1.014},
      {0.492, 1.018},
      {0.513, 1.012},
      {0.525, 0.99},
    },
    browCurve,
    64);
  shell(
    "lining",
    0.866,
    0.716,
    3.25,
    {
      {0.39, 0.81},
      {0.387, 0.986},
      {0.404, 1.001},
      {0.443, 1},
    },
    browCurve,
    64);
  // Inset raised band along the crown, with its own bevel.
  mesh("crest", [](const Grid &grid) {
    grid(10, 38, [](double u, double v) {
      const double a = PI * v,
                   t = u * 2 - 1;
      const double y = 0.558 + 0.402 * sin(a) + 0.109 * max(0, cos(a)),
                   z = 0.723 * cos(a);
      const double h = 0.024 * sqrt(max(0, 1 - t * t));
      return Vertex{t * 0.073, y + h * sin(a), z + h * cos(a), t * 0.8, sin(a) * 0.723, cos(a) * 0.435};
    });
  });
  shell(
    "cuirass",
    0.552,
    0.506,
    2.55,
    {
      {-0.191, 0.77, 0.32},
      {-0.189, 0.909, 0.42},
      {-0.175, 0.938, 0.86},
      {-0.159, 0.942},
      {-0.116, 0.95},
      {-0.045, 0.98},
      {0.034, 1},
      {0.109, 0.999},
      {0.191, 0.969},
      {0.24, 0.924, 0.87},
      {0.283, 0.861, 0.55},
      {0.322, 0.706, 0.28},
    },
    chestCurve,
    64);
  shell(
    "tasset",
    0.533,
    0.487,
    2.7,
    {
      {-0.278, 0.74, 0.35},
      {-0.268, 0.961, 0.57},
      {-0.256, 0.977},
      {-0.227, 0.974},
      {-0.199, 0.935, 0.8},
      {-0.182, 0.89, 0.28},
      {-0.167, 0.8, 0.33},
    },
    chestCurve);
  shell(
    "beltLip",
    0.534,
    0.49,
    2.7,
    {
      {-0.306, 0.79},
      {-0.303, 0.951},
      {-0.291, 0.977},
      {-0.269, 0.981},
      {-0.26, 0.958},
    },
    chestCurve);
  shell(
    "pauldron",
    0.237,
    0.382,
    2.45,
    {
      {-0.067, 0.84, 0.35},
      {-0.055, 1, 0.47},
      {-0.013, 1},
      {0.042, 0.961},
      {0.093, 0.883},
      {0.142, 0.754},
      {0.182, 0.58},
      {0.213, 0.384},
      {0.226, 0.17},
      {0.228, 0.001},
    },
    nullptr,
    32);
  shell(
    "shoulderLip",
    0.247,
    0.391,
    2.45,
    {
      {-0.116, 0.85, 0.48},
      {-0.104, 1, 0.82},
      {-0.08, 1.016},
      {-0.064, 1.011},
      {-0.053, 0.96, 0.44},
    },
    nullptr,
    32);
  // A swept, rounded plume.
  {
    const char *name = "plume";
    const double w = 0.136,
                 h = 0.126,
                 lift = 0;
    mesh(name, [&](const Grid &grid) {
      grid(18, 26, [&](double u, double t) {
        const double a = TAU * u,
                     k = 0.001 + pow(sin(t * PI), 0.44),
                     dy = 0.271 * PI * cos(t * PI) - 0.205;
        const double b = atan2(dy, 0.872);
        const double x = w * k * sin(a),
                     f = h * k * cos(a);
        return Vertex{
          x,
          0.969 + 0.271 * sin(t * PI) - 0.205 * t + cos(b) * f + lift * k,
          -0.153 - 0.872 * t + sin(b) * f,
          sin(a),
          cos(a) * cos(b),
          cos(a) * sin(b),
        };
      });
    });
  }
  // Curved head of the toy pick. A rounded diamond cross-section catches
  // a second, finer line of light at the outside of the sweep.
  mesh("pickHead", [](const Grid &grid) {
    grid(24, 48, [](double u, double v) {
      const double angle = TAU * u,
                   t = 2 * v - 1;
      const double radial = 0.008 + pow(1 - t * t, 0.66);
      const double z = 0.101 * radial * sin(angle);
      const double y = 0.879 - 0.235 * t * t + 0.119 * radial * cos(angle);
      const double dy = -0.47 * t - 0.157 * t * cos(angle) * pow(max(0.02, 1 - t * t), -0.34);
      const double dz = -0.133 * t * sin(angle) * pow(max(0.02, 1 - t * t), -0.34);
      const Vec3 n = vec3::normalize({
        -(dy * cos(angle) * 0.101 + dz * sin(angle) * 0.119),
        0.58 * cos(angle) * 0.101,
        0.58 * sin(angle) * 0.119,
      });
      return Vertex{0.58 * t, y, z, n[0], n[1], n[2]};
    });
  });
}

void stud(double x, double y, double z, double r) {
  ball(undercut, x, y, z, r * 1.28, r * 1.28, r * 0.59);
  ball(trimGold, x, y, z + sign(z) * 0.011, r, r, r * 0.74);
}
void silverHelmet() {
  piece("lining", undercut);
  piece("helm", silverShell);
  piece("browLip", brightRim);
  piece("hatLine", trimGold);
  piece("crest", polished);
  for (double d : {-1.0, 1.0}) {
    at(0.081 * d, 0, 0, 0, [&] { piece("crest", antique); }, 0, 0, Vec3{0.17, 0.999, 0.997});
  }
  for (const double s : {-1.0, 1.0}) {
    puff(plate, s * 0.771, 0.151, -0.087, 0.236, 0.72, 0.965, -s * 0.029);
    puff(undercut, s * 0.762, -0.169, -0.083, 0.229, 0.108, 0.792, -s * 0.029);
    for (int i = 0; i < 3; i++)
      ball(
        milk,
        (0.869 + i * 0.051) * s,
        0.405 + i * 0.075,
        -0.079,
        0.135,
        0.522,
        0.16,
        -s * (1.04 - i * 0.219));
    ball(undercut, 0.867 * s, 0.187, 0.007, 0.086, 0.297, 0.297);
    ball(trimGold, 0.889 * s, 0.187, 0.007, 0.094, 0.26, 0.26);
    ball(polished, 0.919 * s, 0.187, 0.007, 0.103, 0.167, 0.167);
    stud(s * 0.58, 0.625, 0.631, 0.046);
    stud(s * 0.58, 0.524, -0.63, 0.046);
  }
  ball(undercut, 0, 0.712, 0.71, 0.297, 0.297, 0.109);
  ball(trimGold, 0, 0.716, 0.732, 0.269, 0.27, 0.097);
  jewel(0, 0.72, 0.792, 0.162);
  tube(antique, 0, 0.925, -0.19, 0.232, 0.082, 0.235);
  tube(trimGold, 0, 0.963, -0.19, 0.188, 0.084, 0.185);
  piece("plume", "ef4037");
}
void silverBody() {
  puff(undercut, 0, 0, 0, 0.83, 0.74, 0.78);
  piece("beltLip", trimGold);
  piece("tasset", silverShell);
  piece("cuirass", silverShell);
  for (const double s : {-1.0, 1.0}) {
    piece("pauldron", silverShell, 0.472 * s, 0.159, 0, -s * 0.21);
    piece("shoulderLip", brightRim, 0.472 * s, 0.159, 0, -s * 0.21);
    stud(0.5 * s, 0.188, 0.376, 0.051);
    for (const double d : {-1.0, 1.0}) {
      stud(0.35 * s, -0.072, 0.385 * d, 0.042);
      soft(antique, 0.153 * s, 0.019, 0.505 * d, 0.251, 0.054, 0.067, s * 0.38, 0, -s * d * 0.23);
      soft(trimGold, 0.153 * s, 0.026, 0.518 * d, 0.25, 0.04, 0.063, s * 0.38, 0, -s * d * 0.23);
    }
  }
  for (const double d : {-1.0, 1.0}) {
    ball(undercut, 0, -0.008, 0.544 * d, 0.257, 0.257, 0.073);
    ball(trimGold, 0, -0.008, 0.565 * d, 0.224, 0.224, 0.072);
    jewel(0, -0.008, 0.61 * d, 0.14, stage >= 7 ? moon : Colour("ff9444"));
  }
}
void silverPick() {
  piece("pickHead", silverShell);
  puff(antique, 0, 0.87, 0, 0.219, 0.243, 0.226);
  puff(trimGold, 0, 0.88, 0, 0.207, 0.239, 0.242);
  for (double d : {-1.0, 1.0}) {
    ball(antique, 0, 0.879, 0.12 * d, 0.114, 0.114, 0.041);
    ball(polished, 0, 0.879, 0.132 * d, 0.082, 0.082, 0.038);
  }
  tube(trimGold, 0, 0.015, 0, 0.127, 0.04, 0.127);
}

// What stop() puts back (keep.h).
static const Kept kept_armour{roughness, pipStart, reflective, crafted, silverFinish, polished, plate, brightRim, silverShell};
} }  // namespace bb
