// The matrix and vector operations the game uses, with the arithmetic of the
// library the script used (glMatrix 3): the same products in the same order.
// A Mat is 16 floats, column-major, as the renderer takes them; a MatD is the
// same in doubles, for results the script kept in a plain array. Every
// product is formed in double and rounded once on storing.
#pragma once
#include "js.h"

namespace bb { namespace {

struct Mat { float v[16]; float &operator[](int i) { return v[i]; } float operator[](int i) const { return v[i]; } };
struct MatD { double v[16]; double &operator[](int i) { return v[i]; } double operator[](int i) const { return v[i]; } };

namespace mat4 {
template <class O> void identity(O &&o) { for (int i = 0; i < 16; i++) o[i] = i % 5 == 0; }
inline Mat create() { Mat m; identity(m); return m; }
template <class O, class A> void copy(O &&o, const A &a) { for (int i = 0; i < 16; i++) o[i] = a[i]; }
template <class O, class A> void translate(O &&o, const A &a, const Vec3 &t) {
  double x = t[0], y = t[1], z = t[2], r[16];
  for (int i = 0; i < 12; i++) r[i] = a[i];
  for (int k = 0; k < 4; k++) r[12 + k] = (double)a[k] * x + (double)a[4 + k] * y + (double)a[8 + k] * z + (double)a[12 + k];
  for (int i = 0; i < 16; i++) o[i] = r[i];
}
template <class O, class A> void scale(O &&o, const A &a, const Vec3 &s) {
  double r[16];
  for (int k = 0; k < 4; k++) { r[k] = (double)a[k] * s[0]; r[4 + k] = (double)a[4 + k] * s[1]; r[8 + k] = (double)a[8 + k] * s[2]; r[12 + k] = a[12 + k]; }
  for (int i = 0; i < 16; i++) o[i] = r[i];
}
// Rotations mix two columns: p and q are their first elements.
template <class O, class A> void turn(O &&o, const A &a, double rad, int p, int q) {
  double s = sin(rad), c = cos(rad), r[16];
  for (int i = 0; i < 16; i++) r[i] = a[i];
  for (int k = 0; k < 4; k++) { double u = a[p + k], w = a[q + k]; r[p + k] = u * c + w * s; r[q + k] = w * c - u * s; }
  for (int i = 0; i < 16; i++) o[i] = r[i];
}
template <class O, class A> void rotateX(O &&o, const A &a, double rad) { turn(o, a, rad, 4, 8); }
template <class O, class A> void rotateZ(O &&o, const A &a, double rad) { turn(o, a, rad, 0, 4); }
template <class O, class A> void rotateY(O &&o, const A &a, double rad) {
  double s = sin(rad), c = cos(rad), r[16];
  for (int i = 0; i < 16; i++) r[i] = a[i];
  for (int k = 0; k < 4; k++) { double u = a[k], w = a[8 + k]; r[k] = u * c - w * s; r[8 + k] = u * s + w * c; }
  for (int i = 0; i < 16; i++) o[i] = r[i];
}
template <class O, class A, class B> void multiply(O &&o, const A &a, const B &b) {
  double r[16];
  for (int j = 0; j < 4; j++)
    for (int k = 0; k < 4; k++)
      r[j * 4 + k] = (double)b[j * 4] * (double)a[k] + (double)b[j * 4 + 1] * (double)a[4 + k] + (double)b[j * 4 + 2] * (double)a[8 + k] + (double)b[j * 4 + 3] * (double)a[12 + k];
  for (int i = 0; i < 16; i++) o[i] = r[i];
}
template <class O, class A> bool invert(O &&o, const A &m) {
  double a00 = m[0], a01 = m[1], a02 = m[2], a03 = m[3], a10 = m[4], a11 = m[5], a12 = m[6], a13 = m[7],
         a20 = m[8], a21 = m[9], a22 = m[10], a23 = m[11], a30 = m[12], a31 = m[13], a32 = m[14], a33 = m[15];
  double b00 = a00 * a11 - a01 * a10, b01 = a00 * a12 - a02 * a10, b02 = a00 * a13 - a03 * a10, b03 = a01 * a12 - a02 * a11,
         b04 = a01 * a13 - a03 * a11, b05 = a02 * a13 - a03 * a12, b06 = a20 * a31 - a21 * a30, b07 = a20 * a32 - a22 * a30,
         b08 = a20 * a33 - a23 * a30, b09 = a21 * a32 - a22 * a31, b10 = a21 * a33 - a23 * a31, b11 = a22 * a33 - a23 * a32;
  double det = b00 * b11 - b01 * b10 + b02 * b09 + b03 * b08 - b04 * b07 + b05 * b06;
  if (!det) return false;
  det = 1 / det;
  double r[16] = {
    (a11 * b11 - a12 * b10 + a13 * b09) * det, (a02 * b10 - a01 * b11 - a03 * b09) * det, (a31 * b05 - a32 * b04 + a33 * b03) * det, (a22 * b04 - a21 * b05 - a23 * b03) * det,
    (a12 * b08 - a10 * b11 - a13 * b07) * det, (a00 * b11 - a02 * b08 + a03 * b07) * det, (a32 * b02 - a30 * b05 - a33 * b01) * det, (a20 * b05 - a22 * b02 + a23 * b01) * det,
    (a10 * b10 - a11 * b08 + a13 * b06) * det, (a01 * b08 - a00 * b10 - a03 * b06) * det, (a30 * b04 - a31 * b02 + a33 * b00) * det, (a21 * b02 - a20 * b04 - a23 * b00) * det,
    (a11 * b07 - a10 * b09 - a12 * b06) * det, (a00 * b09 - a01 * b07 + a02 * b06) * det, (a31 * b01 - a30 * b03 - a32 * b00) * det, (a20 * b03 - a21 * b01 + a22 * b00) * det};
  for (int i = 0; i < 16; i++) o[i] = r[i];
  return true;
}
template <class O> void lookAt(O &&o, const Vec3 &eye, const Vec3 &center, const Vec3 &up) {
  double eyex = eye[0], eyey = eye[1], eyez = eye[2], upx = up[0], upy = up[1], upz = up[2];
  if (abs(eyex - center[0]) < 1e-6 && abs(eyey - center[1]) < 1e-6 && abs(eyez - center[2]) < 1e-6) return identity(o);
  double z0 = eyex - center[0], z1 = eyey - center[1], z2 = eyez - center[2], len = 1 / sqrt(z0 * z0 + z1 * z1 + z2 * z2);
  z0 *= len; z1 *= len; z2 *= len;
  double x0 = upy * z2 - upz * z1, x1 = upz * z0 - upx * z2, x2 = upx * z1 - upy * z0;
  len = sqrt(x0 * x0 + x1 * x1 + x2 * x2);
  if (len) { len = 1 / len; x0 *= len; x1 *= len; x2 *= len; } else x0 = x1 = x2 = 0;
  double y0 = z1 * x2 - z2 * x1, y1 = z2 * x0 - z0 * x2, y2 = z0 * x1 - z1 * x0;
  len = sqrt(y0 * y0 + y1 * y1 + y2 * y2);
  if (len) { len = 1 / len; y0 *= len; y1 *= len; y2 *= len; } else y0 = y1 = y2 = 0;
  double r[16] = {x0, y0, z0, 0, x1, y1, z1, 0, x2, y2, z2, 0,
                  -(x0 * eyex + x1 * eyey + x2 * eyez), -(y0 * eyex + y1 * eyey + y2 * eyez), -(z0 * eyex + z1 * eyey + z2 * eyez), 1};
  for (int i = 0; i < 16; i++) o[i] = r[i];
}
template <class O> void perspectiveZO(O &&o, double fovy, double aspect, double near, double far) {
  double f = 1 / tan(fovy / 2), nf = 1 / (near - far);
  double r[16] = {f / aspect, 0, 0, 0, 0, f, 0, 0, 0, 0, far * nf, -1, 0, 0, far * near * nf, 0};
  for (int i = 0; i < 16; i++) o[i] = r[i];
}
template <class O> void orthoZO(O &&o, double left, double right, double bottom, double top, double near, double far) {
  double lr = 1 / (left - right), bt = 1 / (bottom - top), nf = 1 / (near - far);
  double r[16] = {-2 * lr, 0, 0, 0, 0, -2 * bt, 0, 0, 0, 0, nf, 0, (left + right) * lr, (top + bottom) * bt, near * nf, 1};
  for (int i = 0; i < 16; i++) o[i] = r[i];
}
}

namespace vec3 {
inline Vec3 normalize(const Vec3 &a) {
  double len = a[0] * a[0] + a[1] * a[1] + a[2] * a[2];
  if (len > 0) len = 1 / sqrt(len);
  return {a[0] * len, a[1] * len, a[2] * len};
}
inline Vec3 add(const Vec3 &a, const Vec3 &b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
inline Vec3 subtract(const Vec3 &a, const Vec3 &b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
inline Vec3 scale(const Vec3 &a, double s) { return {a[0] * s, a[1] * s, a[2] * s}; }
inline Vec3 scaleAndAdd(const Vec3 &a, const Vec3 &b, double s) { return {a[0] + b[0] * s, a[1] + b[1] * s, a[2] + b[2] * s}; }
inline Vec3 cross(const Vec3 &a, const Vec3 &b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
}
namespace vec4 {
template <class M> Vec4 transformMat4(const Vec4 &a, const M &m) {
  double x = a[0], y = a[1], z = a[2], w = a[3];
  return {(double)m[0] * x + (double)m[4] * y + (double)m[8] * z + (double)m[12] * w, (double)m[1] * x + (double)m[5] * y + (double)m[9] * z + (double)m[13] * w,
          (double)m[2] * x + (double)m[6] * y + (double)m[10] * z + (double)m[14] * w, (double)m[3] * x + (double)m[7] * y + (double)m[11] * z + (double)m[15] * w};
}
}
} }  // namespace bb
