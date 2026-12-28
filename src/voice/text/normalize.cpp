// SPDX-License-Identifier: MPL-2.0
// Text to plain lower case words and the punctuation that shapes the melody.
#include "text.h"

#include <cctype>

namespace aul::voice {
namespace {

struct Abbreviation {
    const char *written, *german, *english;
};
const Abbreviation kAbbreviations[] = {
    {"z.b.", "zum beispiel", nullptr},   {"d.h.", "das heißt", nullptr},
    {"usw.", "und so weiter", nullptr},  {"bzw.", "beziehungsweise", nullptr},
    {"ca.", "zirka", "circa"},           {"nr.", "nummer", "number"},
    {"dr.", "doktor", "doctor"},         {"prof.", "professor", "professor"},
    {"str.", "straße", "street"},        {"e.g.", nullptr, "for example"},
    {"i.e.", nullptr, "that is"},        {"etc.", "et cetera", "et cetera"},
    {"mr.", "mister", "mister"},         {"mrs.", "misses", "misses"},
    {"st.", "sankt", "saint"},           {"vs.", "gegen", "versus"},
};

std::string lower(const std::string &text) {
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = (unsigned char)text[i];
        /* Ä Ö Ü are C3 84/96/9C, their small forms lie 0x20 higher */
        if (c == 0xC3 && i + 1 < text.size()) {
            unsigned char next = (unsigned char)text[++i];
            if (next == 0x84 || next == 0x96 || next == 0x9C) next += 0x20;
            out += (char)c;
            out += (char)next;
        } else {
            out += c < 128 ? (char)std::tolower(c) : (char)c;
        }
    }
    return out;
}

bool digit(char c) { return c >= '0' && c <= '9'; }
bool letter(char c) { return (c >= 'a' && c <= 'z') || (unsigned char)c >= 128 || c == '\''; }

void add(std::vector<Word> &out, const std::string &spoken) {
    size_t at = 0;
    while (at < spoken.size()) {
        const size_t space = spoken.find(' ', at);
        const size_t end = space == std::string::npos ? spoken.size() : space;
        if (end > at) out.push_back({spoken.substr(at, end - at), "", 0});
        at = end + 1;
    }
}

/* digits, with an optional sign and one decimal part ("3,5" or "3.5") */
size_t readNumber(const std::string &s, size_t i, Language language, std::vector<Word> &out) {
    const bool de = language == Language::German;
    const bool negative = s[i] == '-';
    if (negative) ++i;
    long long value = 0;
    for (; i < s.size() && digit(s[i]); ++i)
        if (value < 100000000000LL) value = value * 10 + (s[i] - '0');
    add(out, numberWords(negative ? -value : value, language));
    if (i + 1 < s.size() && s[i] == (de ? ',' : '.') && digit(s[i + 1])) {
        add(out, de ? "komma" : "point");
        for (++i; i < s.size() && digit(s[i]); ++i) add(out, numberWords(s[i] - '0', language));
    }
    return i;
}

bool readAbbreviation(const std::string &s, size_t &i, Language language, std::vector<Word> &out) {
    if (i && letter(s[i - 1])) return false;
    for (const Abbreviation &a : kAbbreviations) {
        const std::string written = a.written;
        const char *spoken = language == Language::German ? a.german : a.english;
        if (!spoken || s.compare(i, written.size(), written) != 0) continue;
        add(out, spoken);
        i += written.size();
        return true;
    }
    return false;
}

} // namespace

std::vector<Word> splitWords(const std::string &text, Language language) {
    const std::string s = lower(text);
    std::vector<Word> out;
    size_t i = 0;
    while (i < s.size()) {
        if (readAbbreviation(s, i, language, out)) continue;
        const char c = s[i];
        if (digit(c) || (c == '-' && i + 1 < s.size() && digit(s[i + 1]))) {
            i = readNumber(s, i, language, out);
        } else if (letter(c)) {
            size_t end = i;
            while (end < s.size() && letter(s[end])) ++end;
            add(out, s.substr(i, end - i));
            i = end;
        } else {
            const bool mark = c == '.' || c == '?' || c == '!' || c == ',' || c == ';' || c == ':';
            if (mark && !out.empty()) out.back().end = (c == ';' || c == ':') ? ',' : c;
            ++i;
        }
    }
    return out;
}

} // namespace aul::voice
