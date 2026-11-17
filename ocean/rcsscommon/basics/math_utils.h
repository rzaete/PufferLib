#ifndef MATH_UTILS_H
#define MATH_UTILS_H

#include <stdlib.h>
#include <stdbool.h>
#include <math.h>
#include "puf_fn.h"

#define EPS 1.0e-10f
#define MY_PIf 3.14159265358979323846f
#define TWO_PIF (2.0f * MY_PIf)
#define DEG2RAD_COEF (MY_PIf/180.0f)
#define RAD2DEG_COEF (180.0f/MY_PIf)

PUF_FN static inline float r(float x, float y) {
    return sqrtf(x * x + y * y);
}

PUF_FN static inline float r2(float x, float y) {
    return x * x + y * y;
}

PUF_FN static inline float th(float x, float y) {
    return (x == 0.0f) && (y == 0.0f) ? 0.0f : atan2f(y, x);
}

PUF_FN static inline float distance(float x1, float y1, float x2, float y2) {
    return r(x1 - x2, y1 - y2);
}

PUF_FN static inline float distance2(float x1, float y1, float x2, float y2) {
    return r2(x1 - x2, y1 - y2);
}

PUF_FN static inline void normalize(float *x, float *y, const float l) {
    float vec_r = r(*x, *y);
    float coef = (l / fmaxf(vec_r, EPS));
    *x *= coef;
    *y *= coef;
}

PUF_FN static inline float add_eps(float x) {
    return nextafterf(x, HUGE_VALF);
}

PUF_FN static inline float subtract_eps(float x) {
    return nextafterf(x, -HUGE_VALF);
}

PUF_FN static inline void rotate(float *x, float *y, const float ang) {
    float c = cosf(ang);
    float s = sinf(ang);
    float new_x = (*x) * c - (*y) * s;
    float new_y = (*x) * s + (*y) * c;
    *x = new_x;
    *y = new_y;
}

PUF_FN static inline unsigned int puf_rand(unsigned int *seed) {
#ifdef __CUDA_ARCH__
    unsigned int x = *seed;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *seed = x ? x : 0xA341316Cu;
    return *seed;
#else
    return (unsigned int)rand_r(seed);
#endif
}

PUF_FN static inline float drand(unsigned int *seed, float low, float high) {
    if (low > high) {
        float temp = low;
        low = high;
        high = temp;
    }

    if (high - low < 1.0e-10f)
        return (low + high) * 0.5f;

#ifdef __CUDA_ARCH__
    return low + (puf_rand(seed) * (1.0f / 4294967296.0f)) * (high - low);
#else
    return low + ((float)puf_rand(seed) / (float)RAND_MAX) * (high - low);
#endif
}

PUF_FN static inline float brand(unsigned int *seed, float prob) {
#ifdef __CUDA_ARCH__
    return (puf_rand(seed) * (1.0f / 4294967296.0f)) < prob;
#else
    return (float)puf_rand(seed) / (RAND_MAX + 1.0) < prob;
#endif
}

PUF_FN static inline float normalize_angle(float ang) {
    if (fabsf(ang) > TWO_PIF)
        ang = fmodf(ang, TWO_PIF);
    if (ang < -MY_PIf)
        ang += TWO_PIF;
    if (ang > MY_PIf)
        ang -= TWO_PIF;
    return ang;
}

PUF_FN static inline float Deg2Rad(const float a) {
    return a * DEG2RAD_COEF;
}

PUF_FN static inline float clamp(float x, float low, float high) {
    if (x < low)
        return low;
    if (x > high)
        return high;
    return x;
}

PUF_FN static inline float bound(float low, float value, float high) {
    return fminf(fmaxf(low, value), high);
}

PUF_FN static inline void from_polar(float r, float ang, float *out_x, float *out_y) {
    *out_x = r * cosf(ang);
    *out_y = r * sinf(ang);
}

PUF_FN static inline bool between(float x, float y, float begin_x, float begin_y, float end_x, float end_y) {
    if (begin_x > end_x) {
        return between(x, y, end_x, end_y, begin_x, begin_y);
    }

    if (begin_x <= x && x <= end_x) {
        if (begin_y < end_y)
            return begin_y <= y && y <= end_y;
        else
            return begin_y >= y && y >= end_y;
    }

    return false;
}

PUF_FN static inline float normalize_angle_deg(float deg) {
    while (deg > 180.0f) deg -= 360.0f;
    while (deg < -180.0f) deg += 360.0f;
    return deg;
}

PUF_FN static inline float Rad2Deg(float a) {
    return a * RAD2DEG_COEF;
}

PUF_FN static inline int Rad2IDegRound(const float a) {
    return (int)rint(Rad2Deg(a));
}

PUF_FN static inline float sign(float x) {
    return (0.0f < x) - (x < 0.0f);
}

PUF_FN inline float Quantize(const float v, const float q) {
    return (q < EPS ? v : rintf(v / q) * q);
}

#endif // MATH_UTILS_H
