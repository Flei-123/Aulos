// SPDX-License-Identifier: MPL-2.0
// Answering "what is playing" and "why did that not start".
#include "system.h"

#include <cstdio>

extern "C" uint32_t aul_get_voices(aul_system *sys, aul_voice_info *out, uint32_t max) {
    if (!sys || !out) return 0;
    std::lock_guard<std::mutex> lock(sys->allocMutex);
    uint32_t count = 0;
    for (uint32_t i = 0; i < sys->maxVoices && count < max; ++i) {
        const aul::VoiceShared &shared = sys->shared[i];
        const uint32_t eventPlusOne = shared.eventPlusOne.load(std::memory_order_relaxed);
        if (shared.active.load(std::memory_order_acquire) == 0 || eventPlusOne == 0) continue;
        const aul::VoiceMonitor &monitor = sys->monitors[i];
        const aul::EventDef &def = sys->events[(size_t)eventPlusOne - 1];
        const int bus = monitor.bus.load(std::memory_order_relaxed);
        aul_voice_info &info = out[count++];
        info = aul_voice_info();
        info.instance = shared.group.load(std::memory_order_relaxed);
        std::snprintf(info.event, sizeof(info.event), "%s", def.name.c_str());
        std::snprintf(info.bus, sizeof(info.bus), "%s", sys->mix.buses[(size_t)bus]->name.c_str());
        info.volume = monitor.gain.load(std::memory_order_relaxed);
        info.pitch = monitor.pitch.load(std::memory_order_relaxed);
        info.lowpass_hz = monitor.lowpass.load(std::memory_order_relaxed);
        info.occlusion = monitor.occlusion.load(std::memory_order_relaxed);
        info.delayed = monitor.delayed.load(std::memory_order_relaxed);
        info.spatial = def.spatial ? 1 : 0;
        info.priority = shared.priority.load(std::memory_order_relaxed);
    }
    return count;
}

extern "C" uint32_t aul_get_rejections(aul_system *sys, aul_rejection *out, uint32_t max) {
    if (!sys || !out) return 0;
    std::lock_guard<std::mutex> lock(sys->allocMutex);
    const uint32_t total = (uint32_t)sys->rejections.size();
    const uint32_t count = total < max ? total : max;
    for (uint32_t i = 0; i < count; ++i) out[i] = sys->rejections[total - count + i];
    return count;
}

extern "C" const char *aul_play_status_name(aul_play_status status) {
    switch (status) {
        case AUL_PLAY_OK:             return "ok";
        case AUL_PLAY_UNKNOWN_EVENT:  return "unknown_event";
        case AUL_PLAY_COOLDOWN:       return "cooldown";
        case AUL_PLAY_NO_VOICE:       return "no_free_voice";
        case AUL_PLAY_NO_STREAM:      return "stream_unavailable";
        case AUL_PLAY_NO_CASE:        return "no_switch_case";
        case AUL_PLAY_QUEUE_FULL:     return "queue_full";
        case AUL_PLAY_STOLEN:         return "stolen";
        case AUL_PLAY_INSTANCE_LIMIT: return "instance_limit";
    }
    return "unknown";
}
