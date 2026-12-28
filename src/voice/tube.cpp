// SPDX-License-Identifier: MPL-2.0
// The vocal tract as a chain of tube sections (Kelly and Lochbaum, 1962): the
// pressure wave travels both ways and is partly reflected wherever the width
// changes. The nose is a second tube that branches off at the velum.
#include "generator.h"

#include "glottis.h"
#include "resonator.h"

#include <algorithm>
#include <cmath>

namespace aul::voice {
namespace {

constexpr int kSections = 44;       /* about 17 cm at two steps per sample */
constexpr int kNose = 28;
constexpr int kVelum = 24;          /* where the nose branches off         */
constexpr int kLipSections = 4;
constexpr double kGlottisReflect = 0.75, kLipReflect = -0.85, kDamping = 0.999;
constexpr double kRestDiameter = 1.5;   /* cm */

class TubeGenerator : public Generator {
public:
    explicit TubeGenerator(const Timbre &t) : timbre_(t), glottis_(t.flutter) {
        std::fill(diameter_, diameter_ + kSections, kRestDiameter);
        for (int i = 0; i < kNose; ++i) {
            const double x = 2.0 * (i + 0.5) / kNose;
            const double d = std::min(1.9, x < 1.0 ? 0.4 + 1.6 * x : 0.5 + 1.5 * (2.0 - x));
            noseArea_[i] = d * d;
        }
    }

    void render(const Frame &f, float *out) override {
        shape(f);
        const int at = (int)std::min<double>(kSections - 3, std::max(2.0, (double)f.place * (kSections - 1)));
        if (f.noiseWidth > 0.0f) noiseBand_.tune(f.noiseHz, f.noiseWidth);
        const float fromVoice = last_.voice, fromAsp = last_.aspiration, fromFric = last_.frication;
        for (int n = 0; n < kFrameSamples; ++n) {
            const float k = (float)(n + 1) / kFrameSamples;
            const double voice = fromVoice + (f.voice - fromVoice) * k;
            const double aspiration = fromAsp + (f.aspiration - fromAsp) * k;
            const double frication = fromFric + (f.frication - fromFric) * k;
            const double white = noise_.next();
            const double source = glottis_.flow(f.f0) * voice * 0.6 +
                                  white * (aspiration * 0.08 + voice * (0.004 + timbre_.breath * 0.04));
            const double band = f.noiseWidth > 0.0f ? noiseBand_.run(white) * 2.5 : white * 0.3;
            const double hiss = band * frication * 0.25;
            double sum = 0.0;
            for (int half = 0; half < 2; ++half) sum += step(source, hiss, at, f.nasal);
            out[n] = (float)(sum * 0.5);
        }
        last_ = f;
    }

private:
    /* The widths this frame asks for; the walls move there with a little lag. */
    void shape(const Frame &f) {
        const double place = (double)f.place * (kSections - 1);
        for (int i = 0; i < kSections; ++i) {
            double want = i < 7 ? 0.9 : kRestDiameter;
            const double away = std::fabs(i - place) / (f.gap < 0.2f ? 3.0 : 9.0);
            if (away < 1.0) {
                const double weight = 0.5 * (1.0 + det_cos(kPi * away));
                want += weight * ((double)f.gap - want);
            }
            if (i >= kSections - kLipSections) want = std::min(want, (double)f.lips);
            /* scaling the head scales how open the mouth end is */
            if (i > kSections / 2) want /= std::sqrt((double)timbre_.formantScale);
            diameter_[i] += 0.6 * (want - diameter_[i]);
        }
        for (int i = 0; i < kSections; ++i) area_[i] = std::max(1e-6, diameter_[i] * diameter_[i]);
        for (int i = 1; i < kSections; ++i)
            reflect_[i] = (area_[i - 1] - area_[i]) / (area_[i - 1] + area_[i]);
    }

    double step(double source, double hiss, int at, double velum) {
        double right[kSections + 1], left[kSections + 1];
        right[0] = left_[0] * kGlottisReflect + source;
        left[kSections] = right_[kSections - 1] * kLipReflect;
        for (int i = 1; i < kSections; ++i) {
            const double w = reflect_[i] * (right_[i - 1] + left_[i]);
            right[i] = right_[i - 1] - w;
            left[i] = left_[i] + w;
        }
        branch(right, left, velum);
        for (int i = 0; i < kSections; ++i) {
            right_[i] = flush(right[i] * kDamping);
            left_[i] = flush(left[i + 1] * kDamping);
        }
        right_[at] += hiss * 0.5;
        left_[at] += hiss * 0.5;
        return right_[kSections - 1] + stepNose();
    }

    /* Three tubes meet at the velum; each sends back what the others take. */
    void branch(double *right, double *left, double velum) {
        const double opening = 0.01 + velum * 1.2;
        const double nose = opening * opening;
        const double sum = area_[kVelum - 1] + area_[kVelum] + nose;
        const double back = right_[kVelum - 1], front = left_[kVelum], down = noseLeft_[0];
        const double pressure = 2.0 * (area_[kVelum - 1] * back + area_[kVelum] * front + nose * down) / sum;
        left[kVelum] = pressure - back;
        right[kVelum] = pressure - front;
        noseIn_ = pressure - down;
    }

    double stepNose() {
        double right[kNose], left[kNose + 1];
        right[0] = noseIn_;
        left[kNose] = noseRight_[kNose - 1] * kLipReflect;
        for (int i = 1; i < kNose; ++i) {
            const double k = (noseArea_[i - 1] - noseArea_[i]) / (noseArea_[i - 1] + noseArea_[i]);
            const double w = k * (noseRight_[i - 1] + noseLeft_[i]);
            right[i] = noseRight_[i - 1] - w;
            left[i] = noseLeft_[i] + w;
        }
        for (int i = 0; i < kNose; ++i) {
            noseRight_[i] = flush(right[i] * kDamping);
            noseLeft_[i] = flush(left[i + 1] * kDamping);
        }
        return noseRight_[kNose - 1];
    }

    Timbre timbre_;
    Glottis glottis_;
    Noise noise_;
    NoiseBand noiseBand_;
    Frame last_;
    double diameter_[kSections] = {}, area_[kSections] = {}, reflect_[kSections] = {};
    double right_[kSections] = {}, left_[kSections] = {};
    double noseArea_[kNose] = {}, noseRight_[kNose] = {}, noseLeft_[kNose] = {}, noseIn_ = 0.0;
};

} // namespace

std::unique_ptr<Generator> makeTubeGenerator(const Timbre &timbre) {
    return std::make_unique<TubeGenerator>(timbre);
}

} // namespace aul::voice
