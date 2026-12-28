// SPDX-License-Identifier: MPL-2.0
// The second order resonator of Klatt's synthesiser (1980) and its inverse.
#ifndef AUL_VOICE_RESONATOR_H
#define AUL_VOICE_RESONATOR_H

#include "det_math.h"
#include "frame.h"

namespace aul::voice {

struct Resonator {
    double a = 1.0, b = 0.0, c = 0.0, y1 = 0.0, y2 = 0.0;

    void tune(double hz, double width) {
        const double r = det_exp(-kPi * width / kRate);
        c = -r * r;
        b = 2.0 * r * det_cos(kTau * hz / kRate);
        a = 1.0 - b - c;
    }
    double run(double x) {
        const double y = flush(a * x + b * y1 + c * y2);
        y2 = y1;
        y1 = y;
        return y;
    }
    /* the same pole pair as zeros */
    double runInverse(double x) {
        const double y = (x - b * y1 - c * y2) / a;
        y2 = y1;
        y1 = flush(x);
        return y;
    }
};

/* A band of noise with steep skirts on both sides: hissing sounds are told
 * apart by where their energy is, and a resonator leaks far above it. */
struct NoiseBand {
    struct Stage {
        double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
    };
    double b0 = 0.0, a1 = 0.0, a2 = 0.0;
    Stage stages[2];

    void tune(double hz, double width) {
        const double w = kTau * hz / kRate;
        const double alpha = det_sin(w) * width / (2.0 * hz);
        b0 = alpha / (1.0 + alpha);
        a1 = -2.0 * det_cos(w) / (1.0 + alpha);
        a2 = (1.0 - alpha) / (1.0 + alpha);
    }
    double run(double x) {
        for (Stage &s : stages) {
            const double y = flush(b0 * (x - s.x2) - a1 * s.y1 - a2 * s.y2);
            s.x2 = s.x1;
            s.x1 = x;
            s.y2 = s.y1;
            s.y1 = y;
            x = y;
        }
        return x;
    }
};

} // namespace aul::voice

#endif
