// SPDX-License-Identifier: MPL-2.0
// Mix states: game threads switch them, the audio thread crossfades the buses.
#include "system.h"

#include <algorithm>
#include <cmath>

namespace aul {
namespace {

constexpr float kOpenHz = 22000.0f;

int findState(const aul_system *sys, const char *name) {
    for (size_t i = 0; i < sys->states.size(); ++i)
        if (sys->states[i].name == name) return (int)i;
    return -1;
}

void apply(aul_system *sys, const StateDef &state, float weight) {
    for (const BusState &change : state.buses) {
        Bus &bus = *sys->mix.buses[(size_t)change.bus];
        bus.stateGain *= 1.0f + weight * (change.volume - 1.0f);
        /* cutoffs are heard logarithmically, so the fade is done that way too */
        const float to = std::min(kOpenHz, std::max(20.0f, change.lowpassHz));
        bus.stateCutoff = std::min(bus.stateCutoff, kOpenHz * std::pow(to / kOpenHz, weight));
    }
}

} // namespace

void advanceStates(aul_system *sys, uint32_t frames) {
    if (sys->states.empty()) return;
    for (auto &bus : sys->mix.buses) {
        bus->stateGain = 1.0f;
        bus->stateCutoff = kOpenHz;
    }
    for (size_t i = 0; i < sys->states.size(); ++i) {
        StateMix &mix = sys->stateMix[i];
        if (mix.weight != mix.target) {
            mix.weight += mix.step * (float)frames;
            const bool passed = mix.step > 0.0f ? mix.weight >= mix.target : mix.weight <= mix.target;
            if (passed) mix.weight = mix.target;
        }
        if (mix.weight > 0.0f) apply(sys, sys->states[i], mix.weight);
    }
}

void stateCommand(aul_system *sys, const Command &cmd) {
    StateMix &mix = sys->stateMix[(size_t)cmd.a];
    mix.target = cmd.b ? 1.0f : 0.0f;
    if (cmd.f0 <= 0.0f) {
        mix.weight = mix.target;
        return;
    }
    mix.step = (mix.target - mix.weight) / (cmd.f0 * (float)sys->sampleRate);
}

} // namespace aul

extern "C" aul_result aul_set_state(aul_system *sys, const char *name, int active, float fadeSeconds) {
    if (!sys || !name || !std::isfinite(fadeSeconds)) return AUL_ERR_INVALID_ARG;
    const int id = aul::findState(sys, name);
    if (id < 0) return AUL_ERR_NOT_FOUND;
    aul::Command cmd;
    cmd.type = aul::CMD_STATE;
    cmd.a = id;
    cmd.b = active ? 1 : 0;
    cmd.f0 = fadeSeconds < 0.0f ? sys->states[(size_t)id].fade : fadeSeconds;
    sys->stateMix[(size_t)id].requested = active != 0;
    if (!sys->commands.push(cmd)) sys->statCmdDropped.fetch_add(1, std::memory_order_relaxed);
    return AUL_OK;
}

extern "C" int aul_state_active(aul_system *sys, const char *name) {
    if (!sys || !name) return 0;
    const int id = aul::findState(sys, name);
    return id >= 0 && sys->stateMix[(size_t)id].requested ? 1 : 0;
}
