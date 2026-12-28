// SPDX-License-Identifier: MPL-2.0
// Runtime bookkeeping of mix states and of event starts.
#ifndef AUL_RUNTIME_STATE_H
#define AUL_RUNTIME_STATE_H

#include <cstdint>

namespace aul {

struct StateMix {
    bool  requested = false;          /* game threads */
    float weight = 0.0f, target = 0.0f, step = 0.0f; /* audio thread, step per frame */
};

/* Guarded by allocMutex. */
struct EventState {
    int      lastVariant = -1;
    bool     started = false;
    uint64_t lastStart = 0; /* frame clock */
};

} // namespace aul

#endif
