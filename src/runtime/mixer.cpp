// SPDX-License-Identifier: MPL-2.0
// Audio thread: one block from voices to the finished stereo output.
#include "system.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace aul {
namespace {

void renderBlock(aul_system *sys, float *out, uint32_t frames) {
    advanceStates(sys, frames);
    sys->mix.clearBuffers(frames);
    std::memset(out, 0, sizeof(float) * (size_t)frames * 2);

    uint32_t activeCount = 0;
    renderVoices(sys, frames, activeCount);
    renderMusic(sys, frames);

    bool poisoned = !sys->mix.foldDown(out, frames, sys->sampleRate);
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

extern "C" void aul_limit(float *stereo, uint32_t frames, uint32_t sampleRate) {
    if (!stereo || !sampleRate) return;
    aul::MasterLimiter limiter;
    limiter.process(stereo, frames, sampleRate);
}

extern "C" void aul_render(aul_system *sys, float *out, uint32_t frameCount) {
    if (!sys || !out) return;
    aul::processCommands(sys);
    for (uint32_t done = 0; done < frameCount;) {
        uint32_t block = std::min(aul::kBlockFrames, frameCount - done);
        /* offline systems have no worker thread: decoding inline keeps the
         * render deterministic */
        if (sys->offline) sys->streams.service();
        aul::renderBlock(sys, out + (size_t)done * 2, block);
        sys->frameClock.fetch_add(block, std::memory_order_relaxed);
        done += block;
    }
}
