#ifndef CHIRKY_HEADLESS_PORTABLE_MATH_H
#define CHIRKY_HEADLESS_PORTABLE_MATH_H
/* Force-included when the scripted-play game modules are compiled.

   C libraries disagree in the last bit of sinf, cosf, expf, powf and friends,
   and one bit is enough to move a pixel across a rounding boundary: Phosphor
   Run's robot differed by one colour level between two builds of the same
   source. A double-precision result rounded to float is the correctly rounded
   answer except within about 2^-29 of a tie, so every library then agrees.
   Operations that IEEE 754 already defines exactly (+ - * /, sqrtf, fmodf,
   floorf, roundf, fabsf, fminf, fmaxf...) are left alone.

   Only the scripted-play build uses this. The Pi and browser builds call
   their own C library directly. */
#include <math.h>

#define CHIRKY_PORTABLE_1(name) \
    static inline float chirky_portable_##name##f(float x) { return (float)name((double)x); }
#define CHIRKY_PORTABLE_2(name) \
    static inline float chirky_portable_##name##f(float x,float y) { return (float)name((double)x,(double)y); }
CHIRKY_PORTABLE_1(sin) CHIRKY_PORTABLE_1(cos) CHIRKY_PORTABLE_1(tan)
CHIRKY_PORTABLE_1(asin) CHIRKY_PORTABLE_1(acos) CHIRKY_PORTABLE_1(atan)
CHIRKY_PORTABLE_1(sinh) CHIRKY_PORTABLE_1(cosh) CHIRKY_PORTABLE_1(tanh)
CHIRKY_PORTABLE_1(exp) CHIRKY_PORTABLE_1(exp2) CHIRKY_PORTABLE_1(expm1)
CHIRKY_PORTABLE_1(log) CHIRKY_PORTABLE_1(log2) CHIRKY_PORTABLE_1(log10) CHIRKY_PORTABLE_1(log1p)
CHIRKY_PORTABLE_1(cbrt)
CHIRKY_PORTABLE_2(atan2) CHIRKY_PORTABLE_2(pow) CHIRKY_PORTABLE_2(hypot)
#undef CHIRKY_PORTABLE_1
#undef CHIRKY_PORTABLE_2

#define sinf chirky_portable_sinf
#define cosf chirky_portable_cosf
#define tanf chirky_portable_tanf
#define asinf chirky_portable_asinf
#define acosf chirky_portable_acosf
#define atanf chirky_portable_atanf
#define sinhf chirky_portable_sinhf
#define coshf chirky_portable_coshf
#define tanhf chirky_portable_tanhf
#define expf chirky_portable_expf
#define exp2f chirky_portable_exp2f
#define expm1f chirky_portable_expm1f
#define logf chirky_portable_logf
#define log2f chirky_portable_log2f
#define log10f chirky_portable_log10f
#define log1pf chirky_portable_log1pf
#define cbrtf chirky_portable_cbrtf
#define atan2f chirky_portable_atan2f
#define powf chirky_portable_powf
#define hypotf chirky_portable_hypotf
#endif
