// SPDX-License-Identifier: MPL-2.0
// The single measurements sound.check is made of.
#ifndef AUL_STUDIO_MEASURE_H
#define AUL_STUDIO_MEASURE_H

#include "studio/clip.h"
#include "studio/score/score.h"

#include <array>
#include <string>
#include <vector>

namespace aul::studio {

constexpr int kBandCount = 7;
extern const char *const kBandNames[kBandCount]; /* sub .. air */

struct Spectrum {
    std::array<double, kBandCount> bandDb{}; /* energy share relative to the total */
};
Spectrum measureSpectrum(const Clip &clip);

struct Stereo { double balanceDb = 0, correlation = 1, width = 0; };
Stereo measureStereo(const Clip &clip);

/* strongest periodicity of the onsets between 50 and 200 BPM, 0 if none;
 * `expected` (if > 0) wins over its own half/double when nearly as strong */
double estimateTempo(const Clip &clip, double expected);

std::vector<double> findClicks(const Clip &clip);                 /* seconds */
std::vector<std::pair<double, double>> findGaps(const Clip &clip); /* inner silence */
size_t countClipped(const Clip &clip);

/* share of the pitched energy (110..2000 Hz) that falls on pitch classes the
 * score has sounding at that moment */
double scoreAgreement(const Clip &mix, const Score &score);

struct WrongNote { std::string track; double seconds, cents; int midi; };
/* checks every note that sounds alone in its stem; `checked` counts them */
void findWrongNotes(const Clip &stem, const Score &score, const Track &track,
                    std::vector<WrongNote> &out, int &checked);

bool writeSoundPicture(const std::string &path, const Clip &clip);

} // namespace aul::studio

#endif
