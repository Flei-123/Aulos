// SPDX-License-Identifier: MPL-2.0
// A voice: which generator, how high, how fast, and what is done to it after.
#ifndef AUL_VOICE_PRESET_H
#define AUL_VOICE_PRESET_H

#include "generator.h"

#include <string>

namespace auljson { struct Value; }

namespace aul::voice {

enum class Effect { None, Robot, Speaker, Gibber };

struct Preset {
    std::string generator = "formant";
    float pitch = 115.0f;       /* Hz                                     */
    float range = 1.0f;         /* of the spoken melody, 0 is a monotone  */
    float rate = 1.0f;          /* > 1 faster                             */
    float volume = 0.8f;        /* peak of the result                     */
    float vibratoRate = 5.5f;   /* Hz, song only                          */
    float vibratoDepth = 0.25f; /* semitones                              */
    Effect effect = Effect::None;
    Timbre timbre;
};

/* `voice` is the name of a built in one ("default", "1961", "robot",
 * "speaker", "gibber") or an object in the form of a voices/ file; an object
 * may name a built in one as "base". NULL means default. */
bool readPreset(const auljson::Value *voice, Preset &out, std::string &error);

} // namespace aul::voice

#endif
