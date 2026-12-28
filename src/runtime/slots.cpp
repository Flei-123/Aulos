// SPDX-License-Identifier: MPL-2.0
#include "slots.h"

#include <cstdio>

namespace aul {
namespace {

constexpr size_t kMaxRejections = 32;

const char *eventName(const aul_system *sys, uint32_t eventPlusOne) {
    return eventPlusOne ? sys->events[(size_t)eventPlusOne - 1].name.c_str() : "";
}

void stopSlot(aul_system *sys, uint32_t slot) {
    Command cmd;
    cmd.type = CMD_STOP;
    cmd.slot = slot;
    cmd.generation = sys->shared[slot].generation.load(std::memory_order_relaxed);
    post(sys, cmd);
    /* free the slot on our side immediately, the audio thread's reclaim
     * for this generation will simply be ignored */
    releaseSlot(sys, slot);
}

/* The oldest running instance of an event and how many there are. */
aul_instance oldestInstance(const aul_system *sys, int rootId, int &count) {
    aul_instance oldest = AUL_INVALID_INSTANCE;
    uint64_t oldestSequence = 0;
    count = 0;
    for (uint32_t i = 0; i < sys->maxVoices; ++i) {
        const VoiceShared &s = sys->shared[i];
        if (s.active.load(std::memory_order_relaxed) == 0) continue;
        if ((int)s.rootPlusOne.load(std::memory_order_relaxed) != rootId + 1) continue;
        bool counted = false; /* several voices of one play() are one instance */
        for (uint32_t j = 0; j < i && !counted; ++j)
            counted = sys->shared[j].active.load(std::memory_order_relaxed) != 0 &&
                      sys->shared[j].group.load(std::memory_order_relaxed) ==
                          s.group.load(std::memory_order_relaxed);
        if (!counted) ++count;
        const uint64_t sequence = s.sequence.load(std::memory_order_relaxed);
        if (oldest == AUL_INVALID_INSTANCE || sequence < oldestSequence) {
            oldest = s.group.load(std::memory_order_relaxed);
            oldestSequence = sequence;
        }
    }
    return oldest;
}

} // namespace

bool post(aul_system *sys, const Command &cmd) {
    if (sys->commands.push(cmd)) return true;
    sys->statCmdDropped.fetch_add(1, std::memory_order_relaxed);
    return false;
}

void releaseSlot(aul_system *sys, uint32_t slot) {
    sys->shared[slot].active.store(0, std::memory_order_release);
    sys->shared[slot].eventPlusOne.store(0, std::memory_order_relaxed);
    sys->shared[slot].priority.store(0, std::memory_order_relaxed);
    sys->freeList.push_back(slot);
}

bool acquireSlot(aul_system *sys, int priority, aul_instance group, uint32_t &outSlot) {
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
        const VoiceShared &s = sys->shared[i];
        if (s.active.load(std::memory_order_relaxed) == 0) {
            bestSlot = (int)i;
            bestPriority = 0;
            break;
        }
        if (group != AUL_INVALID_INSTANCE && s.group.load(std::memory_order_relaxed) == group) continue;
        const uint32_t p = s.priority.load(std::memory_order_relaxed);
        const uint64_t sequence = s.sequence.load(std::memory_order_relaxed);
        if (bestSlot < 0 || p < bestPriority || (p == bestPriority && sequence < bestSequence)) {
            bestSlot = (int)i;
            bestPriority = p;
            bestSequence = sequence;
        }
    }
    if (bestSlot < 0) return false;
    if ((int)bestPriority > priority) return false; /* everything playing is louder news */

    if (sys->shared[bestSlot].active.load(std::memory_order_relaxed)) {
        sys->statStolen.fetch_add(1, std::memory_order_relaxed);
        reject(sys, eventName(sys, sys->shared[bestSlot].eventPlusOne.load(std::memory_order_relaxed)),
               AUL_PLAY_STOLEN);
    }
    outSlot = (uint32_t)bestSlot;
    return true;
}

void enforceInstanceLimit(aul_system *sys, int rootId, int limit) {
    if (limit <= 0) return;
    for (;;) {
        int count = 0;
        const aul_instance oldest = oldestInstance(sys, rootId, count);
        if (count < limit || oldest == AUL_INVALID_INSTANCE) return;
        reject(sys, sys->events[(size_t)rootId].name.c_str(), AUL_PLAY_INSTANCE_LIMIT);
        forEachInGroup(sys, oldest, [sys](uint32_t slot, uint32_t) { stopSlot(sys, slot); });
    }
}

void reject(aul_system *sys, const char *event, aul_play_status reason) {
    aul_rejection entry = {};
    entry.seconds = (double)sys->frameClock.load(std::memory_order_relaxed) / (double)sys->sampleRate;
    std::snprintf(entry.event, sizeof(entry.event), "%s", event);
    entry.reason = reason;
    if (sys->rejections.size() >= kMaxRejections) sys->rejections.pop_front();
    sys->rejections.push_back(entry);
}

} // namespace aul
