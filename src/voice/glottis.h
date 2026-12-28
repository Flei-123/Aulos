// SPDX-License-Identifier: MPL-2.0
// The voice source shared by the generators: the flow through the vocal folds.
#ifndef AUL_VOICE_GLOTTIS_H
#define AUL_VOICE_GLOTTIS_H

#include "det_math.h"
#include "frame.h"

namespace aul::voice {

class Glottis {
public:
    explicit Glottis(float flutter) : flutter_(flutter) {}

    /* One sample of flow, 0..1: a Rosenberg pulse. */
    double flow(float f0) {
        const double t = (double)samples_++ / kRate;
        /* three incommensurable slow waves, so the pitch never stands still */
        const double unrest = (det_sin(kTau * 12.7 * t) + det_sin(kTau * 7.1 * t) +
                               det_sin(kTau * 4.7 * t)) / 3.0;
        phase_ += (double)f0 * (1.0 + 0.02 * flutter_ * unrest) / kRate;
        if (phase_ >= 1.0) phase_ -= 1.0;
        constexpr double kOpening = 0.40, kClosing = 0.16;   /* share of a period */
        if (phase_ < kOpening) return 0.5 * (1.0 - det_cos(kPi * phase_ / kOpening));
        if (phase_ < kOpening + kClosing) return det_cos(0.5 * kPi * (phase_ - kOpening) / kClosing);
        return 0.0;
    }

    bool open() const { return phase_ < 0.56; }

private:
    float flutter_;
    double phase_ = 0.0;
    long long samples_ = 0;
};

} // namespace aul::voice

#endif
