// SPDX-License-Identifier: MPL-2.0
// Sounds handed over as samples at run time, without pausing the device.
#include "system.h"

#include <algorithm>

namespace {

std::vector<float> resampled(const float *mono, uint32_t frames, uint32_t from, uint32_t to) {
    if (from == to) return std::vector<float>(mono, mono + frames);
    const uint64_t count = (uint64_t)frames * to / from;
    std::vector<float> out((size_t)count);
    for (uint64_t i = 0; i < count; ++i) {
        const double at = (double)i * from / to;
        const uint32_t a = (uint32_t)at, b = std::min(a + 1, frames - 1);
        out[(size_t)i] = mono[a] + (mono[b] - mono[a]) * (float)(at - a);
    }
    return out;
}

/* Both tables stay inside their reserved capacity, see reserveAddedSounds. */
bool hasRoom(const aul_system *sys) {
    return sys->samples.size() < sys->samples.capacity() && sys->events.size() < sys->events.capacity();
}

} // namespace

namespace aul {

void reserveAddedSounds(aul_system *sys) {
    sys->samples.reserve(sys->samples.size() + AUL_MAX_ADDED_SOUNDS);
    sys->events.reserve(sys->events.size() + AUL_MAX_ADDED_SOUNDS);
}

} // namespace aul

extern "C" aul_result aul_add_sound(aul_system *sys, const char *name, const float *mono,
                                    uint32_t frames, uint32_t sample_rate, const char *bus) {
    if (!sys || !name || !name[0] || !mono || !frames || !sample_rate) return AUL_ERR_INVALID_ARG;
    std::lock_guard<std::mutex> lock(sys->allocMutex);
    if (sys->eventIndex.count(name)) return AUL_OK;
    if (!hasRoom(sys)) {
        sys->lastError = "no room for another added sound";
        return AUL_ERR_OUT_OF_MEMORY;
    }
    aul::Sample sample;
    sample.data = resampled(mono, frames, sample_rate, sys->sampleRate);
    sample.channels = 1;
    sample.frames = sample.data.size();

    aul::EventDef def;
    def.name = name;
    def.bus = std::max(0, bus ? sys->mix.find(bus) : 0);
    def.samples.push_back((int)sys->samples.size());

    sys->samples.push_back(std::move(sample));
    sys->eventIndex[name] = (int)sys->events.size();
    sys->events.push_back(std::move(def));
    sys->eventState.emplace_back();
    return AUL_OK;
}
