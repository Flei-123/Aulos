// SPDX-License-Identifier: MPL-2.0
// Small string helpers of the score parser.
#ifndef AUL_STUDIO_SCORE_TEXT_H
#define AUL_STUDIO_SCORE_TEXT_H

#include <cstdlib>
#include <string>
#include <vector>

namespace aul::studio::text {

inline std::string trim(const std::string &s) {
    const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

/* splits on blanks; "quoted text" stays one word and keeps its quotes */
inline std::vector<std::string> words(const std::string &s) {
    std::vector<std::string> out;
    std::string word;
    bool quoted = false;
    for (char c : s) {
        if (c == '"') quoted = !quoted;
        if ((c == ' ' || c == '\t') && !quoted) {
            if (!word.empty()) out.push_back(word);
            word.clear();
        } else word += c;
    }
    if (!word.empty()) out.push_back(word);
    return out;
}

inline std::string unquote(const std::string &s) {
    return s.size() >= 2 && s.front() == '"' && s.back() == '"' ? s.substr(1, s.size() - 2) : s;
}

/* "1.5" or "1/8"; negative on garbage */
inline double fraction(const std::string &s) {
    char *end = nullptr;
    const double a = std::strtod(s.c_str(), &end);
    if (end == s.c_str()) return -1;
    if (*end != '/') return *end ? -1 : a;
    const char *rest = end + 1;
    const double b = std::strtod(rest, &end);
    return end == rest || *end || b == 0 ? -1 : a / b;
}

/* "key=value"; false when the word has no '=' */
inline bool option(const std::string &word, std::string &key, std::string &value) {
    const size_t equals = word.find('=');
    if (equals == std::string::npos || word[0] == '"') return false;
    key = word.substr(0, equals);
    value = unquote(word.substr(equals + 1));
    return true;
}

} // namespace aul::studio::text

#endif
