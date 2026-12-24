// SPDX-License-Identifier: MPL-2.0
// {"type":"eq","bands":[{"type":"peak","freq":3000,"gain":-2,"q":1}]}
#include "core/biquad.h"
#include "factories.h"

namespace aul::fx {
namespace {

class Eq : public Effect {
public:
    Eq(const std::vector<FilterType> &types, uint32_t sampleRate) : types_(types), rate_((float)sampleRate) {
        left_.resize(types.size());
        right_.resize(types.size());
    }

    void addBand(size_t i, float freq, float gain, float q) {
        const std::string n = std::to_string(i);
        declare("freq" + n, freq, 10.0f, 22000.0f);
        declare("gain" + n, gain, -36.0f, 24.0f);
        declare("q" + n, q, 0.05f, 20.0f);
        update();
    }

    void process(float *stereo, uint32_t frames, const float *) override {
        for (size_t band = 0; band < types_.size(); ++band) {
            Biquad &l = left_[band], &r = right_[band];
            for (uint32_t n = 0; n < frames; ++n) {
                stereo[n * 2] = l.process(stereo[n * 2]);
                stereo[n * 2 + 1] = r.process(stereo[n * 2 + 1]);
            }
        }
    }

    void reset() override {
        for (Biquad &b : left_) b.reset();
        for (Biquad &b : right_) b.reset();
    }

protected:
    void update() override {
        for (size_t i = 0; i * 3 + 2 < params().size(); ++i) {
            const float freq = at((int)i * 3), gain = at((int)i * 3 + 1), q = at((int)i * 3 + 2);
            left_[i].set(types_[i], freq, q, gain, rate_);
            right_[i].set(types_[i], freq, q, gain, rate_);
        }
    }

private:
    std::vector<FilterType> types_;
    std::vector<Biquad> left_, right_;
    float rate_;
};

} // namespace

std::unique_ptr<Effect> makeEq(const auljson::Value &spec, const Context &context, std::string &error) {
    const auljson::Value *bands = spec.find("bands");
    if (!bands || !bands->isArray() || bands->array.empty() || bands->array.size() > 8) {
        error = "eq needs \"bands\": an array of 1 to 8 bands";
        return nullptr;
    }
    std::vector<FilterType> types;
    for (const auljson::Value &band : bands->array) {
        FilterType type;
        if (!filterTypeFromName(band.memberString("type", ""), type)) {
            error = "eq band type must be lowpass, highpass, bandpass, peak, lowshelf or highshelf";
            return nullptr;
        }
        types.push_back(type);
    }
    std::unique_ptr<Eq> eq(new Eq(types, context.sampleRate));
    for (size_t i = 0; i < types.size(); ++i) {
        const auljson::Value &band = bands->array[i];
        eq->addBand(i, (float)band.memberNumber("freq", 1000.0), (float)band.memberNumber("gain", 0.0),
                    (float)band.memberNumber("q", 0.707));
    }
    return eq;
}

} // namespace aul::fx
