// SPDX-License-Identifier: MPL-2.0
// Song from notes and syllables.
#ifndef AUL_VOICE_SING_H
#define AUL_VOICE_SING_H

#include "segment.h"

namespace auljson { struct Value; }

namespace aul::voice {

/* spec: {"tempo": bpm, "notes": [["D5", beats, "Dai"], ["r", 1], ...]}
 * A syllable starting with '/' is taken as a transcription. */
bool songUtterance(const auljson::Value &spec, Language language, const Preset &preset, Utterance &out,
                   std::string &error);

/* "A4" = 440 Hz, "C#5", "Bb3"; 0 for anything else. */
float noteHz(const std::string &note);

} // namespace aul::voice

#endif
