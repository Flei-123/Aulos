// SPDX-License-Identifier: MPL-2.0
// The timed sounds and pitch line of an utterance, before it becomes frames.
// Speech (prosody.cpp) and song (sing.cpp) both write one of these.
#ifndef AUL_VOICE_SEGMENT_H
#define AUL_VOICE_SEGMENT_H

#include "phones.h"
#include "preset.h"
#include "text/text.h"

#include <string>
#include <vector>

namespace aul::voice {

/* a stop is heard as silence, then a burst, then maybe breath */
enum class Part { Whole, Closure, Burst, Breath };

struct Segment {
    const Phone *phone;
    Part part;
    float ms;
    int word;           /* index into Utterance::words, -1 for pauses */
};

struct PitchPoint {
    float ms, hz;
};

struct Utterance {
    std::vector<Segment> segments;
    std::vector<PitchPoint> pitch;     /* ascending in time, joined by lines */
    std::vector<std::string> words;
    bool sung = false;
};

float totalMs(const std::vector<Segment> &segments);
/* Splits a sound into its parts and appends them; `ms` is the whole length. */
void addPhone(std::vector<Segment> &out, const Phone &phone, float ms, int word);

struct Sound {
    const Phone *phone;
    bool stressed;
};
std::vector<Sound> soundsOf(const std::string &transcription);

Utterance speechUtterance(const std::vector<Word> &words, const Preset &preset);

} // namespace aul::voice

#endif
