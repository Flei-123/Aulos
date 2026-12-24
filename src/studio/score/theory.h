// SPDX-License-Identifier: MPL-2.0
#ifndef AUL_STUDIO_SCORE_THEORY_H
#define AUL_STUDIO_SCORE_THEORY_H

#include "score.h"

namespace aul::studio {

/* "Dm", "Bb", "F#m7", "Asus4", "C/E" */
bool parseChord(const std::string &name, Chord &out);

/* `voices` chord tones around `octave`, choosing the inversion closest to the
 * previous voicing so that parts move by small steps. */
std::vector<int> voiceChord(const Chord &chord, int octave, int voices, const std::vector<int> &previous);

/* degree 1, 3, 5, 7, 8, 10, 12, 15 of the chord -> MIDI, -1 if unknown */
int chordDegree(const Chord &chord, int octave, int degree);

} // namespace aul::studio

#endif
