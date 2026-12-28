/* math.h — what QuickJS and vendor/musl use of it. Only a function that the
 * linker leaves out calls round(), so vendor/musl does not have it. */
#pragma once
#include <features.h>
typedef float float_t;
typedef double double_t;
#define NAN __builtin_nanf("")
#define INFINITY __builtin_inff()
#define isnan(x) __builtin_isnan(x)
#define isfinite(x) __builtin_isfinite(x)
#define signbit(x) __builtin_signbit(x)
double acos(double), acosh(double), asin(double), asinh(double), atan(double),
    atanh(double), cbrt(double), ceil(double), cos(double), cosh(double),
    exp(double), expm1(double), fabs(double), floor(double), log(double),
    log10(double), log1p(double), log2(double), rint(double), round(double),
    sin(double), sinh(double), sqrt(double), tan(double), tanh(double),
    trunc(double);
double atan2(double, double), fmod(double, double), fmin(double, double),
    fmax(double, double), hypot(double, double), pow(double, double),
    modf(double, double *), scalbn(double, int);
long lrint(double);
