// SPDX-License-Identifier: MPL-2.0
// The parts of a bank, each with its own loader. Game thread, audio parked.
#ifndef AUL_BANK_LOADERS_H
#define AUL_BANK_LOADERS_H

#include "aulos.h"

#include <string>

namespace auljson { struct Value; }

namespace aul {

aul_result loadEvent(aul_system *sys, const auljson::Value &entry);
/* Decodes what loadEvent() would ask for one by one, on every core. */
void loadSamplesAhead(aul_system *sys, const auljson::Value &events);
/* Resolves the child names of switch, layer and chain events. */
aul_result linkEvents(aul_system *sys);
aul_result loadStates(aul_system *sys, const auljson::Value &list);

} // namespace aul

#endif
