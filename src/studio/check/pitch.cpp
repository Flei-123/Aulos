// SPDX-License-Identifier: MPL-2.0
#include "pitch.h"

#include "core/math.h"

#include <algorithm>
#include <vector>

namespace aul::studio {

Pitch detectPitch(const Clip &clip, size_t from) {
    constexpr size_t kWindow = 4096;
    constexpr size_t kMaxLag = kRate / 27; /* lowest contrabass string */
    constexpr size_t kMinLag = kRate / 4200;
    Pitch out;
    if (from >= clip.frames()) return out;
    std::vector<float> x(kWindow + kMaxLag, 0.0f);
    const size_t n = std::min(x.size(), clip.frames() - from);
    for (size_t i = 0; i < n; ++i) x[i] = clip.data[(from + i) * 2] + clip.data[(from + i) * 2 + 1];

    std::vector<float> diff(kMaxLag, 1.0f);
    double running = 0;
    for (size_t lag = 1; lag < kMaxLag; ++lag) {
        float sum = 0;
        for (size_t i = 0; i < kWindow; ++i) {
            const float d = x[i] - x[i + lag];
            sum += d * d;
        }
        running += sum;
        diff[lag] = running > 0 ? (float)(sum * (double)lag / running) : 1.0f;
    }
    /* first clear dip, else the deepest one */
    size_t best = 0;
    for (size_t lag = kMinLag; lag + 1 < kMaxLag; ++lag) {
        if (diff[lag] < 0.12f) {
            while (lag + 1 < kMaxLag && diff[lag + 1] < diff[lag]) ++lag;
            best = lag;
            break;
        }
        if (!best || diff[lag] < diff[best]) best = lag;
    }
    if (!best || best + 1 >= kMaxLag || diff[best] > 0.45f) return out;
    const float a = diff[best - 1], b = diff[best], c = diff[best + 1];
    const float bend = a - 2 * b + c;
    const float shift = std::fabs(bend) > 1e-9f ? 0.5f * (a - c) / bend : 0.0f;
    out.hz = (float)kRate / ((float)best + clampf(shift, -1.0f, 1.0f));
    out.confidence = clampf(1.0f - b, 0.0f, 1.0f);
    return out;
}

} // namespace aul::studio
