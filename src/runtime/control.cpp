// SPDX-License-Identifier: MPL-2.0
// Listener, bus faders and introspection.
#include "system.h"

#include <cmath>

namespace {

aul::Bus *busNamed(aul_system *sys, const char *name) {
    if (!sys || !name) return nullptr;
    int id = sys->mix.find(name);
    return id < 0 ? nullptr : sys->mix.buses[(size_t)id].get();
}

} // namespace

extern "C" void aul_set_listener(aul_system *sys, aul_vec3 position, aul_vec3 forward,
                                 aul_vec3 up, aul_vec3 velocity) {
    if (!sys) return;
    auto store = [](std::atomic<float> &slot, float v) {
        if (std::isfinite(v)) slot.store(v, std::memory_order_relaxed);
    };
    store(sys->lx, position.x); store(sys->ly, position.y); store(sys->lz, position.z);
    store(sys->fx, forward.x);  store(sys->fy, forward.y);  store(sys->fz, forward.z);
    store(sys->ux, up.x);       store(sys->uy, up.y);       store(sys->uz, up.z);
    store(sys->lvx, velocity.x); store(sys->lvy, velocity.y); store(sys->lvz, velocity.z);
}

extern "C" void aul_set_bus_volume(aul_system *sys, const char *busName, float volume) {
    aul::Bus *bus = busNamed(sys, busName);
    if (!bus || !std::isfinite(volume)) return;
    bus->targetVolume.store(volume < 0.0f ? 0.0f : volume, std::memory_order_relaxed);
}

extern "C" float aul_get_bus_volume(aul_system *sys, const char *busName) {
    aul::Bus *bus = busNamed(sys, busName);
    return bus ? bus->targetVolume.load(std::memory_order_relaxed) : 0.0f;
}

extern "C" void aul_set_bus_mute(aul_system *sys, const char *busName, int muted) {
    if (aul::Bus *bus = busNamed(sys, busName))
        bus->muted.store(muted ? 1 : 0, std::memory_order_relaxed);
}

extern "C" int aul_get_bus_mute(aul_system *sys, const char *busName) {
    aul::Bus *bus = busNamed(sys, busName);
    return bus && bus->muted.load(std::memory_order_relaxed) ? 1 : 0;
}

extern "C" int aul_ensure_bus(aul_system *sys, const char *busName, const char *parentName) {
    if (!sys || !busName || !busName[0]) return 0;
    aul::AudioPause pause(sys); /* the bus list may grow */
    int id = sys->mix.findOrCreate(busName);
    if (parentName && parentName[0] && sys->mix.buses[(size_t)id]->parent < 0)
        sys->mix.setParent(id, sys->mix.findOrCreate(parentName));
    sys->mix.rebuildOrder();
    return 1;
}

extern "C" float aul_bus_effective_volume(aul_system *sys, const char *busName) {
    aul::Bus *bus = busNamed(sys, busName);
    if (!bus || bus->muted.load(std::memory_order_relaxed)) return 0.0f;
    return bus->currentVolume;
}

extern "C" void aul_get_stats(aul_system *sys, aul_stats *out) {
    if (!sys || !out) return;
    out->active_voices    = sys->statActive.load(std::memory_order_relaxed);
    out->max_voices       = sys->maxVoices;
    out->started          = sys->statStarted.load(std::memory_order_relaxed);
    out->stolen           = sys->statStolen.load(std::memory_order_relaxed);
    out->dropped          = sys->statDropped.load(std::memory_order_relaxed);
    out->commands_dropped = sys->statCmdDropped.load(std::memory_order_relaxed);
    out->peak_left        = sys->statPeakL.load(std::memory_order_relaxed);
    out->peak_right       = sys->statPeakR.load(std::memory_order_relaxed);
}

extern "C" int aul_event_exists(aul_system *sys, const char *eventName) {
    if (!sys || !eventName) return 0;
    return sys->eventIndex.find(eventName) != sys->eventIndex.end() ? 1 : 0;
}
