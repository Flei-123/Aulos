// SPDX-License-Identifier: MPL-2.0
// Algorithmic hall: pre delay with early reflections, input diffusion and an
// eight line feedback delay network with damping and slow modulation.
#include "core/math.h"
#include "factories.h"

#include <algorithm>

namespace aul::fx {
namespace {

constexpr int kLines = 8;
constexpr int kDiffusers = 4;
/* line lengths in samples at 48 kHz: mutually prime, so echoes never pile up */
constexpr int kLineLength[kLines] = {1433, 1601, 1867, 2053, 2251, 2399, 2617, 2797};
constexpr int kDiffuserL[kDiffusers] = {142, 107, 379, 277};
constexpr int kDiffuserR[kDiffusers] = {151, 113, 367, 293};
constexpr float kEarlyMs[6] = {11.3f, 17.9f, 23.7f, 31.1f, 41.9f, 53.3f};
constexpr float kMaxSize = 2.0f;
constexpr float kMaxPredelayMs = 250.0f;
constexpr float kModDepth = 7.0f; /* samples; enough to hide metallic ringing */

struct DelayLine {
    std::vector<float> data;
    size_t write = 0;

    void resize(size_t n) { data.assign(n, 0.0f); write = 0; }
    void push(float x) {
        data[write] = x;
        if (++write == data.size()) write = 0;
    }
    /* delay < size always holds, so one compare replaces a division */
    float tap(size_t delay) const {
        size_t i = write + data.size() - delay;
        if (i >= data.size()) i -= data.size();
        return data[i];
    }
    float tapFraction(float delay) const {
        const size_t whole = (size_t)delay;
        const float f = delay - (float)whole;
        return tap(whole) * (1.0f - f) + tap(whole + 1) * f;
    }
};

struct Allpass {
    DelayLine line;
    size_t length = 1;
    float process(float x) {
        const float delayed = line.tap(length);
        const float v = x + delayed * 0.6f;
        line.push(v);
        return delayed - v * 0.6f;
    }
};

/* unitary mix: energy is conserved, decay is set by the line gains alone */
void hadamard(float (&x)[kLines]) {
    for (int step = 1; step < kLines; step *= 2)
        for (int i = 0; i < kLines; i += step * 2)
            for (int j = i; j < i + step; ++j) {
                const float a = x[j], b = x[j + step];
                x[j] = a + b;
                x[j + step] = a - b;
            }
    for (float &v : x) v *= 0.35355339f; /* 1 / sqrt(8) */
}

class Reverb : public Effect {
public:
    explicit Reverb(uint32_t sampleRate) : rate_((float)sampleRate) {
        declare("decay", 2.2f, 0.1f, 20.0f);    /* RT60 in seconds */
        declare("size", 1.0f, 0.3f, kMaxSize);
        declare("damping", 6000.0f, 500.0f, 20000.0f);
        declare("predelay", 20.0f, 0.0f, kMaxPredelayMs);
        declare("mix", 0.25f, 0.0f, 1.0f);      /* 1 on a send bus */
        declare("early", 0.35f, 0.0f, 1.0f);
        declare("lowcut", 120.0f, 10.0f, 1000.0f);
        allocate();
        update();
    }

    void process(float *stereo, uint32_t frames, const float *) override {
        const float mix = at(4), early = at(5);
        for (uint32_t n = 0; n < frames; ++n) {
            const float dryL = stereo[n * 2], dryR = stereo[n * 2 + 1];
            /* lowcut: low frequencies in a tail turn into mud */
            cutL_ += cut_ * (dryL - cutL_);
            cutR_ += cut_ * (dryR - cutR_);
            preL_.push(dryL - cutL_);
            preR_.push(dryR - cutR_);
            float wetL = 0, wetR = 0;
            earlyTaps(wetL, wetR);
            wetL *= early;
            wetR *= early;
            tail(preL_.tap(predelay_ + 1), preR_.tap(predelay_ + 1), wetL, wetR);
            stereo[n * 2] = dryL * (1.0f - mix) + wetL * mix;
            stereo[n * 2 + 1] = dryR * (1.0f - mix) + wetR * mix;
        }
    }

