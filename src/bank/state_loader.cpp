// SPDX-License-Identifier: MPL-2.0
// The "states" entries of a bank: named mixes to fade in and out.
#include "keys.h"
#include "loaders.h"
#include "runtime/system.h"

namespace aul {
namespace {

aul_result parseState(aul_system *sys, const auljson::Value &entry, StateDef &state) {
    const std::string context = "state \"" + state.name + "\"";
    std::string error;
    if (!checkKeys(entry, {"name", "fade", "buses"}, context, error)) {
        sys->lastError = error;
        return AUL_ERR_PARSE;
    }
    state.fade = (float)entry.memberNumber("fade", 0.5);
    const auljson::Value *buses = entry.find("buses");
    if (!buses || !buses->isObject() || buses->object.empty()) {
        sys->lastError = context + " changes no bus";
        return AUL_ERR_PARSE;
    }
    for (const auto &member : buses->object) {
        const int bus = sys->mix.find(member.first);
        if (bus < 0) {
            sys->lastError = context + ": unknown bus \"" + member.first + "\"";
            return AUL_ERR_PARSE;
        }
        if (!checkKeys(member.second, {"volume", "lowpass"}, context + " bus \"" + member.first + "\"", error)) {
            sys->lastError = error;
            return AUL_ERR_PARSE;
        }
        state.buses.push_back({bus, (float)member.second.memberNumber("volume", 1.0),
                               (float)member.second.memberNumber("lowpass", 22000.0)});
    }
    return AUL_OK;
}

} // namespace

aul_result loadStates(aul_system *sys, const auljson::Value &list) {
    for (const auljson::Value &entry : list.array) {
        StateDef state;
        state.name = entry.memberString("name", "");
        if (state.name.empty()) {
            sys->lastError = "a state has no name";
            return AUL_ERR_PARSE;
        }
        aul_result result = parseState(sys, entry, state);
        if (result != AUL_OK) return result;
        sys->states.push_back(std::move(state));
    }
    sys->stateMix.assign(sys->states.size(), StateMix());
    return AUL_OK;
}

} // namespace aul
