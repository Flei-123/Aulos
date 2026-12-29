// SPDX-License-Identifier: MPL-2.0
// ITU-R BS.1770 loudness and true peak, plus the look ahead limiter that uses
// the same peak measurement.
#ifndef AUL_STUDIO_LOUDNESS_H
#define AUL_STUDIO_LOUDNESS_H

#include "studio/clip.h"

#include <vector>

namespace aul::studio {

struct Loudness {
    double integrated = -70.0;      /* LUFS, gated */
    double range = 0.0;             /* LU between the 10th and 95th percentile */
    double samplePeakDb = -120.0;
    double truePeakDb = -120.0;
    std::vector<double> shortTerm;  /* LUFS, one value per second, 3 s window */
};

Loudness measureLoudness(const Clip &clip);

/* never lets the true peak exceed ceilingDb; 5 ms look ahead, 80 ms release */
void limit(Clip &clip, float ceilingDb);

/* Scales and limits a mix until its integrated loudness is `lufs`, but makes it at
 * most `mostDb` louder. Returns the gain in dB; `result` is what came out. */
float bringTo(Clip &mix, float lufs, float ceilingDb, float mostDb, Loudness &result);

} // namespace aul::studio

#endif
