// SPDX-License-Identifier: MPL-2.0
// One track line of one section -> notes.
#ifndef AUL_STUDIO_SCORE_CONTENT_H
#define AUL_STUDIO_SCORE_CONTENT_H

#include "score.h"

namespace aul::studio {

struct LineContext {
    const Score &score;
    double start = 0, beats = 0;      /* the section on the timeline */
    std::vector<ChordSpan> chords;    /* of this section */
    int octave = 4;
    std::string art;
};

bool expandLine(const LineContext &ctx, const std::string &content, std::vector<Note> &out,
                std::string &error);

} // namespace aul::studio

#endif
