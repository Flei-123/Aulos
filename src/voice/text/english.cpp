// SPDX-License-Identifier: MPL-2.0
// English: the dictionary first, rough spelling rules for what it lacks.
#include "text.h"

#include <cstring>

namespace aul::voice {
namespace {

struct Rule {
    const char *letters, *phones;
};
/* longest first; vowels carry no stress mark, the first one gets it */
const Rule kRules[] = {
    {"tion", "S @ n"}, {"igh", "aI"}, {"tch", "t S"}, {"ch", "t S"}, {"sh", "S"}, {"th", "T"},
    {"ph", "f"},       {"wh", "w"},   {"ck", "k"},    {"ng", "N"},   {"qu", "k w"}, {"ee", "i:"},
    {"ea", "i:"},      {"oo", "u:"},  {"ai", "eI"},   {"ay", "eI"},  {"oa", "oU"},  {"ow", "aU"},
    {"ou", "aU"},      {"oi", "OY"},  {"oy", "OY"},   {"er", "3:"},  {"ir", "3:"},  {"ur", "3:"},
    {"ar", "A r"},     {"or", "O r"}, {"a", "{"},     {"b", "b"},    {"c", "k"},    {"d", "d"},
    {"e", "E"},        {"f", "f"},    {"g", "g"},     {"h", "h"},    {"i", "I"},    {"j", "d Z"},
    {"k", "k"},        {"l", "l"},    {"m", "m"},     {"n", "n"},    {"o", "A"},    {"p", "p"},
    {"q", "k"},        {"r", "r"},    {"s", "s"},     {"t", "t"},    {"u", "V"},    {"v", "v"},
    {"w", "w"},        {"x", "k s"},  {"y", "i:"},    {"z", "z"},
};

bool vowelLetter(char c) { return c && std::strchr("aeiou", c); }

/* a final silent e names the vowel before the last consonant: "made", "bike" */
const char *named(char v) {
    return v == 'a' ? "eI" : v == 'i' ? "aI" : v == 'o' ? "oU" : v == 'u' ? "u:" : "i:";
}

std::string byRules(const std::string &w) {
    std::string out;
    const size_t n = w.size();
    const bool silentE = n > 3 && w[n - 1] == 'e' && !vowelLetter(w[n - 2]) && vowelLetter(w[n - 3]);
    bool stressed = false;
    for (size_t i = 0; i < (silentE ? n - 1 : n);) {
        std::string phones;
        size_t length = 1;
        if (silentE && i == n - 3) {
            phones = named(w[i]);
        } else {
            for (const Rule &r : kRules) {
                if (w.compare(i, std::strlen(r.letters), r.letters) != 0) continue;
                phones = r.phones;
                length = std::strlen(r.letters);
                break;
            }
        }
        i += length;
        if (length == 1 && i < n && w[i] == w[i - 1] && !vowelLetter(w[i])) ++i;
        if (phones.empty()) continue;
        const bool isVowel = std::strchr("aeiouAEIOUV{3@", phones[0]) != nullptr;
        if (isVowel && !stressed) {
            phones = "'" + phones;
            stressed = true;
        }
        out += (out.empty() ? "" : " ") + phones;
    }
    return out;
}

} // namespace

std::string englishPhones(const std::string &word) {
    const std::string known = dictionaryPhones(word);
    if (!known.empty()) return known;
    std::string plain;
    for (char c : word)
        if (c >= 'a' && c <= 'z') plain += c;
    return byRules(plain);
}

} // namespace aul::voice
