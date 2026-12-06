/* Fast, libm-free math and RGB565 pixel helpers shared across face renderers (IRAM-safe). */
#pragma once
#include "face.h"
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct { float x, y, z; } v3;

static inline v3 v3s(v3 a, float k) { return (v3){a.x * k, a.y * k, a.z * k}; }
static inline v3 v3sub(v3 a, v3 b) { return (v3){a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline float dot(v3 a, v3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static inline float mx(float a, float b) { return a > b ? a : b; }
static inline float mn(float a, float b) { return a < b ? a : b; }
static inline int mini(int a, int b) { return a < b ? a : b; }
static inline int maxi(int a, int b) { return a > b ? a : b; }

static inline float rsqrt(float x)
{
    union { float f; uint32_t i; } u = {x};
    u.i = 0x5F375A86u - (u.i >> 1);
    float y = u.f;
    y *= 1.5f - 0.5f * x * y * y;
    y *= 1.5f - 0.5f * x * y * y;
    return y;
}

static inline float sqrt_fast(float x) { return x > 0 ? x * rsqrt(x) : 0; }

static inline float sin_fast(float x)
{
    float t = x * 0.15915494f;
    t -= (float)(int)t;
    if (t < 0) t += 1;
    float y = (t - 0.5f) * 6.2831853f;
    if (y > 1.5707963f) y = 3.1415927f - y;
    else if (y < -1.5707963f) y = -3.1415927f - y;
    float y2 = y * y;
    return -y * (1 + y2 * (-0.16666667f + y2 * (0.0083333310f + y2 * -0.00019840874f)));
}

static inline float cos_fast(float x) { return sin_fast(x + 1.5707963f); }

static inline float atan2_fast(float y, float x)
{
    float ax = fabsf(x), ay = fabsf(y), hi = mx(ax, ay);
    if (hi <= 0) return 0;
    float t = mn(ax, ay) / hi, t2 = t * t;
    float a = t * (0.99997726f + t2 * (-0.33262347f + t2 * (0.19354346f + t2 * (-0.11643287f + t2 * (0.05265332f + t2 * -0.01172120f)))));
    if (ay > ax) a = 1.5707963f - a;
    if (x < 0) a = 3.1415927f - a;
    return y < 0 ? -a : a;
}

static inline float off_int(float v)
{
    float d = fabsf(v - (float)(int)v);
    return d > 0.5f ? 1 - d : d;
}

static inline uint16_t swap_if(uint16_t c, bool sw) { return sw ? (uint16_t)(c << 8 | c >> 8) : c; }

static inline uint16_t rgb565_from_888(uint32_t rgb)
{
    return (uint16_t)(((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
}

static inline face_rect_t rect_union(face_rect_t a, face_rect_t b)
{
    if (a.x2 < a.x1) return b;
    if (b.x2 < b.x1) return a;
    return (face_rect_t){mini(a.x1, b.x1), mini(a.y1, b.y1), maxi(a.x2, b.x2), maxi(a.y2, b.y2)};
}

static inline uint16_t mix565(uint16_t a, uint16_t b, float t)
{
    int r = (int)(((a >> 11) & 31) * (1 - t) + ((b >> 11) & 31) * t + 0.5f);
    int g = (int)(((a >> 5) & 63) * (1 - t) + ((b >> 5) & 63) * t + 0.5f);
    int bl = (int)((a & 31) * (1 - t) + (b & 31) * t + 0.5f);
    return (uint16_t)(r << 11 | g << 5 | bl);
}

/* Fast integer RGB565 blend, alpha a in 0..32 (0 = bg, 32 = fg), carry-free bit packing. */
static inline uint16_t blend565_u5(uint16_t fg, uint16_t bg, uint32_t a)
{
    uint32_t f = (fg | ((uint32_t)fg << 16)) & 0x07E0F81FUL;
    uint32_t b = (bg | ((uint32_t)bg << 16)) & 0x07E0F81FUL;
    uint32_t res = ((f * a + b * (32U - a)) >> 5) & 0x07E0F81FUL;
    return (uint16_t)(res | (res >> 16));
}

static inline uint16_t pixel_blend(uint16_t eye, uint16_t pupil, float shade, float p, float a, uint16_t dst, int x, int y)
{
    static const float bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    float d = (bayer[y & 3][x & 3] + 0.5f) / 16.0f;
    float e = shade * (1 - p) * a, q = p * a, k = 1 - a;
    int r = (int)(((eye >> 11) & 31) * e + ((pupil >> 11) & 31) * q + ((dst >> 11) & 31) * k + d);
    int g = (int)(((eye >> 5) & 63) * e + ((pupil >> 5) & 63) * q + ((dst >> 5) & 63) * k + d);
    int b = (int)((eye & 31) * e + (pupil & 31) * q + (dst & 31) * k + d);
    return (uint16_t)((r > 31 ? 31 : r) << 11 | (g > 63 ? 63 : g) << 5 | (b > 31 ? 31 : b));
}

static inline float rbox(float x, float y, float hw, float hh, float r)
{
    float qx = fabsf(x) - hw + r, qy = fabsf(y) - hh + r;
    float ox = mx(qx, 0), oy = mx(qy, 0);
    return sqrt_fast(ox * ox + oy * oy) + mn(mx(qx, qy), 0) - r;
}

static inline float heart(float x, float y)
{
    x = fabsf(x);
    if (y + x > 1) {
        float dx = x - 0.25f, dy = y - 0.75f;
        return sqrt_fast(dx * dx + dy * dy) - 0.35355f;
    }
    float ax = x, ay = y - 1, m = 0.5f * mx(x + y, 0), bx = x - m, by = y - m;
    float d = mn(ax * ax + ay * ay, bx * bx + by * by);
    return sqrt_fast(d) * (x > y ? 1 : -1);
}

/* 4-point star (astroid) SDF, negative inside */
static inline float star4_sdf(float x, float y, float r)
{
    float ax = fabsf(x), ay = fabsf(y);
    float d1 = ax * 0.85f + ay * 0.28f - r;
    float d2 = ay * 0.85f + ax * 0.28f - r;
    float d3 = sqrt_fast(ax * ax + ay * ay) - r * 0.42f;
    return mn(mn(d1, d2), d3);
}