    void reset() override {
        allocate();
        update();
    }

protected:
    void update() override {
        const float scale = rate_ / 48000.0f * at(1);
        for (int i = 0; i < kLines; ++i) {
            length_[i] = (float)kLineLength[i] * scale;
            /* every line loses 60 dB after `decay` seconds */
            gain_[i] = std::pow(10.0f, -3.0f * length_[i] / (at(0) * rate_));
        }
        damp_ = 1.0f - std::exp(-2.0f * kPi * std::min(at(2), rate_ * 0.45f) / rate_);
        predelay_ = (size_t)(at(3) * 0.001f * rate_);
        cut_ = 1.0f - std::exp(-2.0f * kPi * at(6) / rate_);
    }

private:
    void allocate() {
        const float scale = rate_ / 48000.0f;
        const size_t pre = (size_t)((kMaxPredelayMs + 60.0f) * 0.001f * rate_) + 2;
        preL_.resize(pre);
        preR_.resize(pre);
        for (int i = 0; i < kLines; ++i) {
            lines_[i].resize((size_t)((float)kLineLength[i] * scale * kMaxSize + kModDepth) + 4);
            low_[i] = 0.0f;
        }
        for (int i = 0; i < kDiffusers; ++i) {
            left_[i].length = (size_t)((float)kDiffuserL[i] * scale) + 1;
            right_[i].length = (size_t)((float)kDiffuserR[i] * scale) + 1;
            left_[i].line.resize(left_[i].length + 2);
            right_[i].line.resize(right_[i].length + 2);
        }
        cutL_ = cutR_ = 0.0f;
        phase_ = 0.0f;
    }

    void earlyTaps(float &l, float &r) const {
        for (int i = 0; i < 6; ++i) {
            const size_t at_ = predelay_ + (size_t)(kEarlyMs[i] * 0.001f * rate_);
            const float g = 0.7f - 0.09f * (float)i;
            (i % 2 ? r : l) += preL_.tap(at_) * g;
            (i % 2 ? l : r) += preR_.tap(at_ + 37) * g;
        }
    }

    void tail(float inL, float inR, float &wetL, float &wetR) {
        for (int i = 0; i < kDiffusers; ++i) {
            inL = left_[i].process(inL);
            inR = right_[i].process(inR);
        }
        phase_ += 2.0f * kPi * 0.6f / rate_;
        if (phase_ > 2.0f * kPi) phase_ -= 2.0f * kPi;
        const float mod = std::sin(phase_) * kModDepth;

        float x[kLines];
        for (int i = 0; i < kLines; ++i) {
            const float out = i < 2 ? lines_[i].tapFraction(length_[i] + (i ? -mod : mod))
                                    : lines_[i].tap((size_t)length_[i]);
            low_[i] += damp_ * (out - low_[i]);
            x[i] = low_[i] * gain_[i];
        }
        wetL += (x[0] - x[2] + x[4] - x[6]) * 0.5f;
        wetR += (x[1] - x[3] + x[5] - x[7]) * 0.5f;
        hadamard(x);
        for (int i = 0; i < kLines; ++i) {
            float in = x[i] + (i % 2 ? inR : inL) * 0.5f;
            lines_[i].push(std::fabs(in) < 1e-20f ? 0.0f : in);
        }
    }

    float rate_;
    DelayLine preL_, preR_, lines_[kLines];
    Allpass left_[kDiffusers], right_[kDiffusers];
    float length_[kLines] = {}, gain_[kLines] = {}, low_[kLines] = {};
    float damp_ = 1.0f, cut_ = 0.0f, cutL_ = 0.0f, cutR_ = 0.0f, phase_ = 0.0f;
    size_t predelay_ = 0;
};

} // namespace

std::unique_ptr<Effect> makeReverb(const auljson::Value &, const Context &context, std::string &) {
    return std::unique_ptr<Effect>(new Reverb(context.sampleRate));
}

} // namespace aul::fx
