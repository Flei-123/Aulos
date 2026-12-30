// SPDX-License-Identifier: MPL-2.0
#ifndef AUL_RUNTIME_VOICE_H
#define AUL_RUNTIME_VOICE_H

#include "bank/bank_types.h"
#include "core/lowpass.h"
#include "core/math.h"

#include <atomic>
#include <cstdint>

namespace aul {

/* Written by game threads only, read by both. */
struct VoiceShared {
    std::atomic<uint32_t> generation{1};
    std::atomic<uint8_t>  active{0};
    std::atomic<uint32_t> eventPlusOne{0};
    std::atomic<uint32_t> priority{0};
    std::atomic<uint64_t> sequence{0};
    /* one play() may start several voices: they share the handle of the first
     * and are limited as instances of the event that was asked for */
    std::atomic<uint32_t> group{0};
    std::atomic<uint32_t> rootPlusOne{0};
};

/* Written by the audio thread for tools that ask what is playing. */
struct VoiceMonitor {
    std::atomic<float>   gain{0.0f};
    std::atomic<float>   pitch{1.0f};
    std::atomic<float>   lowpass{22000.0f};
    std::atomic<float>   occlusion{0.0f};
    std::atomic<int32_t> bus{0};
    std::atomic<uint8_t> delayed{0};
};

/* Owned by the audio thread. */
struct Voice {
    bool     playing    = false;
    uint32_t generation = 0;
    int      eventId    = -1;
    int      sampleId   = -1;
    int      stream     = -1; /* >= 0: reads from the stream pool instead */
    int      bus        = 0;

    double   cursor     = 0.0;
    float    basePitch  = 1.0f;
    float    baseVolume = 1.0f;
    float    userVolume = 1.0f;
    float    userPitch  = 1.0f;
    bool     loop       = false;
    bool     spatial    = false;

    Vec3     position;
    Vec3     velocity;

    float    paramValues[kMaxParams] = {0};

    float    fade      = 1.0f;
    float    fadeDelta = 0.0f;   /* per frame */
    bool     stopping  = false;

    float    gainL = 0.0f, gainR = 0.0f;
    bool     gainPrimed = false;

    bool     paused = false;     /* fades out over one block, then stands still */
    bool     parked = false;     /* paused and faded out */

    uint32_t delayFrames = 0; /* silent until this has passed */
    float    occlusion = 0.0f, occlusionTarget = 0.0f;

    LowPassState filter;
};

} // namespace aul

#endif
