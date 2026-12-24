// SPDX-License-Identifier: MPL-2.0
// Audio thread: keeps the layers in step, applies changes on bar lines and
// reports them.
#include "runtime/system.h"

#include <algorithm>
#include <cmath>

namespace aul {
namespace {

uint32_t audibleMask(const MusicSet &set, float intensity) {
    uint32_t mask = 0;
    for (size_t i = 0; i < set.layers.size(); ++i)
        if (intensity >= set.layers[i].from - 1e-5f && intensity <= set.layers[i].to + 1e-5f) mask |= 1u << i;
    return mask;
}

void report(aul_system *sys, const MusicSet &set, uint32_t bar, uint64_t frame) {
    aul_music_change change = {};
    change.bar = bar;
    change.layers = audibleMask(set, sys->music.intensity);
    change.intensity = sys->music.intensity;
    change.seconds = (double)frame / sys->sampleRate;
    sys->musicChanges.push(change); /* a full ring only loses history */
}

void applyIntensity(aul_system *sys, const MusicSet &set, double beatFrames) {
    MusicPlayer &p = sys->music;
    p.intensity = p.pending;
    p.pending = -1.0f;
    const uint32_t mask = audibleMask(set, p.intensity);
    const float ramp = (float)std::max(1.0, set.fadeBeats * beatFrames);
    for (size_t i = 0; i < set.layers.size(); ++i) {
        p.target[i] = (mask >> i & 1u) ? set.layers[i].volume : 0.0f;
        p.step[i] = (p.target[i] - p.gain[i]) / ramp;
    }
}

void startStinger(MusicPlayer &p) {
    p.stinger = p.stingerWaiting;
    p.stingerWaiting = -1;
    p.stingerFrame = 0;
}

/* what happens exactly on a beat or bar line */
void crossLines(aul_system *sys, const MusicSet &set, double beatFrames) {
    MusicPlayer &p = sys->music;
    if (p.frame != (uint64_t)std::llround(p.beat * beatFrames)) return;
    const bool barLine = p.beat % (uint32_t)set.beatsPerBar == 0;
    if (barLine) {
        if (p.pending >= 0) {
            applyIntensity(sys, set, beatFrames);
            report(sys, set, p.bar, p.frame);
        }
        ++p.bar;
    }
    if (p.stingerWaiting >= 0) {
        const int quantize = set.stingers[(size_t)p.stingerWaiting].quantize;
        if (quantize == STINGER_BEAT || (quantize == STINGER_BAR && barLine)) startStinger(p);
    }
    ++p.beat;
}

/* all layers advance one frame per output frame, so they never drift apart */
void mixLayers(aul_system *sys, const MusicSet &set, float *frame) {
    MusicPlayer &p = sys->music;
    StreamPool &pool = sys->streams;
    for (size_t i = 0; i < set.layers.size(); ++i) {
        if (p.step[i] != 0.0f) {
            p.gain[i] += p.step[i];
            if ((p.step[i] > 0) == (p.gain[i] >= p.target[i])) { p.gain[i] = p.target[i]; p.step[i] = 0.0f; }
        }
        const uint32_t ready = pool.available(p.slot[i]);
        if (ready <= p.debt[i]) {
            if (ready) pool.consume(p.slot[i], ready);
            p.debt[i] += 1 - ready;
            if (!pool.ended(p.slot[i])) pool.underruns.fetch_add(1, std::memory_order_relaxed);
            continue;
        }
        if (p.debt[i]) { pool.consume(p.slot[i], p.debt[i]); p.debt[i] = 0; }
        const float *source = pool.frame(p.slot[i], 0);
        frame[0] += source[0] * p.gain[i];
        frame[1] += source[1] * p.gain[i];
        pool.consume(p.slot[i], 1);
    }
}

void mixStinger(aul_system *sys, const MusicSet &set, float *frame) {
    MusicPlayer &p = sys->music;
    if (p.stinger < 0) return;
    const MusicStinger &stinger = set.stingers[(size_t)p.stinger];
    const Sample &sample = sys->samples[(size_t)stinger.sample];
    if (p.stingerFrame >= sample.frames) { p.stinger = -1; return; }
    const float *source = &sample.data[(size_t)p.stingerFrame * sample.channels];
    frame[0] += source[0] * stinger.volume;
    frame[1] += source[sample.channels > 1 ? 1 : 0] * stinger.volume;
    ++p.stingerFrame;
}

} // namespace

void silenceMusic(aul_system *sys) {
    MusicPlayer &p = sys->music;
    if (p.set < 0) return;
    for (size_t i = 0; i < sys->musicSets[(size_t)p.set].layers.size(); ++i) sys->streams.release(p.slot[i]);
    p = MusicPlayer();
}

void musicCommand(aul_system *sys, const Command &command) {
    MusicPlayer &p = sys->music;
    if (p.set < 0) return;
    const MusicSet &set = sys->musicSets[(size_t)p.set];
    if (command.type == CMD_MUSIC_INTENSITY) p.pending = command.f0;
    if (command.type == CMD_MUSIC_STINGER && command.a >= 0 && command.a < (int)set.stingers.size()) {
        p.stingerWaiting = command.a;
        if (set.stingers[(size_t)command.a].quantize == STINGER_NOW) startStinger(p);
    }
    if (command.type == CMD_MUSIC_STOP) {
        if (command.f0 <= 0) silenceMusic(sys);
        else p.fadeStep = 1.0f / (command.f0 * (float)sys->sampleRate);
    }
}

void renderMusic(aul_system *sys, uint32_t frames) {
    MusicPlayer &p = sys->music;
    if (p.set < 0) return;
    const MusicSet &set = sys->musicSets[(size_t)p.set];
    const double beatFrames = 60.0 / set.tempo * sys->sampleRate;
    float *out = sys->mix.buses[(size_t)set.bus]->buffer.data();
    for (uint32_t n = 0; n < frames; ++n) {
        crossLines(sys, set, beatFrames);
        float frame[2] = {0.0f, 0.0f};
        mixLayers(sys, set, frame);
        mixStinger(sys, set, frame);
        out[n * 2] += frame[0] * p.fade;
        out[n * 2 + 1] += frame[1] * p.fade;
        ++p.frame;
        if (p.fadeStep > 0.0f && (p.fade -= p.fadeStep) <= 0.0f) {
            silenceMusic(sys);
            return;
        }
    }
}

} // namespace aul
