// SPDX-License-Identifier: MPL-2.0
// Playing the notes of one track into a dry buffer.
#ifndef AUL_STUDIO_SCORE_PERFORM_H
#define AUL_STUDIO_SCORE_PERFORM_H

#include "orchestra.h"
#include "score.h"

namespace aul::studio {

struct DryTrack {
    Clip audio;
    float pan = 0.0f, lowcut = 0.0f, send = 0.28f;
};

/* Renders every note with its humanised timing, then draws the track's
 * dynamics over the whole buffer so that held notes swell too. */
bool performTrack(const Score &score, const Track &track, size_t trackIndex, Orchestra &orchestra,
                  const std::string &baseDir, DryTrack &out, std::string &error);

} // namespace aul::studio

#endif
