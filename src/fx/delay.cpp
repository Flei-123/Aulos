// SPDX-License-Identifier: MPL-2.0
// Echo with a lowpass in the feedback path, optionally bouncing left/right.
#include "core/math.h"
#include "factories.h"

#include <algorithm>

namespace aul::fx {
namespace {

constexpr float kMaxDelaySeconds = 2.0f;

class Delay : public Effect {
public:
    explicit Delay(uint32_t sampleRate)
        : rate_((float)sampleRate), line_((size_t)(kMaxDelaySeconds * sampleRate + 1) * 2, 0.0f) {
        declare("time", 375.0f, 1.0f, kMaxDelaySeconds * 1000.0f); /* ms */
        declare("feedback", 0.35f, 0.0f, 0.95f);
        declare("mix", 0.25f, 0.0f, 1.0f);
        declare("tone", 5000.0f, 200.0f, 20000.0f);
        declare("pingpong", 0.0f, 0.0f, 1.0f);
        update();
    }

    void process(float *stereo, uint32_t frames, const float *) override {
        const size_t size = line_.size() / 2;
        const size_t offset = std::min(size - 1, (size_t)(at(0) * 0.001f * rate_));
        const float feedback = at(1), mix = at(2);
        const bool cross = at(4) >= 0.5f;
        for (uint32_t n = 0; n < frames; ++n) {
            const size_t read = (write_ + size - offset) % size;
            const float l = line_[read * 2], r = line_[read * 2 + 1];
            lowL_ += damp_ * ((cross ? r : l) - lowL_);
            lowR_ += damp_ * ((cross ? l : r) - lowR_);
            /* ping pong feeds the mono sum into one side only, then crosses */
            const float inL = cross ? 0.5f * (stereo[n * 2] + stereo[n * 2 + 1]) : stereo[n * 2];
            const float inR = cross ? 0.0f : stereo[n * 2 + 1];
            line_[write_ * 2] = inL + lowL_ * feedback;
            line_[write_ * 2 + 1] = inR + lowR_ * feedback;
            write_ = (write_ + 1) % size;
            stereo[n * 2] = stereo[n * 2] * (1.0f - mix) + l * mix;
            stereo[n * 2 + 1] = stereo[n * 2 + 1] * (1.0f - mix) + r * mix;
        }
    }

    void reset() override {
        std::fill(line_.begin(), line_.end(), 0.0f);
        lowL_ = lowR_ = 0.0f;
    }

protected:
    void update() override { damp_ = 1.0f - std::exp(-2.0f * kPi * std::min(at(3), rate_ * 0.45f) / rate_); }

private:
    float rate_;
    std::vector<float> line_;
    size_t write_ = 0;
    float damp_ = 1.0f, lowL_ = 0.0f, lowR_ = 0.0f;
};

} // namespace

std::unique_ptr<Effect> makeDelay(const auljson::Value &, const Context &context, std::string &) {
    return std::unique_ptr<Effect>(new Delay(context.sampleRate));
}

} // namespace aul::fx
