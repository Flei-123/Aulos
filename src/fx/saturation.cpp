// SPDX-License-Identifier: MPL-2.0
// tanh soft clipping: adds harmonics and tames peaks.
#include "core/math.h"
#include "factories.h"

namespace aul::fx {
namespace {

class Saturation : public Effect {
public:
    Saturation() {
        declare("drive", 6.0f, 0.0f, 48.0f);   /* dB into the curve */
        declare("mix", 1.0f, 0.0f, 1.0f);
        declare("output", 0.0f, -36.0f, 24.0f);
        update();
    }

    void process(float *stereo, uint32_t frames, const float *) override {
        const float mix = at(1);
        for (uint32_t n = 0; n < frames * 2; ++n) {
            const float wet = std::tanh(stereo[n] * drive_) * norm_;
            stereo[n] = (stereo[n] * (1.0f - mix) + wet * mix) * output_;
        }
    }

    void reset() override {}

protected:
    void update() override {
        drive_ = dbToGain(at(0));
        norm_ = 1.0f / std::tanh(drive_ > 1.0f ? drive_ : 1.0f); /* full scale stays full scale */
        output_ = dbToGain(at(2));
    }

private:
    float drive_ = 1.0f, norm_ = 1.0f, output_ = 1.0f;
};

} // namespace

std::unique_ptr<Effect> makeSaturation(const auljson::Value &, const Context &, std::string &) {
    return std::unique_ptr<Effect>(new Saturation());
}

} // namespace aul::fx
