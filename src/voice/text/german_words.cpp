// SPDX-License-Identifier: MPL-2.0
// Words the German spelling rules get wrong: mostly short function words.
#include "german_words.h"

#include <map>

namespace aul::voice {

const char *germanException(const std::string &word) {
    static const std::map<std::string, const char *> words = {
        {"der", "d 'e: 6"},     {"die", "d 'i:"},       {"das", "d 'a s"},      {"des", "d 'E s"},
        {"dem", "d 'e: m"},     {"den", "d 'e: n"},     {"und", "'U n t"},      {"ist", "'I s t"},
        {"mit", "m 'I t"},      {"an", "'a n"},         {"in", "'I n"},         {"im", "'I m"},
        {"am", "'a m"},         {"um", "'U m"},         {"man", "m 'a n"},      {"was", "v 'a s"},
        {"es", "'E s"},         {"bis", "b 'I s"},      {"von", "f 'O n"},      {"vom", "f 'O m"},
        {"hin", "h 'I n"},      {"weg", "v 'E k"},      {"ob", "'O p"},         {"ab", "'a p"},
        {"wer", "v 'e: 6"},     {"wir", "v 'i: 6"},     {"mir", "m 'i: 6"},     {"dir", "d 'i: 6"},
        {"er", "'e: 6"},        {"vor", "f 'o: 6"},     {"für", "f 'y: 6"},     {"nur", "n 'u: 6"},
        {"hier", "h 'i: 6"},    {"sehr", "z 'e: 6"},    {"nach", "n 'a: x"},    {"hoch", "h 'o: x"},
        {"buch", "b 'u: x"},    {"vater", "f 'a: t 6"}, {"viel", "f 'i: l"},    {"vier", "f 'i: 6"},
        {"erde", "'e: 6 d @"},  {"erst", "'e: 6 s t"},  {"werden", "v 'e: 6 d @ n"},
        {"pferd", "p f 'e: 6 t"}, {"mond", "m 'o: n t"}, {"obst", "'o: p s t"},  {"zum", "t s 'U m"},
        {"zur", "t s 'u: 6"},    {"bin", "b 'I n"},      {"hat", "h 'a t"},      {"ich", "'I C"},
        {"euch", "'OY C"},      {"oder", "'o: d 6"},    {"aber", "'a: b 6"},    {"über", "'y: b 6"},
        {"ihr", "'i: 6"},       {"ihn", "'i: n"},       {"ihm", "'i: m"},       {"uhr", "'u: 6"},
        {"wochen", "v 'O x @ n"}, {"sprache", "S p R 'a: x @"}, {"nächste", "n 'E: C s t @"},
    };
    auto it = words.find(word);
    return it == words.end() ? nullptr : it->second;
}

} // namespace aul::voice
