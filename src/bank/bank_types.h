// SPDX-License-Identifier: MPL-2.0
// What a loaded bank looks like in memory.
#ifndef AUL_BANK_TYPES_H
#define AUL_BANK_TYPES_H

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace aul {

constexpr uint32_t kMaxParams = 8; /* parameters per event */

struct Sample {
    std::vector<float> data;
    uint64_t frames   = 0;
    uint32_t channels = 0;
};

enum ParamTarget { PARAM_VOLUME = 0, PARAM_PITCH = 1, PARAM_LOWPASS = 2 };

struct ParamMapping {
    std::string name;
    int target = PARAM_VOLUME;
    std::vector<std::pair<float, float>> curve; /* sorted by input */
    float defaultValue = 0.0f;
};

struct EventDef {
    std::string name;
    std::vector<int> samples;     /* sample ids, or stream source ids      */
    bool  stream        = false;  /* decode while playing, for long files  */
    int   bus           = 0;
    float volume        = 1.0f;
    float volumeRandom  = 0.0f;   /* +/- fraction, 0.15 -> 85%..115%        */
    float pitch         = 1.0f;
    float pitchRandom   = 0.0f;   /* +/- fraction                            */
    bool  loop          = false;
    int   priority      = 128;    /* higher survives                         */
    bool  spatial       = false;
    float minDistance   = 1.0f;
    float maxDistance   = 100.0f;
    int   rolloff       = 0;      /* 0 inverse, 1 linear                     */
    float rolloffFactor = 1.0f;
    float doppler       = 0.0f;
    int   maxInstances  = 0;      /* 0 = unlimited                           */
    float lowpassHz     = 22000.0f;
    std::vector<ParamMapping> params;
};

} // namespace aul

#endif
