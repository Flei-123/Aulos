// SPDX-License-Identifier: MPL-2.0
// German spelling to sounds. Umlauts and sharp s are folded to one byte each:
// ä -> A, ö -> O, ü -> U, ß -> B (input is lower case, so these are free).
#include "text.h"

#include "german_words.h"

#include <cstring>

namespace aul::voice {
namespace {

std::string fold(const std::string &word) {
    std::string out;
    for (size_t i = 0; i < word.size(); ++i) {
        const unsigned char c = (unsigned char)word[i];
        if (c == 0xC3 && i + 1 < word.size()) {
            const unsigned char n = (unsigned char)word[++i];
            out += n == 0xA4 ? 'A' : n == 0xB6 ? 'O' : n == 0xBC ? 'U' : n == 0x9F ? 'B' : 'e';
        } else if (c >= 'a' && c <= 'z') {
            out += (char)c;
        }
    }
    return out;
}

bool vowel(char c) { return c && std::strchr("aeiouAOUy", c); }

struct Speller {
    const std::string w;
    std::string out;
    size_t i = 0;
    size_t stressFrom = 0;   /* the first vowel from here on is stressed */
    bool stressed = false;
    char lastVowel = 0;

    char at(size_t k) const { return k < w.size() ? w[k] : 0; }
    bool starts(const char *s) const { return w.compare(i, std::strlen(s), s) == 0; }
    void emit(const std::string &phone) { out += (out.empty() ? "" : " ") + phone; }

    void emitVowel(const std::string &phone, size_t from) {
        const bool stress = !stressed && from >= stressFrom;
        stressed = stressed || stress;
        emit((stress ? "'" : "") + phone);
    }

    /* long in an open syllable or before a lengthening h, short before two consonants */
    bool isLong(size_t after) const {
        const char c = at(after);
        if (!c || c == 'h') return true;
        if (vowel(c)) return true;
        return (!at(after + 1) && c != 'n' && c != 'm') || vowel(at(after + 1));
    }

    bool finalSyllable() const {
        const std::string rest = w.substr(i);
        return rest == "e" || rest == "en" || rest == "el" || rest == "em" || rest == "es" ||
               rest == "et" || rest == "est" || rest == "ern" || rest == "er" || rest == "ers";
    }

    bool diphthong() {
        const struct { const char *text, *phone; } pairs[] = {
            {"ei", "aI"}, {"ai", "aI"}, {"ey", "aI"}, {"ay", "aI"}, {"au", "aU"},
            {"eu", "OY"}, {"Au", "OY"}, {"ie", "i:"}};
        for (const auto &p : pairs) {
            if (!starts(p.text)) continue;
            emitVowel(p.phone, i);
            lastVowel = p.text[0] == 'a' ? 'a' : 'e';
            i += 2;
            if (at(i) == 'h') ++i;
            return true;
        }
        return false;
    }

    /* -er at the end or before a consonant is the vowel of "Vater" */
    bool unstressedE() {
        if (w[i] != 'e' || !stressed) return false;
        if (at(i + 1) == 'r' && !vowel(at(i + 2))) {
            emit("6");
            i += 2;
            return true;
        }
        if (!finalSyllable()) return false;
        emit("@");
        ++i;
        return true;
    }

    void vowelLetter() {
        if (diphthong() || unstressedE()) return;
        const char v = w[i];
        size_t next = i + 1;
        const bool doubled = at(next) == v;
        if (doubled) ++next;
        const bool lengthening = at(next) == 'h';
        const bool lon = doubled || lengthening || isLong(next);
        const struct { char letter; const char *shortPhone, *longPhone; } table[] = {
            {'a', "a", "a:"}, {'e', "E", "e:"}, {'i', "I", "i:"}, {'o', "O", "o:"},
            {'u', "U", "u:"}, {'A', "E", "E:"}, {'O', "9", "2:"}, {'U', "Y", "y:"},
            {'y', "Y", "y:"}};
        for (const auto &row : table)
            if (row.letter == v) emitVowel(lon ? row.longPhone : row.shortPhone, i);
        lastVowel = v;
        i = lengthening ? next + 1 : next;
    }

    /* b, d, g lose their voice at the end of a syllable */
    void stop(const char *voiced, const char *voiceless) {
        const char next = at(i + 1);
        const bool hard = !next || next == 's' || next == 't';
        emit(hard ? voiceless : voiced);
        i += (next == w[i]) ? 2 : 1;
    }

    bool cluster() {
        const struct { const char *text, *phones; } clusters[] = {
            {"tsch", "t S"}, {"sch", "S"}, {"chs", "k s"}, {"ck", "k"}, {"ph", "f"},
            {"pf", "p f"},    {"qu", "k v"}, {"tz", "t s"}, {"th", "t"}, {"dt", "t"}};
        for (const auto &c : clusters) {
            if (!starts(c.text)) continue;
            emit(c.phones);
            i += std::strlen(c.text);
            return true;
        }
        if (starts("ch")) {
            const bool back = lastVowel == 'a' || lastVowel == 'o' || lastVowel == 'u';
            emit(back && i && (vowel(w[i - 1]) || w[i - 1] == 'h') ? "x" : "C");
            i += 2;
            return true;
        }
        if (starts("ng")) { emit("N"); i += 2; return true; }
        if (starts("nk")) { emit("N k"); i += 2; return true; }
        if (starts("ig") && i + 2 == w.size() && stressed) { emit("I C"); i += 2; return true; }
        if ((starts("sp") || starts("st")) && (i == 0 || i == stressFrom)) {
            emit("S");
            ++i;
            return true;
        }
        return false;
    }

    void r() {
        const bool afterVowel = i && (vowel(w[i - 1]) || (w[i - 1] == 'h' && i > 1 && vowel(w[i - 2])));
        const size_t step = at(i + 1) == 'r' ? 2 : 1;
        emit(afterVowel && !vowel(at(i + step)) ? "6" : "R");
        i += step;
    }

    void consonant() {
        if (cluster()) return;
        const char c = w[i];
        const char next = at(i + 1);
        if (c == 'r') return r();
        if (c == 'b') return stop("b", "p");
        if (c == 'd') return stop("d", "t");
        if (c == 'g') return stop("g", "k");
        if (c == 's') {
            const bool voiced = next != 's' && vowel(next) &&
                                (i == 0 || vowel(w[i - 1]) || std::strchr("lmnr", w[i - 1]));
            emit(voiced ? "z" : "s");
        } else if (c == 'B') emit("s");
        else if (c == 'z') emit("t s");
        else if (c == 'x') emit("k s");
        else if (c == 'w') emit("v");
        else if (c == 'v') emit("f");
        else if (c == 'c') emit(next == 'e' || next == 'i' ? "t s" : "k");
        else if (c == 'q') emit("k");
        else emit(std::string(1, c));
        i += (next == c) ? 2 : 1;
    }

    std::string run() {
        const char *const prefixes[] = {"ver", "zer", "ent", "emp", "be", "ge", "er"};
        for (const char *p : prefixes) {
            const size_t n = std::strlen(p);
            /* "beten" is no prefix: a real one is followed by a whole stem */
            if (w.compare(0, n, p) != 0 || w.size() < n + 4 || vowel(w[n])) continue;
            stressFrom = n;
            break;
        }
        while (i < w.size()) {
            if (vowel(w[i])) vowelLetter();
            else consonant();
        }
        return out;
    }
};

} // namespace

std::string germanPhones(const std::string &word) {
    if (const char *known = germanException(word)) return known;
    return Speller{fold(word)}.run();
}

} // namespace aul::voice
