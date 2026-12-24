// SPDX-License-Identifier: MPL-2.0
// Game threads: voice allocation, stealing and per voice control.
#include "system.h"

#include <algorithm>
#include <cmath>

using aul::Command;
using aul::EventDef;

namespace {

inline aul_instance makeHandle(uint32_t slot, uint32_t generation) {
    return (aul_instance)((slot + 1u) | (generation << 16));
}

/* A stale handle carries an old generation and so turns every call into a no-op. */
bool decodeHandle(aul_system *sys, aul_instance h, uint32_t &slot, uint32_t &generation) {
    if (h == AUL_INVALID_INSTANCE) return false;
    slot = (h & 0xFFFFu) - 1u;
    generation = h >> 16;
    if (slot >= sys->maxVoices) return false;
    return sys->shared[slot].generation.load(std::memory_order_acquire) == generation;
}

bool post(aul_system *sys, const Command &cmd) {
    if (sys->commands.push(cmd)) return true;
    sys->statCmdDropped.fetch_add(1, std::memory_order_relaxed);
    return false;
}

/* Caller holds allocMutex. */
void releaseSlot(aul_system *sys, uint32_t slot) {
    sys->shared[slot].active.store(0, std::memory_order_release);
    sys->shared[slot].eventPlusOne.store(0, std::memory_order_relaxed);
    sys->shared[slot].priority.store(0, std::memory_order_relaxed);
    sys->freeList.push_back(slot);
}

/* Picks a slot for a new voice; false when the sound is not worth playing.
 * Caller holds allocMutex. */
bool acquireSlot(aul_system *sys, int priority, uint32_t &outSlot) {
    if (!sys->freeList.empty()) {
        outSlot = sys->freeList.back();
        sys->freeList.pop_back();
        return true;
    }

    /* pool exhausted: steal the least important voice we outrank */
    int      bestSlot = -1;
    uint32_t bestPriority = 0;
    uint64_t bestSequence = 0;
    for (uint32_t i = 0; i < sys->maxVoices; ++i) {
        if (sys->shared[i].active.load(std::memory_order_relaxed) == 0) {
            bestSlot = (int)i;
            bestPriority = 0;
            break;
        }
        uint32_t p = sys->shared[i].priority.load(std::memory_order_relaxed);
        uint64_t s = sys->shared[i].sequence.load(std::memory_order_relaxed);
        if (bestSlot < 0 || p < bestPriority || (p == bestPriority && s < bestSequence)) {
            bestSlot = (int)i;
            bestPriority = p;
            bestSequence = s;
        }
    }
    if (bestSlot < 0) return false;
    if ((int)bestPriority > priority) return false; /* everything playing is louder news */

    sys->statStolen.fetch_add(1, std::memory_order_relaxed);
    outSlot = (uint32_t)bestSlot;
    return true;
}

/* Enforces max_instances by stopping the oldest voice of the same event.
 * Caller holds allocMutex. */
void enforceInstanceLimit(aul_system *sys, int eventId, int limit) {
    if (limit <= 0) return;
    for (;;) {
        int count = 0;
        int oldestSlot = -1;
        uint64_t oldestSequence = 0;
        for (uint32_t i = 0; i < sys->maxVoices; ++i) {
            if (sys->shared[i].active.load(std::memory_order_relaxed) == 0) continue;
            if ((int)sys->shared[i].eventPlusOne.load(std::memory_order_relaxed) != eventId + 1) continue;
            ++count;
            uint64_t s = sys->shared[i].sequence.load(std::memory_order_relaxed);
            if (oldestSlot < 0 || s < oldestSequence) {
                oldestSlot = (int)i;
                oldestSequence = s;
            }
        }
        if (count < limit || oldestSlot < 0) return;

        Command cmd;
        cmd.type = aul::CMD_STOP;
        cmd.slot = (uint32_t)oldestSlot;
        cmd.generation = sys->shared[oldestSlot].generation.load(std::memory_order_relaxed);
        post(sys, cmd);
        /* free the slot on our side immediately, the audio thread's reclaim
         * for this generation will simply be ignored */
        releaseSlot(sys, (uint32_t)oldestSlot);
    }
}

/* Fills the start command with the randomised sample, volume and pitch. */
Command startCommand(aul_system *sys, int eventId, const EventDef &def) {
    Command cmd;
    cmd.type = aul::CMD_START;
    cmd.a = eventId;
    cmd.b = def.samples[aul::nextRandom(sys->rngState) % def.samples.size()];
    if (def.stream) {
        if (!sys->offline) sys->streams.startWorker();
        cmd.stream = sys->streams.open(sys->streamSources[(size_t)cmd.b], def.loop, sys->sampleRate);
    }
    float volume = def.volume * (1.0f + def.volumeRandom * aul::randomBipolar(sys->rngState));
    float pitch  = def.pitch  * (1.0f + def.pitchRandom  * aul::randomBipolar(sys->rngState));
    cmd.f0 = volume < 0.0f ? 0.0f : volume;
    cmd.f1 = pitch < 0.01f ? 0.01f : pitch;
    return cmd;
}

aul_instance startEvent(aul_system *sys, const char *eventName, bool spatial,
                        aul_vec3 position, const char *busName) {
    if (!sys || !eventName) return AUL_INVALID_INSTANCE;
    auto it = sys->eventIndex.find(eventName);
    if (it == sys->eventIndex.end()) return AUL_INVALID_INSTANCE;

    const int eventId = it->second;
    const EventDef &def = sys->events[(size_t)eventId];
    std::lock_guard<std::mutex> lock(sys->allocMutex);
    enforceInstanceLimit(sys, eventId, def.maxInstances);

    uint32_t slot = 0;
    if (!acquireSlot(sys, def.priority, slot)) {
        sys->statDropped.fetch_add(1, std::memory_order_relaxed);
        return AUL_INVALID_INSTANCE;
    }
    uint32_t generation = (sys->shared[slot].generation.load(std::memory_order_relaxed) + 1) & 0xFFFFu;
    if (generation == 0) generation = 1;

    Command cmd = startCommand(sys, eventId, def);
    if (def.stream && cmd.stream < 0) { /* every stream slot busy, or a bad file */
        if (!sys->shared[slot].active.load(std::memory_order_relaxed)) sys->freeList.push_back(slot);
        sys->statDropped.fetch_add(1, std::memory_order_relaxed);
        return AUL_INVALID_INSTANCE;
    }
    cmd.slot = slot;
    cmd.generation = generation;
    /* unknown bus name: documented fallback is the event's own bus */
    cmd.busOverride = (busName && busName[0]) ? sys->mix.find(busName) : -1;
    if (spatial || def.spatial) {
        cmd.px = position.x;
        cmd.py = position.y;
        cmd.pz = position.z;
    }

    aul::VoiceShared &shared = sys->shared[slot];
    shared.generation.store(generation, std::memory_order_relaxed);
    shared.eventPlusOne.store((uint32_t)eventId + 1, std::memory_order_relaxed);
    shared.priority.store((uint32_t)std::max(0, def.priority), std::memory_order_relaxed);
    shared.sequence.store(sys->sequenceCounter++, std::memory_order_relaxed);
    shared.active.store(1, std::memory_order_release);

    if (!post(sys, cmd)) {
        sys->streams.release(cmd.stream);
        releaseSlot(sys, slot);
        return AUL_INVALID_INSTANCE;
    }
    sys->statStarted.fetch_add(1, std::memory_order_relaxed);
    return makeHandle(slot, generation);
}

/* Command for a live voice; false when the handle is stale. */
bool voiceCommand(aul_system *sys, aul_instance inst, uint32_t type, Command &cmd) {
    uint32_t slot, generation;
    if (!sys || !decodeHandle(sys, inst, slot, generation)) return false;
    cmd.type = type;
    cmd.slot = slot;
    cmd.generation = generation;
    return true;
}

bool finite(aul_vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

} // namespace

extern "C" aul_instance aul_play(aul_system *sys, const char *eventName) {
    return startEvent(sys, eventName, false, aul_vec3{0, 0, 0}, nullptr);
}

extern "C" aul_instance aul_play_3d(aul_system *sys, const char *eventName, aul_vec3 position) {
    return startEvent(sys, eventName, true, position, nullptr);
}

extern "C" aul_instance aul_play_on_bus(aul_system *sys, const char *eventName, const char *busName) {
    return startEvent(sys, eventName, false, aul_vec3{0, 0, 0}, busName);
}

extern "C" aul_instance aul_play_3d_on_bus(aul_system *sys, const char *eventName,
                                           aul_vec3 position, const char *busName) {
    return startEvent(sys, eventName, true, position, busName);
}

extern "C" void aul_stop(aul_system *sys, aul_instance inst, float fadeSeconds) {
    Command cmd;
    if (!voiceCommand(sys, inst, aul::CMD_STOP, cmd)) return;
    cmd.f0 = fadeSeconds > 0.0f ? fadeSeconds : 0.0f;
    post(sys, cmd);
}

extern "C" void aul_stop_all(aul_system *sys, float fadeSeconds) {
    if (!sys) return;
    Command cmd;
    cmd.type = aul::CMD_STOP_ALL;
    cmd.f0 = fadeSeconds > 0.0f ? fadeSeconds : 0.0f;
    post(sys, cmd);
}

extern "C" int aul_is_playing(aul_system *sys, aul_instance inst) {
    uint32_t slot, generation;
    if (!sys || !decodeHandle(sys, inst, slot, generation)) return 0;
    return sys->shared[slot].active.load(std::memory_order_acquire) ? 1 : 0;
}

extern "C" void aul_set_position(aul_system *sys, aul_instance inst, aul_vec3 position, aul_vec3 velocity) {
    Command cmd;
    if (!finite(position) || !finite(velocity) || !voiceCommand(sys, inst, aul::CMD_SET_POSITION, cmd)) return;
    cmd.px = position.x; cmd.py = position.y; cmd.pz = position.z;
    cmd.vx = velocity.x; cmd.vy = velocity.y; cmd.vz = velocity.z;
    post(sys, cmd);
}

extern "C" void aul_set_volume(aul_system *sys, aul_instance inst, float volume) {
    Command cmd;
    if (!std::isfinite(volume) || !voiceCommand(sys, inst, aul::CMD_SET_VOLUME, cmd)) return;
    cmd.f0 = volume < 0.0f ? 0.0f : volume;
    post(sys, cmd);
}

extern "C" void aul_set_pitch(aul_system *sys, aul_instance inst, float pitch) {
    Command cmd;
    if (!std::isfinite(pitch) || !voiceCommand(sys, inst, aul::CMD_SET_PITCH, cmd)) return;
    cmd.f0 = pitch < 0.01f ? 0.01f : pitch;
    post(sys, cmd);
}

extern "C" void aul_set_parameter(aul_system *sys, aul_instance inst, const char *name, float value) {
    Command cmd;
    if (!name || !std::isfinite(value) || !voiceCommand(sys, inst, aul::CMD_SET_PARAM, cmd)) return;

    uint32_t eventPlusOne = sys->shared[cmd.slot].eventPlusOne.load(std::memory_order_relaxed);
    if (eventPlusOne == 0) return;
    const EventDef &def = sys->events[(size_t)(eventPlusOne - 1)];
    for (size_t i = 0; i < def.params.size(); ++i) {
        if (def.params[i].name != name) continue;
        cmd.a = (int32_t)i;
        cmd.f0 = value;
        post(sys, cmd);
        return;
    }
    /* unknown parameter names are not an error */
}

extern "C" void aul_update(aul_system *sys) {
    if (!sys) return;
    aul::Reclaim r;
    std::lock_guard<std::mutex> lock(sys->allocMutex);
    while (sys->reclaims.pop(r)) {
        if (r.slot >= sys->maxVoices) continue;
        aul::VoiceShared &slot = sys->shared[r.slot];
        if (slot.generation.load(std::memory_order_relaxed) != r.generation) continue; /* stolen */
        if (slot.active.load(std::memory_order_relaxed) == 0) continue;                /* already back */
        releaseSlot(sys, r.slot);
    }
}
