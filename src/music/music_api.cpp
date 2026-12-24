// SPDX-License-Identifier: MPL-2.0
// The aul_music_* functions: game threads.
#include "runtime/system.h"

#include <algorithm>

namespace {

int setNamed(const aul_system *sys, const char *name) {
    for (size_t i = 0; sys && name && i < sys->musicSets.size(); ++i)
        if (sys->musicSets[i].name == name) return (int)i;
    return -1;
}

void send(aul_system *sys, uint32_t type, float value, int index) {
    aul::Command command;
    command.type = type;
    command.f0 = value;
    command.a = index;
    if (!sys->commands.push(command)) sys->statCmdDropped.fetch_add(1, std::memory_order_relaxed);
}

float unit(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

/* opens every layer stream; on failure the ones already open are given back */
bool openLayers(aul_system *sys, const aul::MusicSet &set, aul::MusicPlayer &player) {
    if (!sys->offline) sys->streams.startWorker();
    for (size_t i = 0; i < set.layers.size(); ++i) {
        player.slot[i] = sys->streams.open(sys->streamSources[(size_t)set.layers[i].stream], true,
                                           sys->sampleRate);
        if (player.slot[i] >= 0) continue;
        for (size_t k = 0; k < i; ++k) sys->streams.release(player.slot[k]);
        sys->lastError = "music \"" + set.name + "\": no stream slot for a layer";
        return false;
    }
    return true;
}

} // namespace

extern "C" int aul_music_exists(aul_system *sys, const char *name) { return setNamed(sys, name) >= 0 ? 1 : 0; }

extern "C" aul_result aul_music_start(aul_system *sys, const char *name, float intensity) {
    const int index = setNamed(sys, name);
    if (index < 0) return sys ? AUL_ERR_NOT_FOUND : AUL_ERR_INVALID_ARG;
    aul::AudioPause pause(sys); /* the player is rewritten as a whole */
    aul::silenceMusic(sys);
    sys->streams.service(); /* frees the slots just released */
    const aul::MusicSet &set = sys->musicSets[(size_t)index];
    aul::MusicPlayer player;
    if (!openLayers(sys, set, player)) return AUL_ERR_FILE;
    player.set = index;
    player.intensity = unit(intensity);
    for (size_t i = 0; i < set.layers.size(); ++i) {
        const aul::MusicLayer &l = set.layers[i];
        const bool audible = player.intensity >= l.from - 1e-5f && player.intensity <= l.to + 1e-5f;
        player.gain[i] = player.target[i] = audible ? l.volume : 0.0f;
    }
    sys->music = player;
    sys->musicCurrent = index;
    return AUL_OK;
}

extern "C" void aul_music_set_intensity(aul_system *sys, float intensity) {
    if (sys) send(sys, aul::CMD_MUSIC_INTENSITY, unit(intensity), 0);
}

extern "C" int aul_music_stinger(aul_system *sys, const char *name) {
    if (!sys || !name || sys->musicCurrent < 0) return 0;
    const aul::MusicSet &set = sys->musicSets[(size_t)sys->musicCurrent];
    for (size_t i = 0; i < set.stingers.size(); ++i) {
        if (set.stingers[i].name != name) continue;
        send(sys, aul::CMD_MUSIC_STINGER, 0.0f, (int)i);
        return 1;
    }
    return 0;
}

extern "C" void aul_music_stop(aul_system *sys, float fadeSeconds) {
    if (sys) send(sys, aul::CMD_MUSIC_STOP, fadeSeconds, 0);
}

extern "C" int aul_music_poll(aul_system *sys, aul_music_change *out) {
    return sys && out && sys->musicChanges.pop(*out) ? 1 : 0;
}
