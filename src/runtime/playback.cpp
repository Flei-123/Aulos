// SPDX-License-Identifier: MPL-2.0
// Game threads: starting and stopping events.
#include "plan.h"
#include "slots.h"

#include <algorithm>
#include <cmath>

using aul::Command;
using aul::EventDef;

namespace {

bool coolingDown(aul_system *sys, int eventId) {
    const EventDef &def = sys->events[(size_t)eventId];
    const aul::EventState &state = sys->eventState[(size_t)eventId];
    if (def.cooldown <= 0.0f || !state.started) return false;
    const uint64_t since = sys->frameClock.load(std::memory_order_relaxed) - state.lastStart;
    return (double)since < (double)def.cooldown * (double)sys->sampleRate;
}

Command startCommand(const aul_system *sys, const aul::Step &step, const aul_play_options &options) {
    Command cmd;
    cmd.type = aul::CMD_START;
    cmd.a = step.eventId;
    cmd.b = step.sourceId;
    cmd.f0 = step.volume;
    cmd.f1 = step.pitch;
    cmd.delayFrames = step.delayFrames;
    cmd.cursor = step.cursor;
    cmd.userVolume = options.volume > 0.0f ? options.volume : 1.0f;
    cmd.userPitch = options.pitch > 0.0f ? options.pitch : 1.0f;
    cmd.occlusion = aul::clampf(options.occlusion, 0.0f, 1.0f);
    if (options.spatial || sys->events[(size_t)step.eventId].spatial) {
        cmd.px = options.position.x;
        cmd.py = options.position.y;
        cmd.pz = options.position.z;
    }
    return cmd;
}

/* Puts one step into a slot; `group` is the handle of the first one. */
aul_play_status startStep(aul_system *sys, const aul::Step &step, int rootId,
                          const aul_play_options &options, aul_instance &group) {
    const EventDef &def = sys->events[(size_t)step.eventId];
    Command cmd = startCommand(sys, step, options);
    if (def.stream) {
        if (!sys->offline) sys->streams.startWorker();
        cmd.stream = sys->streams.open(sys->streamSources[(size_t)step.sourceId], def.loop, sys->sampleRate);
        if (cmd.stream < 0) return AUL_PLAY_NO_STREAM; /* every slot busy, or a bad file */
    }
    if (!aul::acquireSlot(sys, def.priority, group, cmd.slot)) {
        sys->streams.release(cmd.stream);
        return AUL_PLAY_NO_VOICE;
    }
    aul::VoiceShared &shared = sys->shared[cmd.slot];
    cmd.generation = (shared.generation.load(std::memory_order_relaxed) + 1) & 0xFFFFu;
    if (cmd.generation == 0) cmd.generation = 1;
    /* unknown bus name: documented fallback is the event's own bus */
    cmd.busOverride = (options.bus && options.bus[0]) ? sys->mix.find(options.bus) : -1;
    const aul_instance handle = group ? group : aul::makeHandle(cmd.slot, cmd.generation);

    shared.generation.store(cmd.generation, std::memory_order_relaxed);
    shared.eventPlusOne.store((uint32_t)step.eventId + 1, std::memory_order_relaxed);
    shared.rootPlusOne.store((uint32_t)rootId + 1, std::memory_order_relaxed);
    shared.group.store(handle, std::memory_order_relaxed);
    shared.priority.store((uint32_t)std::max(0, def.priority), std::memory_order_relaxed);
    shared.sequence.store(sys->sequenceCounter++, std::memory_order_relaxed);
    shared.active.store(1, std::memory_order_release);

    if (!aul::post(sys, cmd)) {
        sys->streams.release(cmd.stream);
        aul::releaseSlot(sys, cmd.slot);
        return AUL_PLAY_QUEUE_FULL;
    }
    group = handle;
    return AUL_PLAY_OK;
}

/* Caller holds allocMutex. */
aul_play_status startEvent(aul_system *sys, int eventId, const aul_play_options &options,
                           aul_instance &group) {
    if (coolingDown(sys, eventId)) return AUL_PLAY_COOLDOWN;
    std::vector<aul::Step> plan;
    const aul::SwitchChoice choice{options.switch_group, options.switch_value};
    if (!aul::buildPlan(sys, eventId, choice, plan)) return AUL_PLAY_NO_CASE;
    aul::enforceInstanceLimit(sys, eventId, sys->events[(size_t)eventId].maxInstances);

    aul_play_status status = AUL_PLAY_OK;
    for (const aul::Step &step : plan) {
        const aul_play_status one = startStep(sys, step, eventId, options, group);
        if (one != AUL_PLAY_OK) status = one;
    }
    if (group == AUL_INVALID_INSTANCE) return status;
    sys->eventState[(size_t)eventId].started = true;
    sys->eventState[(size_t)eventId].lastStart = sys->frameClock.load(std::memory_order_relaxed);
    sys->statStarted.fetch_add(1, std::memory_order_relaxed);
    return AUL_PLAY_OK;
}

aul_instance play(aul_system *sys, const char *name, bool spatial, aul_vec3 position, const char *bus) {
    aul_play_options options = {};
    options.spatial = spatial ? 1 : 0;
    options.position = position;
    options.bus = bus;
    return aul_play_ex(sys, name, &options, nullptr);
}

} // namespace

