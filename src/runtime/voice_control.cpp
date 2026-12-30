// SPDX-License-Identifier: MPL-2.0
// Game threads: changing sounds that are playing.
#include "slots.h"

#include <cmath>

using aul::Command;

namespace {

bool finite(aul_vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

/* Posts a copy of `cmd` to every voice the handle stands for. A stale handle
 * stands for none, which turns every call into a no-op. */
void send(aul_system *sys, aul_instance inst, Command cmd) {
    std::lock_guard<std::mutex> lock(sys->allocMutex);
    aul::forEachInGroup(sys, inst, [&](uint32_t slot, uint32_t generation) {
        cmd.slot = slot;
        cmd.generation = generation;
        aul::post(sys, cmd);
    });
}

void sendValue(aul_system *sys, aul_instance inst, aul::CmdType type, float value) {
    if (!sys || !std::isfinite(value)) return;
    Command cmd;
    cmd.type = type;
    cmd.f0 = value;
    send(sys, inst, cmd);
}

} // namespace

extern "C" void aul_set_position(aul_system *sys, aul_instance inst, aul_vec3 position, aul_vec3 velocity) {
    if (!sys || !finite(position) || !finite(velocity)) return;
    Command cmd;
    cmd.type = aul::CMD_SET_POSITION;
    cmd.px = position.x; cmd.py = position.y; cmd.pz = position.z;
    cmd.vx = velocity.x; cmd.vy = velocity.y; cmd.vz = velocity.z;
    send(sys, inst, cmd);
}

extern "C" void aul_set_volume(aul_system *sys, aul_instance inst, float volume) {
    sendValue(sys, inst, aul::CMD_SET_VOLUME, volume < 0.0f ? 0.0f : volume);
}

extern "C" void aul_set_pitch(aul_system *sys, aul_instance inst, float pitch) {
    sendValue(sys, inst, aul::CMD_SET_PITCH, pitch < 0.01f ? 0.01f : pitch);
}

extern "C" void aul_set_occlusion(aul_system *sys, aul_instance inst, float amount) {
    sendValue(sys, inst, aul::CMD_SET_OCCLUSION, aul::clampf(amount, 0.0f, 1.0f));
}

extern "C" int aul_set_parameter(aul_system *sys, aul_instance inst, const char *name, float value) {
    if (!sys || !name || !std::isfinite(value)) return 0;
    std::lock_guard<std::mutex> lock(sys->allocMutex);
    int found = 0;
    aul::forEachInGroup(sys, inst, [&](uint32_t slot, uint32_t generation) {
        const uint32_t eventPlusOne = sys->shared[slot].eventPlusOne.load(std::memory_order_relaxed);
        if (eventPlusOne == 0) return;
        const aul::EventDef &def = sys->events[(size_t)(eventPlusOne - 1)];
        for (size_t i = 0; i < def.params.size(); ++i) {
            if (def.params[i].name != name) continue;
            Command cmd;
            cmd.type = aul::CMD_SET_PARAM;
            cmd.slot = slot;
            cmd.generation = generation;
            cmd.a = (int32_t)i;
            cmd.f0 = value;
            aul::post(sys, cmd);
            found = 1;
        }
    });
    return found;
}

extern "C" aul_result aul_pause_voices(aul_system *sys, int paused, const char *exceptBus) {
    if (!sys) return AUL_ERR_INVALID_ARG;
    const int exempt = exceptBus ? sys->mix.find(exceptBus) : -1;
    if (exceptBus && exempt < 0) return AUL_ERR_NOT_FOUND;
    Command cmd;
    cmd.type = aul::CMD_PAUSE_VOICES;
    cmd.a = exempt;
    cmd.b = paused ? 1 : 0;
    std::lock_guard<std::mutex> lock(sys->allocMutex);
    aul::post(sys, cmd);
    return AUL_OK;
}
