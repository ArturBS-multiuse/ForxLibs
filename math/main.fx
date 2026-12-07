// math: floating-point and integer helpers implemented in C (native.c).
// Functions are called as math.name(...). Integer and float versions have distinct names:
// abs/min/max/clamp/sign work on int; absf/minf/maxf/clampf/signf work on float64.

extern func abs(x int) int;
extern func min(a int, b int) int;
extern func max(a int, b int) int;
extern func clamp(value int, low int, high int) int;
extern func sign(x int) int;
extern func seed(value int) void;
extern func random() int;

extern func absf(x float64) float64;
extern func minf(a float64, b float64) float64;
extern func maxf(a float64, b float64) float64;
extern func clampf(value float64, low float64, high float64) float64;
extern func signf(x float64) int;
extern func randomFloat() float64;

extern func sqrt(x float64) float64;
extern func pow(base float64, exponent float64) float64;
extern func exp(x float64) float64;
extern func log(x float64) float64;
extern func log10(x float64) float64;
extern func log2(x float64) float64;
extern func sin(x float64) float64;
extern func cos(x float64) float64;
extern func tan(x float64) float64;
extern func asin(x float64) float64;
extern func acos(x float64) float64;
extern func atan(x float64) float64;
extern func atan2(y float64, x float64) float64;
extern func sinh(x float64) float64;
extern func cosh(x float64) float64;
extern func tanh(x float64) float64;
extern func hypot(x float64, y float64) float64;
extern func fmod(x float64, y float64) float64;
extern func floor(x float64) float64;
extern func ceil(x float64) float64;
extern func round(x float64) float64;
extern func isNaN(x float64) bool;
extern func isFinite(x float64) bool;
extern func pi() float64;
extern func e() float64;
