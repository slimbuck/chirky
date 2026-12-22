// Numbers and text with the meaning they had in the game's script.
//
// The game layer was a script; every number in it was a 64-bit float and
// its pictures were checked against that arithmetic. Keep it: compute in
// double, store to float only where the renderer's records are float, and
// build with -ffp-contract=off so a*b+c is two roundings, as it was.
//
// Everything of the game's is in namespace bb, where round, min, max, abs
// and hypot are the ones below and not the C library's.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <array>
#include <deque>
#include <functional>
#include <initializer_list>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace bb { namespace {

const double PI = 3.141592653589793, TAU = 2 * PI;
using std::sin; using std::cos; using std::tan; using std::atan2; using std::sqrt; using std::exp; using std::pow;

// Why the game is over, once it is: something failed (why says what), or the
// run ended some other way (the console has gone; the town was only being
// compiled). code is what a program of its own would return for it.
//
// Nothing here ends the process: the game may be one part of a larger
// program. fail() and leave() record the first ending and return, the code
// that called them carries on to the end of the step it is in with a value
// that is safe to carry on with, and setup() and step() (frame.h) then
// report that the game is over. Whoever called those decides what happens
// next (main.cpp).
struct Ending { bool over = false; int code = 0; std::string why; };
inline Ending ending;
inline void fail(const std::string &why) { if (!ending.over) ending = {true, 1, why.empty() ? "no reason given" : why}; }
inline void leave(int code) { if (!ending.over) ending = {true, code, ""}; }

inline double abs(double x) { return std::fabs(x); }
inline double floor(double x) { return std::floor(x); }
inline double ceil(double x) { return std::ceil(x); }
// Halves go up, as Math.round takes them: round(-2.5) is -2.
inline double round(double x) { double f = std::floor(x); return x - f >= 0.5 ? f + 1 : f; }
inline double min(double a, double b) { return b < a ? b : a; }
inline double max(double a, double b) { return b > a ? b : a; }
template <class... T> double min(double a, double b, T... rest) { return min(min(a, b), rest...); }
template <class... T> double max(double a, double b, T... rest) { return max(max(a, b), rest...); }
// Math.hypot as V8 computes it: scaled by the largest, summed with compensation.
template <class... T> double hypot(T... values) {
  const double v[] = {std::fabs((double)values)...};
  double top = 0;
  for (double x : v) if (x > top) top = x;
  if (top == 0) return 0;
  double sum = 0, compensation = 0;
  for (double x : v) {
    double n = x / top, summand = n * n - compensation, preliminary = sum + summand;
    compensation = (preliminary - sum) - summand;
    sum = preliminary;
  }
  return std::sqrt(sum) * top;
}
inline double sign(double x) { return x > 0 ? 1 : x < 0 ? -1 : x; }
inline double clamp(double n, double a = 0, double b = 1) { return max(a, min(b, n)); }
inline double mix(double a, double b, double t) { return a + (b - a) * t; }
inline double ease(double k, double dt) { return 1 - exp(-k * dt); }
inline double angle(double a, double b, double t) { return a + atan2(sin(b - a), cos(b - a)) * t; }
// The remainder keeps the sign of the dividend, as % does on numbers.
inline double mod(double a, double b) { return std::fmod(a, b); }
// What a typed array keeps of a number: toward zero, wrapped to the width.
inline uint8_t toU8(double v) { return std::isfinite(v) ? (uint8_t)(int64_t)std::trunc(v) : 0; }
inline int16_t toI16(double v) { return std::isfinite(v) ? (int16_t)(int64_t)std::trunc(v) : 0; }
inline int32_t toI32(double v) { return std::isfinite(v) ? (int32_t)(uint32_t)(int64_t)std::trunc(std::fmod(v, 4294967296.0)) : 0; }

using Vec3 = std::array<double, 3>;
using Vec4 = std::array<double, 4>;
using Text = std::string;

// Text is UTF-8 here and was UTF-16 in the script; lengths and positions the
// script counted in characters are counted in characters here too.
inline bool charStart(char c) { return ((unsigned char)c & 0xc0) != 0x80; }
inline int chars(std::string_view s) { int n = 0; for (char c : s) n += charStart(c); return n; }
// Byte offset of character number n (or the end).
inline size_t charAt(std::string_view s, int n) {
  size_t i = 0;
  for (; i < s.size(); i++) if (charStart(s[i]) && n-- == 0) break;
  return i;
}
inline Text slice(std::string_view s, int from, int to = 1 << 30) {
  size_t a = charAt(s, from), b = charAt(s, to);
  return Text(s.substr(a, b > a ? b - a : 0));
}
// The code point at a byte offset, and how many bytes it takes.
inline uint32_t codePoint(std::string_view s, size_t i, int *bytes = nullptr) {
  unsigned char c = s[i];
  int n = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
  uint32_t v = n == 1 ? c : c & (0xff >> (n + 1));
  for (int k = 1; k < n && i + k < s.size(); k++) v = v << 6 | ((unsigned char)s[i + k] & 0x3f);
  if (bytes) *bytes = n;
  return v;
}
inline std::vector<Text> split(std::string_view s, char by) {
  std::vector<Text> out; size_t a = 0;
  for (size_t i = 0; i <= s.size(); i++) if (i == s.size() || s[i] == by) { out.emplace_back(s.substr(a, i - a)); a = i + 1; }
  return out;
}
inline bool startsWith(std::string_view s, std::string_view head) { return s.substr(0, head.size()) == head; }
// A number as the script printed it into text: whole numbers without a point.
inline Text str(double v) {
  char b[32];
  if (v == std::floor(v) && std::fabs(v) < 1e15) snprintf(b, sizeof b, "%lld", (long long)v);
  else snprintf(b, sizeof b, "%.17g", v);
  return b;
}
} }  // namespace bb
