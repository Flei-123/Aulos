// SPDX-License-Identifier: MPL-2.0
#include "effects.h"

#include "det_math.h"

#include <cstdint>

namespace aul::voice {
namespace {

/* a metal can: a short comb and a slow tremble */
void robot(std::vector<float> &x) {
    const size_t delay = kRate * 7 / 1000;
    for (size_t i = 0; i < x.size(); ++i) {
        const double back = i >= delay ? x[i - delay] : 0.0;
        const double tremble = 0.75 + 0.25 * det_sin(kTau * 55.0 * (double)i / kRate);
        x[i] = (float)((x[i] + 0.55 * back) * tremble);
    }
}

/* a horn on a pole: narrow band, overdriven, with a slap off the houses */
void speaker(std::vector<float> &x) {
    double low = 0.0, floor = 0.0;
    for (float &v : x) {
        floor = flush(floor + 0.05 * (v - floor));          /* about 400 Hz */
        low = flush(low + 0.35 * ((v - floor) - low));      /* about 3 kHz  */
        const double hot = low * 6.0;
        v = (float)(hot / (1.0 + (hot < 0 ? -hot : hot)));
    }
    const size_t delay = kRate * 95 / 1000;
    x.resize(x.size() + delay, 0.0f);
    for (size_t i = x.size(); i-- > delay;) x[i] += 0.22f * x[i - delay];
}

uint32_t hashOf(const std::string &text) {
    uint32_t h = 2166136261u;                                /* FNV-1a */
    for (unsigned char c : text) h = (h ^ c) * 16777619u;
    return h;
}

} // namespace

void applyEffect(Effect effect, std::vector<float> &samples) {
    if (effect == Effect::Robot) robot(samples);
    if (effect == Effect::Speaker) speaker(samples);
}

void gibber(std::vector<Word> &words) {
    const char *const onsets[] = {"b", "d", "g", "m", "n", "l", "w", "j", "p", "k"};
    const char *const vowels[] = {"a", "i:", "u:", "o:", "E", "aI", "aU", "@"};
    for (Word &w : words) {
        uint32_t h = hashOf(w.text);
        std::string phones;
        for (size_t i = 0; i < 1 + w.text.size() / 4; ++i) {
            phones += std::string(phones.empty() ? "" : " ") + onsets[h % 10] + " '" + vowels[(h >> 4) % 8];
            h = h * 1103515245u + 12345u;
        }
        w.phones = phones;
    }
}

} // namespace aul::voice
