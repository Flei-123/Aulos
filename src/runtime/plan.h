// SPDX-License-Identifier: MPL-2.0
// Turns one event into the voices it starts: switch case, layers, chain steps,
// variant, random volume and pitch, delay and start point.
#ifndef AUL_RUNTIME_PLAN_H
#define AUL_RUNTIME_PLAN_H

#include "system.h"

#include <vector>

namespace aul {

struct Step {
    int      eventId = 0; /* always a sample event */
    int      sourceId = 0; /* sample or stream source */
    float    volume = 1.0f, pitch = 1.0f;
    uint32_t delayFrames = 0;
    double   cursor = 0.0;
};

struct SwitchChoice {
    const char *group = nullptr;
    const char *value = nullptr;
};

/* Caller holds allocMutex. False when a switch has no case to play. */
bool buildPlan(aul_system *sys, int eventId, const SwitchChoice &choice, std::vector<Step> &out);

} // namespace aul

#endif
