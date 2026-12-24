// SPDX-License-Identifier: MPL-2.0
// Adaptive music: looping layers of one piece that play in lockstep and fade in
// and out on bar lines, plus stingers on top.
#ifndef AUL_MUSIC_MUSIC_H
#define AUL_MUSIC_MUSIC_H

#include <cstdint>
#include <string>
#include <vector>

struct aul_system;

namespace auljson { struct Value; }

namespace aul {

struct Command;

constexpr int kMaxMusicLayers = 8;

struct MusicLayer {
    int stream = 0;             /* stream source id */
    float from = 0.0f, to = 1.0f; /* audible for intensities in this range */
    float volume = 1.0f;
};

enum StingerQuantize { STINGER_NOW = 0, STINGER_BEAT, STINGER_BAR };

struct MusicStinger {
    std::string name;
    int sample = 0;
    int quantize = STINGER_BEAT;
    float volume = 1.0f;
};

struct MusicSet {
    std::string name;
    int bus = 0;
    double tempo = 120.0;
    int beatsPerBar = 4;
    double fadeBeats = 1.0;
    std::vector<MusicLayer> layers;
    std::vector<MusicStinger> stingers;
};

/* Owned by the audio thread; the game thread touches it only while the audio
 * thread is parked (start). */
struct MusicPlayer {
    int set = -1; /* -1: silent */
    int slot[kMaxMusicLayers] = {};
    float gain[kMaxMusicLayers] = {};
    float target[kMaxMusicLayers] = {};
    float step[kMaxMusicLayers] = {};
    /* frames a starved layer still has to skip to fall back into step */
    uint32_t debt[kMaxMusicLayers] = {};
    uint64_t frame = 0;
    uint32_t bar = 0, beat = 0; /* the next line to cross */
    float intensity = 0.0f;
    float pending = -1.0f;      /* requested intensity, < 0: none */
    int stingerWaiting = -1;
    int stinger = -1;
    uint64_t stingerFrame = 0;
    float fade = 1.0f, fadeStep = 0.0f;
};

/* bank loading, game thread with the audio thread parked */
bool loadMusicSets(aul_system *sys, const auljson::Value &list);

/* audio thread */
void musicCommand(aul_system *sys, const Command &command);
void renderMusic(aul_system *sys, uint32_t frames);

/* any thread that owns the player: releases its streams */
void silenceMusic(aul_system *sys);

} // namespace aul

#endif
