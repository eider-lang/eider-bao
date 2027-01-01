// What ffi.mjs calls: what is passed in registers, on the stack, in both, and back.
#include <stdint.h>
#ifdef _WIN32
#define OUT __declspec(dllexport)
#else
#define OUT
#endif
// Each argument counts by its place, so that none can be another's.
OUT int64_t ints(int8_t a, uint8_t b, int16_t c, uint16_t d, int32_t e, uint32_t f, int64_t g, uint64_t h, int8_t i, int16_t j, int32_t k, int64_t l) { return a + 2ll * b + 3ll * c + 4ll * d + 5ll * e + 6ll * f + 7 * g + 8 * (int64_t)h + 9 * i + 10 * j + 11ll * k + 12 * l; }
OUT double floats(float a, double b, float c, double d, float e, double f, float g, double h, float i, float j, double k) { return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g + 8 * h + 9 * i + 10 * j + 11 * k; }
OUT double mixed(int32_t a, double b, float c, int64_t d, double e, uint8_t f, const char* g, float h, int32_t i, int32_t j, int8_t k, double l, double m, double n, double o, float p) { return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g[0] + 8 * h + 9 * i + 10 * j + 11 * k + 12 * l + 13 * m + 14 * n + 15 * o + 16 * p; }
OUT float half(float x) { return x / 2; }
OUT int8_t low(int32_t x) { return (int8_t)x; }
OUT uint64_t most(void) { return UINT64_MAX; }
OUT void nothing(void) { }
typedef double (*Mixed)(int32_t, double, float, int64_t, double, uint8_t, const char*, float, int32_t, int32_t, int8_t, double, double, double, double, float);
OUT double back(Mixed call) { return call(-1, 2.5, 3.5f, -4, 5.5, 6, "g", 8.5f, -9, 10, -11, 12.5, 13.5, 14.5, 15.5, 16.5f); }
typedef int64_t (*Ints)(int8_t, uint8_t, int16_t, uint16_t, int32_t, uint32_t, int64_t, uint64_t, int8_t, int16_t, int32_t, int64_t);
OUT int64_t backInts(Ints call) { return call(-1, 2, -3, 4, -5, 6, -7, 8, -9, 10, -11, 12); }
typedef float (*Float)(float);
OUT float backFloat(Float call) { return call(1.5f) + call(2.5f); }
