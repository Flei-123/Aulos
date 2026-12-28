// SPDX-License-Identifier: MPL-2.0
// What happens to a voice after the mouth, and the babble of creatures.
#ifndef AUL_VOICE_EFFECTS_H
#define AUL_VOICE_EFFECTS_H

#include "preset.h"
#include "text/text.h"

#include <vector>

namespace aul::voice {

void applyEffect(Effect effect, std::vector<float> &samples);
/* Replaces every word's sounds by made up syllables, the same for the same word. */
void gibber(std::vector<Word> &words);

} // namespace aul::voice

#endif
