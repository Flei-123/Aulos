// SPDX-License-Identifier: MPL-2.0
// Whole numbers written out, up to the billions.
#include "text.h"

namespace aul::voice {
namespace {

const char *const kGerman[] = {"null", "eins", "zwei", "drei", "vier", "fünf", "sechs", "sieben",
                               "acht", "neun", "zehn", "elf", "zwölf", "dreizehn", "vierzehn",
                               "fünfzehn", "sechzehn", "siebzehn", "achtzehn", "neunzehn"};
const char *const kGermanTens[] = {"", "", "zwanzig", "dreißig", "vierzig", "fünfzig", "sechzig",
                                   "siebzig", "achtzig", "neunzig"};
const char *const kEnglish[] = {"zero", "one", "two", "three", "four", "five", "six", "seven",
                                "eight", "nine", "ten", "eleven", "twelve", "thirteen", "fourteen",
                                "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"};
const char *const kEnglishTens[] = {"", "", "twenty", "thirty", "forty", "fifty", "sixty",
                                    "seventy", "eighty", "ninety"};

/* German compounds; "eins" loses its s in front of another part */
std::string german(long long v) {
    if (v < 20) return kGerman[v];
    if (v < 100) {
        const long long unit = v % 10;
        const std::string tens = kGermanTens[v / 10];
        if (!unit) return tens;
        return (unit == 1 ? std::string("ein") : german(unit)) + "und" + tens;
    }
    auto part = [](long long n) { return n == 1 ? std::string("ein") : german(n); };
    if (v < 1000) return part(v / 100) + "hundert" + (v % 100 ? german(v % 100) : "");
    if (v < 1000000) return part(v / 1000) + "tausend" + (v % 1000 ? german(v % 1000) : "");
    const bool billion = v >= 1000000000;
    const long long size = billion ? 1000000000 : 1000000;
    std::string out = v / size == 1 ? (billion ? "eine milliarde" : "eine million")
                                    : german(v / size) + (billion ? " milliarden" : " millionen");
    return out + (v % size ? " " + german(v % size) : "");
}

std::string english(long long v) {
    if (v < 20) return kEnglish[v];
    if (v < 100) return std::string(kEnglishTens[v / 10]) + (v % 10 ? " " + english(v % 10) : "");
    if (v < 1000) return english(v / 100) + " hundred" + (v % 100 ? " " + english(v % 100) : "");
    const struct { long long size; const char *name; } scales[] = {
        {1000000000, "billion"}, {1000000, "million"}, {1000, "thousand"}};
    for (const auto &s : scales)
        if (v >= s.size)
            return english(v / s.size) + " " + s.name + (v % s.size ? " " + english(v % s.size) : "");
    return "";
}

} // namespace

std::string numberWords(long long value, Language language) {
    const bool de = language == Language::German;
    const std::string minus = value < 0 ? "minus " : "";
    long long v = value < 0 ? -value : value;
    if (v > 999999999999LL) v = 999999999999LL;
    return minus + (de ? german(v) : english(v));
}

} // namespace aul::voice
