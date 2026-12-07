#include <math.h>
#include <stdlib.h>

/* Integer results are returned as long long so the full 64-bit register is valid. */

long long forx_math_abs(long long x) { return x < 0 ? -x : x; }
long long forx_math_min(long long a, long long b) { return a < b ? a : b; }
long long forx_math_max(long long a, long long b) { return a > b ? a : b; }
long long forx_math_clamp(long long v, long long lo, long long hi) { return v < lo ? lo : (v > hi ? hi : v); }
long long forx_math_sign(long long x) { return (x > 0) - (x < 0); }
void forx_math_seed(long long value) { srand((unsigned int)value); }
long long forx_math_random(void) { return (long long)rand(); }

double forx_math_absf(double x) { return fabs(x); }
double forx_math_minf(double a, double b) { return fmin(a, b); }
double forx_math_maxf(double a, double b) { return fmax(a, b); }
double forx_math_clampf(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
long long forx_math_signf(double x) { return (x > 0.0) - (x < 0.0); }
double forx_math_randomFloat(void) { return (double)rand() / ((double)RAND_MAX + 1.0); }

double forx_math_sqrt(double x) { return sqrt(x); }
double forx_math_pow(double b, double e) { return pow(b, e); }
double forx_math_exp(double x) { return exp(x); }
double forx_math_log(double x) { return log(x); }
double forx_math_log10(double x) { return log10(x); }
double forx_math_log2(double x) { return log2(x); }
double forx_math_sin(double x) { return sin(x); }
double forx_math_cos(double x) { return cos(x); }
double forx_math_tan(double x) { return tan(x); }
double forx_math_asin(double x) { return asin(x); }
double forx_math_acos(double x) { return acos(x); }
double forx_math_atan(double x) { return atan(x); }
double forx_math_atan2(double y, double x) { return atan2(y, x); }
double forx_math_sinh(double x) { return sinh(x); }
double forx_math_cosh(double x) { return cosh(x); }
double forx_math_tanh(double x) { return tanh(x); }
double forx_math_hypot(double x, double y) { return hypot(x, y); }
double forx_math_fmod(double x, double y) { return fmod(x, y); }
double forx_math_floor(double x) { return floor(x); }
double forx_math_ceil(double x) { return ceil(x); }
double forx_math_round(double x) { return round(x); }
long long forx_math_isNaN(double x) { return isnan(x) != 0; }
long long forx_math_isFinite(double x) { return isfinite(x) != 0; }
double forx_math_pi(void) { return 3.14159265358979323846; }
double forx_math_e(void) { return 2.71828182845904523536; }
