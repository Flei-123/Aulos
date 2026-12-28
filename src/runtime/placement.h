// SPDX-License-Identifier: MPL-2.0
// Audio thread: per block gains, pitch and filter cutoff of one voice.
#ifndef AUL_RUNTIME_PLACEMENT_H
#define AUL_RUNTIME_PLACEMENT_H

#include "system.h"

namespace aul {

struct Targets {
    float gainL, gainR;
    double pitch;
    float cutoff;
};

Targets voiceTargets(const aul_system *sys, const Voice &v, const EventDef &def, bool stereoSource);

} // namespace aul

#endif
