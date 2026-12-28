// SPDX-License-Identifier: MPL-2.0
#ifndef AUL_VOICE_GERMAN_WORDS_H
#define AUL_VOICE_GERMAN_WORDS_H

#include <string>

namespace aul::voice {

/* The transcription of a word that does not follow the rules, else NULL. */
const char *germanException(const std::string &word);

} // namespace aul::voice

#endif
