// SPDX-License-Identifier: MPL-2.0
// sin, cos and exp with the same bits on every platform: the C library's may
// differ in the last place, and speech must render identically everywhere.
#ifndef AUL_VOICE_DET_MATH_H
#define AUL_VOICE_DET_MATH_H

#include <cmath>
#include <cstdint>

namespace aul::voice {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTau = 2.0 * kPi;

inline double det_sin(double x) {
    x -= kTau * std::floor(x / kTau + 0.5);            /* -pi..pi */
    if (x > kPi / 2) x = kPi - x;
    else if (x < -kPi / 2) x = -kPi - x;
    const double s = x * x;
    return x * (1.0 + s * (-1.0 / 6 + s * (1.0 / 120 + s * (-1.0 / 5040 + s * (1.0 / 362880 +
                s * (-1.0 / 39916800))))));
}

inline double det_cos(double x) { return det_sin(x + kPi / 2); }

inline double det_exp(double x) {
    const double ln2 = 0.69314718055994530942;
    const double k = std::floor(x / ln2 + 0.5);
    const double r = x - k * ln2;
    double sum = 1.0, term = 1.0;
    for (int i = 1; i <= 12; ++i) {
        term *= r / i;
        sum += term;
    }
    return std::ldexp(sum, (int)k);                     /* exact */
}

/* 2^(semitones/12) */
inline double det_semitones(double semitones) {
    return det_exp(semitones * 0.05776226504666210911);
}

/* Fixed seed noise, -1..1. */
struct Noise {
    uint32_t state = 0x2545F491u;
    double next() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return (double)state / 2147483648.0 - 1.0;
    }
};

/* Recursive filters decay into denormals, which are slow and may be flushed
 * on one platform and not another. */
inline double flush(double v) { return (v < 1e-25 && v > -1e-25) ? 0.0 : v; }

} // namespace aul::voice

#endif
