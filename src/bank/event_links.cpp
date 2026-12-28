// SPDX-License-Identifier: MPL-2.0
// Container events name other events, which may be declared after them.
#include "loaders.h"
#include "runtime/system.h"

namespace aul {
namespace {

constexpr int kMaxNesting = 8;

/* True when the event never ends on its own, so nothing can follow it. */
bool endless(const aul_system *sys, int id, int depth) {
    const EventDef &def = sys->events[(size_t)id];
    if (def.kind == EventKind::Samples) return def.loop || def.stream;
    for (int child : def.children)
        if (depth < kMaxNesting && endless(sys, child, depth + 1)) return true;
    return false;
}

bool tooDeep(const aul_system *sys, int id, int depth) {
    if (depth >= kMaxNesting) return true;
    for (int child : sys->events[(size_t)id].children)
        if (tooDeep(sys, child, depth + 1)) return true;
    return false;
}

} // namespace

aul_result linkEvents(aul_system *sys) {
    for (EventDef &def : sys->events) {
        def.children.clear();
        for (const std::string &name : def.childNames) {
            auto it = sys->eventIndex.find(name);
            if (it == sys->eventIndex.end()) {
                sys->lastError = "event \"" + def.name + "\": unknown event \"" + name + "\"";
                return AUL_ERR_PARSE;
            }
            def.children.push_back(it->second);
        }
    }
    for (size_t i = 0; i < sys->events.size(); ++i) {
        const EventDef &def = sys->events[i];
        if (tooDeep(sys, (int)i, 0)) {
            sys->lastError = "event \"" + def.name + "\": events nest in a circle or too deeply";
            return AUL_ERR_PARSE;
        }
        for (size_t c = 0; def.kind == EventKind::Chain && c + 1 < def.children.size(); ++c) {
            if (!endless(sys, def.children[c], 0)) continue;
            sys->lastError = "event \"" + def.name + "\": only the last step of a chain may loop or stream";
            return AUL_ERR_PARSE;
        }
    }
    return AUL_OK;
}

} // namespace aul
