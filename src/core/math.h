// SPDX-License-Identifier: MPL-2.0
#ifndef AUL_CORE_MATH_H
#define AUL_CORE_MATH_H

#include <cmath>
#include <cstdint>

namespace aul {

constexpr float kPi = 3.14159265358979323846f;

struct Vec3 {
    float x = 0, y = 0, z = 0;
};

inline Vec3 sub(const Vec3 &a, const Vec3 &b) { return Vec3{a.x - b.x, a.y - b.y, a.z - b.z}; }
inline float dot(const Vec3 &a, const Vec3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3 &a, const Vec3 &b) {
    return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(const Vec3 &a) { return std::sqrt(dot(a, a)); }
inline Vec3 normalized(const Vec3 &a) {
    float l = length(a);
    if (l < 1e-6f) return Vec3{0, 0, 0};
    return Vec3{a.x / l, a.y / l, a.z / l};
}
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float dbToGain(float db) { return std::pow(10.0f, db / 20.0f); }
inline float gainToDb(float gain) { return 20.0f * std::log10(gain > 1e-9f ? gain : 1e-9f); }

/* xorshift32: tiny, seedable, identical on every platform */
inline uint32_t nextRandom(uint32_t &state) {
    uint32_t x = state ? state : 0x9e3779b9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    state = x;
    return x;
}
/* uniform in [-1, 1] */
inline float randomBipolar(uint32_t &state) {
    return ((float)(nextRandom(state) >> 8) / 8388608.0f) - 1.0f;
}
inline float randomUnit(uint32_t &state) {
    return (float)(nextRandom(state) >> 8) / 16777216.0f;
}

} // namespace aul

#endif
