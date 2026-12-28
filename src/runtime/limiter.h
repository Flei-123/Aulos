// SPDX-License-Identifier: MPL-2.0
#ifndef AUL_RUNTIME_LIMITER_H
#define AUL_RUNTIME_LIMITER_H

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace aul {

/* A game mixes an unknown number of voices, so the sum can exceed full scale
 * on a loud moment. Hard clipping sounds like a crack; this rides the gain
 * down instead (slow release ~250 ms) and only touches the signal above the
 * ceiling. The attack is immediate: a smoothed one lets the first millisecond
 * of every transient through above full scale. */
struct MasterLimiter {
    float gain = 1.0f;

    void process(float *stereo, uint32_t frames, uint32_t sampleRate) {
        const float ceiling = 0.97f;
        const float rel = 1.0f - std::exp(-1.0f / (0.250f * (float)sampleRate));
        float g = gain;
        for (uint32_t n = 0; n < frames; ++n) {
            float pk = std::max(std::fabs(stereo[n * 2 + 0]), std::fabs(stereo[n * 2 + 1]));
            float want = (pk > ceiling) ? (ceiling / pk) : 1.0f;
            g = want < g ? want : g + rel * (want - g);
            if (g > 1.0f) g = 1.0f;
            if (g < 0.0f) g = 0.0f;
            stereo[n * 2 + 0] *= g;
            stereo[n * 2 + 1] *= g;
        }
        gain = g;
    }
};

} // namespace aul

#endif
