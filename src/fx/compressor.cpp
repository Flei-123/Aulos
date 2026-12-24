// SPDX-License-Identifier: MPL-2.0
// Feed forward compressor. With "sidechain": "voice" on the music bus it ducks
// the music while the voice bus is loud.
#include "core/math.h"
#include "factories.h"

#include <algorithm>

namespace aul::fx {
namespace {

class Compressor : public Effect {
public:
    explicit Compressor(uint32_t sampleRate) : rate_((float)sampleRate) {
        declare("threshold", -18.0f, -80.0f, 0.0f); /* dBFS */
        declare("ratio", 3.0f, 1.0f, 40.0f);
        declare("attack", 10.0f, 0.1f, 500.0f);     /* ms */
        declare("release", 150.0f, 5.0f, 3000.0f);  /* ms */
        declare("knee", 6.0f, 0.0f, 24.0f);
        declare("makeup", 0.0f, -24.0f, 36.0f);
        update();
    }

    void process(float *stereo, uint32_t frames, const float *key) override {
        const float *detect = key ? key : stereo;
        for (uint32_t done = 0; done < frames; done += kStep) {
            const uint32_t n = std::min(kStep, frames - done);
            const float from = gain_;
            gain_ = follow(detect + done * 2, n);
            const float step = (gain_ - from) / (float)n;
            float gain = from;
            for (uint32_t i = done; i < done + n; ++i) {
                gain += step;
                stereo[i * 2] *= gain;
                stereo[i * 2 + 1] *= gain;
            }
        }
    }

    void reset() override {
        reduction_ = 0.0f;
        gain_ = dbToGain(at(5));
    }

protected:
    void update() override {
        attack_ = 1.0f - std::exp(-(float)kStep / (at(2) * 0.001f * rate_));
        release_ = 1.0f - std::exp(-(float)kStep / (at(3) * 0.001f * rate_));
    }

private:
    /* the detector runs once per 8 samples (0.17 ms): a logarithm and a power
     * per sample would cost more than the rest of the bus together */
    static constexpr uint32_t kStep = 8;

    float follow(const float *detect, uint32_t n) {
        float peak = 0.0f;
        for (uint32_t i = 0; i < n * 2; ++i) peak = std::max(peak, std::fabs(detect[i]));
        const float threshold = at(0), slope = 1.0f - 1.0f / at(1), knee = at(4);
        const float over = gainToDb(peak) - threshold;
        float want = 0.0f; /* gain reduction in dB */
        if (over >= knee * 0.5f) want = over * slope;
        else if (over > -knee * 0.5f)
            want = slope * (over + knee * 0.5f) * (over + knee * 0.5f) / (2.0f * knee);
        reduction_ += (want > reduction_ ? attack_ : release_) * (want - reduction_);
        return dbToGain(at(5) - reduction_);
    }

    float rate_;
    float attack_ = 0.0f, release_ = 0.0f, reduction_ = 0.0f, gain_ = 1.0f;
};

} // namespace

std::unique_ptr<Effect> makeCompressor(const auljson::Value &, const Context &context, std::string &) {
    return std::unique_ptr<Effect>(new Compressor(context.sampleRate));
}

} // namespace aul::fx
