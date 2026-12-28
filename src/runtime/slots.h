// SPDX-License-Identifier: MPL-2.0
// The voice pool as game threads see it. Every function here needs allocMutex.
#ifndef AUL_RUNTIME_SLOTS_H
#define AUL_RUNTIME_SLOTS_H

#include "system.h"

namespace aul {

inline aul_instance makeHandle(uint32_t slot, uint32_t generation) {
    return (aul_instance)((slot + 1u) | (generation << 16));
}

bool post(aul_system *sys, const Command &cmd);
void releaseSlot(aul_system *sys, uint32_t slot);
/* Takes a free slot or steals a less important voice. `group` is never stolen
 * from: a sound must not cut off its own earlier parts. */
bool acquireSlot(aul_system *sys, int priority, aul_instance group, uint32_t &outSlot);
/* Stops the oldest instances of an event until one more fits under `limit`. */
void enforceInstanceLimit(aul_system *sys, int rootId, int limit);
void reject(aul_system *sys, const char *event, aul_play_status reason);

/* Calls fn(slot, generation) for every live voice of one play(). */
template <class Fn>
void forEachInGroup(aul_system *sys, aul_instance group, Fn fn) {
    if (group == AUL_INVALID_INSTANCE) return;
    for (uint32_t i = 0; i < sys->maxVoices; ++i) {
        const VoiceShared &shared = sys->shared[i];
        if (shared.active.load(std::memory_order_acquire) == 0) continue;
        if (shared.group.load(std::memory_order_relaxed) != group) continue;
        fn(i, shared.generation.load(std::memory_order_relaxed));
    }
}

} // namespace aul

#endif
