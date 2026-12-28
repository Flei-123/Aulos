// SPDX-License-Identifier: MPL-2.0
#include "text.h"

namespace aul::voice {

std::vector<Word> analyse(const std::string &text, Language language) {
    std::vector<Word> words = splitWords(text, language);
    for (Word &w : words)
        w.phones = language == Language::German ? germanPhones(w.text) : englishPhones(w.text);
    return words;
}

} // namespace aul::voice
