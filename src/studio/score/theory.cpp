// SPDX-License-Identifier: MPL-2.0
#include "theory.h"

#include <algorithm>
#include <cstdlib>
#include <map>

namespace aul::studio {
namespace {

int pitchClass(const std::string &s, size_t &at) {
    static const int kSemitone[7] = {9, 11, 0, 2, 4, 5, 7}; /* A..G */
    if (at >= s.size() || s[at] < 'A' || s[at] > 'G') return -1;
    int n = kSemitone[s[at++] - 'A'];
    if (at < s.size() && s[at] == '#') { ++n; ++at; }
    else if (at < s.size() && s[at] == 'b') { --n; ++at; }
    return (n + 12) % 12;
}

const std::map<std::string, std::vector<int>> kQualities = {
    {"", {0, 4, 7}},          {"m", {0, 3, 7}},          {"dim", {0, 3, 6}},
    {"aug", {0, 4, 8}},       {"sus2", {0, 2, 7}},       {"sus4", {0, 5, 7}},
    {"5", {0, 7}},            {"6", {0, 4, 7, 9}},       {"m6", {0, 3, 7, 9}},
    {"7", {0, 4, 7, 10}},     {"m7", {0, 3, 7, 10}},     {"maj7", {0, 4, 7, 11}},
    {"add9", {0, 4, 7, 14}},  {"madd9", {0, 3, 7, 14}},  {"m7b5", {0, 3, 6, 10}},
    {"dim7", {0, 3, 6, 9}},
};

} // namespace

bool parseChord(const std::string &name, Chord &out) {
    size_t at = 0;
    const int root = pitchClass(name, at);
    if (root < 0) return false;
    const size_t slash = name.find('/', at);
    auto quality = kQualities.find(name.substr(at, slash == std::string::npos ? std::string::npos : slash - at));
    if (quality == kQualities.end()) return false;
    out = Chord();
    out.name = name;
    for (int interval : quality->second) out.tones.push_back(root + interval);
    out.bass = root;
    if (slash == std::string::npos) return true;
    size_t after = slash + 1;
    out.bass = pitchClass(name, after);
    return out.bass >= 0 && after == name.size();
}

std::vector<int> voiceChord(const Chord &chord, int octave, int voices, const std::vector<int> &previous) {
    const int base = 12 * (octave + 1);
    std::vector<int> pool;
    for (int midi = base - 7; midi <= base + 12 + 12 * ((voices - 1) / 3 + 1); ++midi)
        for (int tone : chord.tones)
            if ((midi - tone % 12 + 120) % 12 == 0) { pool.push_back(midi); break; }
    const int count = std::min(voices, (int)pool.size());
    int best = 0;
    long bestCost = -1;
    for (int start = 0; start + count <= (int)pool.size(); ++start) {
        long cost = 0;
        for (int i = 0; i < count; ++i) {
            /* with no history, sit just above the octave's C */
            const int want = previous.size() == (size_t)count ? previous[(size_t)i] : base + i * 4;
            cost += std::abs(pool[(size_t)(start + i)] - want);
        }
        /* keeps a long progression from drifting out of the register */
        cost += std::abs(pool[(size_t)start] - base) / 2;
        if (bestCost < 0 || cost < bestCost) { best = start; bestCost = cost; }
    }
    return std::vector<int>(pool.begin() + best, pool.begin() + best + count);
}

int chordDegree(const Chord &chord, int octave, int degree) {
    const int root = 12 * (octave + 1) + chord.tones[0] % 12;
    const int third = chord.tones.size() > 1 ? chord.tones[1] - chord.tones[0] : 4;
    const int fifth = chord.tones.size() > 2 ? chord.tones[2] - chord.tones[0] : 7;
    const int seventh = chord.tones.size() > 3 ? chord.tones[3] - chord.tones[0] : 10;
    switch (degree) {
        case 1: return root;
        case 3: return root + third;
        case 5: return root + fifth;
        case 7: return root + seventh;
        case 8: return root + 12;
        case 10: return root + 12 + third;
        case 12: return root + 12 + fifth;
        case 15: return root + 24;
        default: return -1;
    }
}

} // namespace aul::studio
