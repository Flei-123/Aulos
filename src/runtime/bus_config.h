// SPDX-License-Identifier: MPL-2.0
// Effects and sends of a bus, from a bank or from the API.
#ifndef AUL_RUNTIME_BUS_CONFIG_H
#define AUL_RUNTIME_BUS_CONFIG_H

#include "core/json.h"
#include "system.h"

namespace aul {

/* "effects" and "sends" of every entry of a bank's "buses" array. The caller
 * has parked the audio thread. */
aul_result loadBusRouting(aul_system *sys, const auljson::Value &buses);

} // namespace aul

#endif
