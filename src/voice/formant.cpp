// SPDX-License-Identifier: MPL-2.0
// Formant synthesis after Klatt: a voice source and noise through a chain of
// resonators for the mouth, with a separate path for hissing sounds.
#include "generator.h"

#include "glottis.h"
#include "resonator.h"

#include <algorithm>

namespace aul::voice {
namespace {

constexpr double kEmphasis = 0.85, kFlatNoise = 0.03, kBandNoise = 1.3;
constexpr double kNasalPoleHz = 270.0, kNasalZeroHz = 450.0, kNasalWidth = 100.0;

class FormantGenerator : public Generator {
public:
    explicit FormantGenerator(const Timbre &t) : timbre_(t), glottis_(t.flutter) {
        nasalPole_.tune(kNasalPoleHz, kNasalWidth);
    }

    void render(const Frame &f, float *out) override {
        tune(f);
        const float fromVoice = last_.voice, fromAsp = last_.aspiration, fromFric = last_.frication;
        for (int n = 0; n < kFrameSamples; ++n) {
            const float k = (float)(n + 1) / kFrameSamples;
            const double voice = fromVoice + (f.voice - fromVoice) * k;
            const double aspiration = fromAsp + (f.aspiration - fromAsp) * k;
            const double frication = fromFric + (f.frication - fromFric) * k;
            /* lifts the upper formants, which carry what tells vowels apart */
            const double voiced = tract(source(f, voice, aspiration));
            out[n] = (float)(voiced - kEmphasis * lastVoiced_ + hiss(f, frication));
            lastVoiced_ = voiced;
        }
        last_ = f;
    }

private:
    void tune(const Frame &f) {
        const double s = timbre_.formantScale;
        formant_[0].tune(f.f1 * s, 60.0 + 40.0 * f.aspiration);
        formant_[1].tune(f.f2 * s, 90.0);
        formant_[2].tune(f.f3 * s, 150.0);
        formant_[3].tune(3500.0 * s, 250.0);
        formant_[4].tune(4500.0 * s, 300.0);
        /* a closed velum puts the zero on the pole, where they cancel */
        nasalZero_.tune(kNasalPoleHz + (kNasalZeroHz - kNasalPoleHz) * f.nasal, kNasalWidth);
        if (f.noiseWidth > 0.0f) noiseBand_.tune(f.noiseHz, f.noiseWidth);
    }

    double source(const Frame &f, double voice, double aspiration) {
        const double flow = glottis_.flow(f.f0);
        /* the difference of the flow is what leaves the lips */
        const double pulse = (flow - lastFlow_) * 28.0;
        lastFlow_ = flow;
        tilt_ = flush(tilt_ + 0.55 * (pulse - tilt_));
        const double breath = noise_.next() * (glottis_.open() ? 1.0 : 0.4);
        return tilt_ * voice + breath * (aspiration * 0.12 + voice * timbre_.breath * 0.1);
    }

    double tract(double x) {
        x = nasalZero_.runInverse(nasalPole_.run(x));
        for (Resonator &r : formant_) x = r.run(x);
        return x;
    }

    double hiss(const Frame &f, double level) {
        const double white = noise_.next();
        if (f.noiseWidth <= 0.0f) return white * level * kFlatNoise;   /* f, th */
        return noiseBand_.run(white) * level * kBandNoise;
    }

    Timbre timbre_;
    Glottis glottis_;
    Noise noise_;
    Resonator formant_[5], nasalPole_, nasalZero_;
    NoiseBand noiseBand_;
    Frame last_;
    double lastFlow_ = 0.0, tilt_ = 0.0, lastVoiced_ = 0.0;
};

} // namespace

std::unique_ptr<Generator> makeFormantGenerator(const Timbre &timbre) {
    return std::make_unique<FormantGenerator>(timbre);
}

std::unique_ptr<Generator> makeGenerator(const std::string &name, const Timbre &timbre) {
    if (name == "formant") return makeFormantGenerator(timbre);
    if (name == "tube") return makeTubeGenerator(timbre);
    return nullptr;
}

} // namespace aul::voice
