// SPDX-License-Identifier: MPL-2.0
// Fundamental frequency (YIN). Used to tune the sample library and to find
// wrong notes.
#ifndef AUL_STUDIO_PITCH_H
#define AUL_STUDIO_PITCH_H

#include "studio/clip.h"

#include <cmath>

namespace aul::studio {

struct Pitch {
    float hz = 0.0f;         /* 0 = no clear pitch */
    float confidence = 0.0f; /* 0..1 */
};

/* looks at about 170 ms of the mono sum starting at `from` */
Pitch detectPitch(const Clip &clip, size_t from);

inline float midiFromHz(float hz) { return 69.0f + 12.0f * std::log2(hz / 440.0f); }

} // namespace aul::studio

#endif
