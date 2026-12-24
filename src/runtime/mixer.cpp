// SPDX-License-Identifier: MPL-2.0
// Audio thread: one block from voices to the finished stereo output.
#include "system.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace aul {
namespace {

/* A single NaN would poison every filter downstream and stay there forever. */
bool silenceIfNotFinite(float *stereo, uint32_t frames) {
    for (uint32_t n = 0; n < frames * 2; ++n) {
        if (std::isfinite(stereo[n])) continue;
        std::memset(stereo, 0, sizeof(float) * (size_t)frames * 2);
        return true;
    }
    return false;
}

void renderBlock(aul_system *sys, float *out, uint32_t frames) {
    sys->mix.clearBuffers(frames);
    std::memset(out, 0, sizeof(float) * (size_t)frames * 2);

    uint32_t activeCount = 0;
    renderVoices(sys, frames, activeCount);

    bool poisoned = false;
    for (auto &bus : sys->mix.buses) poisoned |= silenceIfNotFinite(bus->buffer.data(), frames);
    sys->mix.foldDown(out, frames);
    sys->limiter.process(out, frames, sys->sampleRate);
    if (silenceIfNotFinite(out, frames)) {
        sys->limiter.gain = 1.0f;
        poisoned = true;
    }
    if (poisoned) sys->nonFiniteBlocks.fetch_add(1, std::memory_order_relaxed);

    float peakL = 0.0f, peakR = 0.0f;
    for (uint32_t n = 0; n < frames; ++n) {
        peakL = std::max(peakL, std::fabs(out[n * 2 + 0]));
        peakR = std::max(peakR, std::fabs(out[n * 2 + 1]));
    }
    sys->statPeakL.store(peakL, std::memory_order_relaxed);
    sys->statPeakR.store(peakR, std::memory_order_relaxed);
    sys->statActive.store(activeCount, std::memory_order_relaxed);
}

} // namespace
} // namespace aul

extern "C" void aul_render(aul_system *sys, float *out, uint32_t frameCount) {
    if (!sys || !out) return;
    aul::processCommands(sys);
    for (uint32_t done = 0; done < frameCount;) {
        uint32_t block = std::min(aul::kBlockFrames, frameCount - done);
        aul::renderBlock(sys, out + (size_t)done * 2, block);
        done += block;
    }
}
