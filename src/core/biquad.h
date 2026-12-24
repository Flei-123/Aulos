// SPDX-License-Identifier: MPL-2.0
// Second order filter (RBJ cookbook). Shared by the EQ, the synth and the
// loudness meter so there is exactly one set of coefficient formulas.
#ifndef AUL_CORE_BIQUAD_H
#define AUL_CORE_BIQUAD_H

#include "math.h"

#include <string>

namespace aul {

enum class FilterType { LowPass, HighPass, BandPass, Peak, LowShelf, HighShelf };

inline bool filterTypeFromName(const std::string &name, FilterType &out) {
    if (name == "lowpass") out = FilterType::LowPass;
    else if (name == "highpass") out = FilterType::HighPass;
    else if (name == "bandpass") out = FilterType::BandPass;
    else if (name == "peak") out = FilterType::Peak;
    else if (name == "lowshelf") out = FilterType::LowShelf;
    else if (name == "highshelf") out = FilterType::HighShelf;
    else return false;
    return true;
}

struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1 = 0, z2 = 0; /* transposed direct form II state */

    void set(FilterType type, float freq, float q, float gainDb, float sampleRate) {
        freq = clampf(freq, 10.0f, sampleRate * 0.45f);
        q = q < 0.05f ? 0.05f : q;
        const float w = 2.0f * kPi * freq / sampleRate;
        const float cw = std::cos(w), sw = std::sin(w);
        const float alpha = sw / (2.0f * q);
        const float a = std::pow(10.0f, gainDb / 40.0f);
        const float beta = 2.0f * std::sqrt(a) * alpha;
        float n0, n1, n2, d0, d1, d2;
        switch (type) {
            case FilterType::LowPass:
                n0 = (1 - cw) * 0.5f; n1 = 1 - cw; n2 = n0;
                d0 = 1 + alpha; d1 = -2 * cw; d2 = 1 - alpha; break;
            case FilterType::HighPass:
                n0 = (1 + cw) * 0.5f; n1 = -(1 + cw); n2 = n0;
                d0 = 1 + alpha; d1 = -2 * cw; d2 = 1 - alpha; break;
            case FilterType::BandPass:
                n0 = alpha; n1 = 0; n2 = -alpha;
                d0 = 1 + alpha; d1 = -2 * cw; d2 = 1 - alpha; break;
            case FilterType::Peak:
                n0 = 1 + alpha * a; n1 = -2 * cw; n2 = 1 - alpha * a;
                d0 = 1 + alpha / a; d1 = -2 * cw; d2 = 1 - alpha / a; break;
            case FilterType::LowShelf:
                n0 = a * ((a + 1) - (a - 1) * cw + beta);
                n1 = 2 * a * ((a - 1) - (a + 1) * cw);
                n2 = a * ((a + 1) - (a - 1) * cw - beta);
                d0 = (a + 1) + (a - 1) * cw + beta;
                d1 = -2 * ((a - 1) + (a + 1) * cw);
                d2 = (a + 1) + (a - 1) * cw - beta; break;
            default:
                n0 = a * ((a + 1) + (a - 1) * cw + beta);
                n1 = -2 * a * ((a - 1) + (a + 1) * cw);
                n2 = a * ((a + 1) + (a - 1) * cw - beta);
                d0 = (a + 1) - (a - 1) * cw + beta;
                d1 = 2 * ((a - 1) - (a + 1) * cw);
                d2 = (a + 1) - (a - 1) * cw - beta; break;
        }
        b0 = n0 / d0; b1 = n1 / d0; b2 = n2 / d0; a1 = d1 / d0; a2 = d2 / d0;
    }

    float process(float x) {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        /* denormals in a decaying tail cost a hundred times more than zeros */
        if (std::fabs(z1) < 1e-20f) z1 = 0;
        if (std::fabs(z2) < 1e-20f) z2 = 0;
        return y;
    }

    void reset() { z1 = z2 = 0; }
};

} // namespace aul

#endif
