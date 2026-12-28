// SPDX-License-Identifier: MPL-2.0
// The muffling filter of voices and buses: two cascaded one pole sections,
// 12 dB/oct, which sounds like a wall instead of a blanket.
#ifndef AUL_CORE_LOWPASS_H
#define AUL_CORE_LOWPASS_H

#include "math.h"

#include <cmath>
#include <cstdint>

namespace aul {

struct LowPassState {
    float l1 = 0.0f, r1 = 0.0f, l2 = 0.0f, r2 = 0.0f;
};

struct LowPass {
    bool active = false;
    float a = 1.0f;

    LowPass(float cutoff, double sampleRate) {
        active = cutoff < (float)(sampleRate * 0.45);
        if (!active) return;
        float fc = clampf(cutoff, 20.0f, (float)(sampleRate * 0.45));
        a = 1.0f - std::exp(-2.0f * kPi * fc / (float)sampleRate);
    }

    /* A mono source feeds both sides with the same signal, so the right hand
     * filter would compute a bit identical result. Running one chain and
     * copying it halves the filter cost. */
    void run(LowPassState &s, uint32_t channels, float &left, float &right) const {
        s.l1 += a * (left - s.l1);
        s.l2 += a * (s.l1 - s.l2);
        if (channels == 1) {
            left = right = s.l2;
            return;
        }
        s.r1 += a * (right - s.r1);
        s.r2 += a * (s.r1 - s.r2);
        left = s.l2;
        right = s.r2;
    }
};

} // namespace aul

#endif
