// SPDX-License-Identifier: MPL-2.0
#ifndef AUL_VOICE_TRACK_H
#define AUL_VOICE_TRACK_H

#include "frame.h"
#include "segment.h"

#include <vector>

namespace aul::voice {

/* One frame per 5 ms, with the sounds gliding into each other. */
std::vector<Frame> buildFrames(const Utterance &utterance, const Preset &preset);

} // namespace aul::voice

#endif
