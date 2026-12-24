// SPDX-License-Identifier: MPL-2.0
#include "bus_config.h"

#include <cmath>

namespace aul {
namespace {

fx::Context effectContext(aul_system *sys) {
    fx::Context context;
    context.sampleRate = sys->sampleRate;
    context.loadAudio = [sys](const std::string &path, std::vector<float> &data, uint32_t &channels) {
        std::vector<uint8_t> bytes;
        return sys->files.readAll(joinPath(sys->assetRoot, path), bytes) &&
               decodeAudio(bytes, sys->sampleRate, data, channels);
    };
    return context;
}

aul_result fail(aul_system *sys, const std::string &message) {
    sys->lastError = message;
    return AUL_ERR_PARSE;
}

/* Builds the whole chain first, so a bad entry leaves the old one untouched. */
aul_result setEffects(aul_system *sys, int busId, const auljson::Value &list) {
    if (!list.isArray()) return fail(sys, "effects must be an array");
    const fx::Context context = effectContext(sys);
    std::vector<std::unique_ptr<fx::Effect>> effects;
    std::vector<int> keys;
    for (const auljson::Value &spec : list.array) {
        std::string error;
        std::unique_ptr<fx::Effect> effect = fx::create(spec, context, error);
        if (!effect) return fail(sys, error);
        keys.push_back(effect->sidechain.empty() ? -1 : sys->mix.findOrCreate(effect->sidechain));
        effects.push_back(std::move(effect));
    }
    Bus &bus = *sys->mix.buses[(size_t)busId];
    bus.effects.swap(effects);
    bus.keys.swap(keys);
    if (sys->mix.rebuildOrder()) return AUL_OK;
    bus.effects.swap(effects);
    bus.keys.swap(keys);
    sys->mix.rebuildOrder();
    return fail(sys, "sidechain of bus \"" + bus.name + "\" creates a routing loop");
}

Send *findSend(Bus &bus, int target) {
    for (auto &send : bus.sends)
        if (send->target == target) return send.get();
    return nullptr;
}

aul_result addSend(aul_system *sys, int busId, int target, float level) {
    Bus &bus = *sys->mix.buses[(size_t)busId];
    Send *send = findSend(bus, target);
    if (!send) {
        bus.sends.emplace_back(new Send());
        send = bus.sends.back().get();
        send->target = target;
        send->current = level;
        if (busId == target || !sys->mix.rebuildOrder()) {
            bus.sends.pop_back();
            sys->mix.rebuildOrder();
            return fail(sys, "send from bus \"" + bus.name + "\" creates a routing loop");
        }
    }
    send->level.store(level < 0.0f ? 0.0f : level, std::memory_order_relaxed);
    return AUL_OK;
}

} // namespace

aul_result loadBusRouting(aul_system *sys, const auljson::Value &buses) {
    if (!sys->mix.rebuildOrder()) return fail(sys, "bus parents form a loop");
    for (const auljson::Value &entry : buses.array) {
        const std::string name = entry.memberString("name", "");
        if (name.empty()) continue;
        const int id = sys->mix.findOrCreate(name);
        if (const auljson::Value *sends = entry.find("sends")) {
            for (const auljson::Value &send : sends->array) {
                const std::string to = send.memberString("to", "");
                if (to.empty()) return fail(sys, "a send of bus \"" + name + "\" has no \"to\"");
                aul_result r = addSend(sys, id, sys->mix.findOrCreate(to),
                                       (float)send.memberNumber("level", 1.0));
                if (r != AUL_OK) return r;
            }
        }
        if (const auljson::Value *effects = entry.find("effects")) {
            aul_result r = setEffects(sys, id, *effects);
            if (r != AUL_OK) return r;
        }
    }
    sys->mix.rebuildOrder();
    return AUL_OK;
}

} // namespace aul

extern "C" aul_result aul_set_bus_effects(aul_system *sys, const char *busName, const char *json) {
    if (!sys || !busName || !json) return AUL_ERR_INVALID_ARG;
    auljson::Value list;
    std::string error;
    if (!auljson::parse(json, list, error)) return aul::fail(sys, "effects are not valid JSON: " + error);
    const int id = sys->mix.find(busName);
    if (id < 0) return AUL_ERR_NOT_FOUND;
    aul::AudioPause pause(sys);
    aul::processCommands(sys); /* queued changes belong to the old chain */
    return aul::setEffects(sys, id, list);
}

extern "C" aul_result aul_set_bus_send(aul_system *sys, const char *busName, const char *target,
                                       float level) {
    if (!sys || !busName || !target || !std::isfinite(level)) return AUL_ERR_INVALID_ARG;
    const int from = sys->mix.find(busName), to = sys->mix.find(target);
    if (from < 0 || to < 0) return AUL_ERR_NOT_FOUND;
    if (aul::Send *send = aul::findSend(*sys->mix.buses[(size_t)from], to)) {
        send->level.store(level < 0.0f ? 0.0f : level, std::memory_order_relaxed);
        return AUL_OK;
    }
    aul::AudioPause pause(sys);
    return aul::addSend(sys, from, to, level);
}

extern "C" aul_result aul_set_bus_effect_param(aul_system *sys, const char *busName, int effect,
                                               const char *param, float value) {
    if (!sys || !busName || !param || !std::isfinite(value)) return AUL_ERR_INVALID_ARG;
    const int id = sys->mix.find(busName);
    if (id < 0) return AUL_ERR_NOT_FOUND;
    const aul::Bus &bus = *sys->mix.buses[(size_t)id];
    if (effect < 0 || effect >= (int)bus.effects.size()) return AUL_ERR_NOT_FOUND;
    aul::Command cmd;
    cmd.type = aul::CMD_SET_EFFECT;
    cmd.slot = (uint32_t)id;
    cmd.a = effect;
    cmd.b = bus.effects[(size_t)effect]->paramIndex(param);
    cmd.f0 = value;
    if (cmd.b < 0) return AUL_ERR_NOT_FOUND;
    if (!sys->commands.push(cmd)) sys->statCmdDropped.fetch_add(1, std::memory_order_relaxed);
    return AUL_OK;
}