extern "C" aul_instance aul_play_ex(aul_system *sys, const char *eventName,
                                    const aul_play_options *options, aul_play_status *outStatus) {
    aul_play_status status = AUL_PLAY_UNKNOWN_EVENT;
    aul_instance group = AUL_INVALID_INSTANCE;
    if (sys && eventName) {
        std::lock_guard<std::mutex> lock(sys->allocMutex);
        auto it = sys->eventIndex.find(eventName);
        if (it != sys->eventIndex.end())
            status = startEvent(sys, it->second, options ? *options : aul_play_options(), group);
        if (status != AUL_PLAY_OK) {
            aul::reject(sys, eventName, status);
            sys->statDropped.fetch_add(1, std::memory_order_relaxed);
        }
    }
    if (outStatus) *outStatus = status;
    return group;
}

extern "C" aul_instance aul_play(aul_system *sys, const char *eventName) {
    return play(sys, eventName, false, aul_vec3{0, 0, 0}, nullptr);
}

extern "C" aul_instance aul_play_3d(aul_system *sys, const char *eventName, aul_vec3 position) {
    return play(sys, eventName, true, position, nullptr);
}

extern "C" aul_instance aul_play_on_bus(aul_system *sys, const char *eventName, const char *busName) {
    return play(sys, eventName, false, aul_vec3{0, 0, 0}, busName);
}

extern "C" aul_instance aul_play_3d_on_bus(aul_system *sys, const char *eventName,
                                           aul_vec3 position, const char *busName) {
    return play(sys, eventName, true, position, busName);
}

extern "C" void aul_stop(aul_system *sys, aul_instance inst, float fadeSeconds) {
    if (!sys) return;
    std::lock_guard<std::mutex> lock(sys->allocMutex);
    aul::forEachInGroup(sys, inst, [&](uint32_t slot, uint32_t generation) {
        Command cmd;
        cmd.type = aul::CMD_STOP;
        cmd.slot = slot;
        cmd.generation = generation;
        cmd.f0 = fadeSeconds > 0.0f ? fadeSeconds : 0.0f;
        aul::post(sys, cmd);
    });
}

extern "C" void aul_stop_all(aul_system *sys, float fadeSeconds) {
    if (!sys) return;
    Command cmd;
    cmd.type = aul::CMD_STOP_ALL;
    cmd.f0 = fadeSeconds > 0.0f ? fadeSeconds : 0.0f;
    aul::post(sys, cmd);
}

extern "C" int aul_is_playing(aul_system *sys, aul_instance inst) {
    if (!sys) return 0;
    std::lock_guard<std::mutex> lock(sys->allocMutex);
    int playing = 0;
    aul::forEachInGroup(sys, inst, [&](uint32_t, uint32_t) { playing = 1; });
    return playing;
}

extern "C" void aul_set_switch(aul_system *sys, const char *group, const char *value) {
    if (!sys || !group || !value) return;
    std::lock_guard<std::mutex> lock(sys->allocMutex);
    sys->switches[group] = value;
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
        aul::releaseSlot(sys, r.slot);
    }
}
