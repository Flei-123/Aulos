// SPDX-License-Identifier: MPL-2.0
// From written text to words with their sounds. A transcription is SAMPA names
// separated by spaces, with ' before the stressed vowel: "h a l 'o:".
#ifndef AUL_VOICE_TEXT_H
#define AUL_VOICE_TEXT_H

#include <string>
#include <vector>

namespace aul::voice {

struct Word {
    std::string text;       /* as spoken, lower case                  */
    std::string phones;     /* transcription                          */
    char end = 0;           /* punctuation after it: . ? ! , or 0     */
};

enum class Language { German, English };

/* Splits text into words; numbers and common abbreviations are written out. */
std::vector<Word> splitWords(const std::string &text, Language language);
std::vector<Word> analyse(const std::string &text, Language language);
std::string numberWords(long long value, Language language);

std::string germanPhones(const std::string &word);
std::string englishPhones(const std::string &word);
/* Empty when the dictionary does not have the word. */
std::string dictionaryPhones(const std::string &word);

} // namespace aul::voice

#endif
