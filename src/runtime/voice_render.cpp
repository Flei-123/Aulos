// SPDX-License-Identifier: MPL-2.0
// Audio thread: mixing voices into their buses.
#include "placement.h"
#include "readers.h"

#include <cmath>

namespace aul {
namespace {

constexpr float kOcclusionSeconds = 0.12f; /* a door closing, not a switch */

void glideOcclusion(const aul_system *sys, Voice &v, uint32_t frames) {
    /* a voice that has not been heard yet starts where it belongs */
    if (!v.gainPrimed) {
        v.occlusion = v.occlusionTarget;
        return;
    }
    const float k = 1.0f - std::exp(-(float)frames / (kOcclusionSeconds * (float)sys->sampleRate));
    v.occlusion += k * (v.occlusionTarget - v.occlusion);
}

void report(VoiceMonitor &out, const Voice &v, const Targets &t) {
    out.gain.store(t.gainL > t.gainR ? t.gainL : t.gainR, std::memory_order_relaxed);
    out.pitch.store((float)t.pitch, std::memory_order_relaxed);
    out.lowpass.store(t.cutoff, std::memory_order_relaxed);
    out.occlusion.store(v.occlusion, std::memory_order_relaxed);
    out.bus.store(v.bus, std::memory_order_relaxed);
    out.delayed.store(v.delayFrames > 0 ? 1 : 0, std::memory_order_relaxed);
}

/* Returns true when the voice has finished. */
template <class Reader>
bool mixVoice(Voice &v, Reader reader, const Targets &t, const LowPass &filter, float *dst,
              uint32_t frames) {
    if (!v.gainPrimed) {
        v.gainL = t.gainL;
        v.gainR = t.gainR;
        v.gainPrimed = true;
    }
    const float stepL = (t.gainL - v.gainL) / (float)frames;
    const float stepR = (t.gainR - v.gainR) / (float)frames;

    /* locals: stores through dst could alias the voice and force reloads */
    float gainL = v.gainL, gainR = v.gainR;
    bool finished = true;
    for (uint32_t n = 0; n < frames; ++n) {
        float left, right;
        if (!reader.read(v, left, right)) break;
        if (filter.active) filter.run(v.filter, reader.channels(), left, right);

        gainL += stepL;
        gainR += stepR;
        dst[n * 2 + 0] += left  * gainL;
        dst[n * 2 + 1] += right * gainR;
        reader.advance(v, t.pitch);

        if (v.fadeDelta != 0.0f) {
            v.fade += v.fadeDelta;
            if (v.stopping && v.fade <= 0.0f) {
                v.fade = 0.0f;
                break;
            }
            if (v.fade >= 1.0f) {
                v.fade = 1.0f;
                v.fadeDelta = 0.0f;
            }
        }
        if (n + 1 == frames) finished = false;
    }
    v.gainL = gainL;
    v.gainR = gainR;
    return finished;
}

/* Exactly silent, whatever the steps of the fade added up to. */
void park(Voice &v) {
    v.gainL = v.gainR = 0.0f;
    v.parked = true;
}

} // namespace

void endVoice(aul_system *sys, uint32_t slot, Voice &v) {
    v.playing = false;
    if (v.stream >= 0) sys->streams.release(v.stream);
    v.stream = -1;
    sys->reclaims.push(Reclaim{slot, v.generation});
}

void renderVoices(aul_system *sys, uint32_t frames, uint32_t &activeCount) {
    const double sampleRate = (double)sys->sampleRate;
    for (uint32_t i = 0; i < sys->maxVoices; ++i) {
        Voice &v = sys->voices[i];
        if (!v.playing) continue;
        ++activeCount;
        if (v.paused && (v.parked || !v.gainPrimed)) continue;

        const EventDef &def = sys->events[(size_t)v.eventId];
        glideOcclusion(sys, v, frames);
        const bool streamed = v.stream >= 0;
        const uint32_t channels = streamed ? sys->streams.channels(v.stream)
                                           : sys->samples[(size_t)v.sampleId].channels;
        Targets t = voiceTargets(sys, v, def, channels >= 2);
        if (v.paused) t.gainL = t.gainR = 0.0f;
        const LowPass filter(t.cutoff, sampleRate);
        report(sys->monitors[i], v, t);
        if (v.delayFrames >= frames) {
            v.delayFrames -= frames;
            continue;
        }
        const uint32_t skip = v.delayFrames; /* the voice begins inside this block */
        v.delayFrames = 0;
        float *dst = sys->mix.buses[(size_t)v.bus]->buffer.data() + (size_t)skip * 2;

        const bool finished =
            streamed ? mixVoice(v, StreamReader{sys->streams, v.stream}, t, filter, dst, frames - skip)
                     : mixVoice(v, SampleReader{sys->samples[(size_t)v.sampleId], v.loop}, t, filter,
                                dst, frames - skip);
        if (finished) endVoice(sys, i, v);
        else if (v.paused) park(v);
    }
}

} // namespace aul
