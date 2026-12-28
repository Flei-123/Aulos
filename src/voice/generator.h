// SPDX-License-Identifier: MPL-2.0
// A sound generator turns control frames into samples.
#ifndef AUL_VOICE_GENERATOR_H
#define AUL_VOICE_GENERATOR_H

#include "frame.h"

#include <memory>
#include <string>

namespace aul::voice {

struct Timbre {
    float formantScale = 1.0f;  /* > 1: a smaller head          */
    float breath = 0.0f;        /* 0..1 noise in the voice      */
    float flutter = 0.15f;      /* 0..1 slow pitch unrest       */
};

class Generator {
public:
    virtual ~Generator() = default;
    /* Writes kFrameSamples samples. */
    virtual void render(const Frame &frame, float *out) = 0;
};

std::unique_ptr<Generator> makeFormantGenerator(const Timbre &timbre);
std::unique_ptr<Generator> makeTubeGenerator(const Timbre &timbre);
/* "formant" or "tube"; NULL for anything else. */
std::unique_ptr<Generator> makeGenerator(const std::string &name, const Timbre &timbre);

} // namespace aul::voice

#endif
