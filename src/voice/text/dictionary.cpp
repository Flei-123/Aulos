// SPDX-License-Identifier: MPL-2.0
// CMUdict (cut down, see THIRD_PARTY.md), packed by tools/gen_cmudict.py: one
// character per ARPAbet sound, '1' before the stressed vowel.
#include "text.h"

#include <algorithm>
#include <cstring>

namespace aul::voice {
namespace {

#include "cmudict_data.inc"

/* in the order of tools/gen_cmudict.py */
const char *const kSounds[] = {
    "A", "{", "V", "O", "aU", "aI", "b", "t S", "d", "D", "E", "3:", "eI", "f", "g", "h", "I", "i:",
    "d Z", "k", "l", "m", "n", "N", "oU", "OY", "p", "r", "s", "S", "t", "T", "U", "u:", "v", "w",
    "j", "z", "Z"};
constexpr char kFirstCode = '?';   /* 39 codes: ? @ A..Z [ \ ] ^ _ ` a..e */

std::string decode(const char *code) {
    std::string out;
    bool stress = false;
    for (; *code; ++code) {
        if (*code == '1') {
            stress = true;
            continue;
        }
        std::string phone = kSounds[*code - kFirstCode];
        /* an unstressed AH is the neutral vowel */
        if (phone == "V" && !stress) phone = "@";
        out += (out.empty() ? "" : " ") + std::string(stress ? "'" : "") + phone;
        stress = false;
    }
    return out;
}

} // namespace

std::string dictionaryPhones(const std::string &word) {
    const char *const *end = kEntries + sizeof(kEntries) / sizeof(kEntries[0]);
    const char *const *found = std::lower_bound(kEntries, end, word, [](const char *entry, const std::string &w) {
        const size_t n = (size_t)(std::strchr(entry, ' ') - entry);
        return w.compare(0, w.size(), entry, n) > 0;
    });
    if (found == end) return "";
    const char *space = std::strchr(*found, ' ');
    if (word.size() != (size_t)(space - *found) || word.compare(0, word.size(), *found, word.size()) != 0)
        return "";
    return decode(space + 1);
}

} // namespace aul::voice
