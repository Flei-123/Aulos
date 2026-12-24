// SPDX-License-Identifier: MPL-2.0
// One effect interface for the live mixer and the offline renderer.
#ifndef AUL_FX_EFFECT_H
#define AUL_FX_EFFECT_H

#include "core/json.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace aul::fx {

struct ParamSpec {
    std::string name;
    float value, min, max;
};

/* Built on a game thread (may allocate); process() and set() run on the audio
 * thread and must never allocate or lock. */
class Effect {
public:
    virtual ~Effect() = default;

    /* stereo is interleaved and processed in place; key is the sidechain
     * signal of the same length, or null */
    virtual void process(float *stereo, uint32_t frames, const float *key) = 0;
    virtual void reset() = 0;

    int paramIndex(const std::string &name) const {
        for (size_t i = 0; i < params_.size(); ++i)
            if (params_[i].name == name) return (int)i;
        return -1;
    }
    void set(int index, float value) {
        if (index < 0 || index >= (int)params_.size() || !(value == value)) return;
        ParamSpec &p = params_[(size_t)index];
        p.value = value < p.min ? p.min : (value > p.max ? p.max : value);
        update();
    }
    const std::vector<ParamSpec> &params() const { return params_; }

    std::string sidechain; /* bus whose signal drives the detector */

protected:
    int declare(const std::string &name, float value, float min, float max) {
        params_.push_back({name, value, min, max});
        return (int)params_.size() - 1;
    }
    float at(int index) const { return params_[(size_t)index].value; }
    virtual void update() {}

private:
    std::vector<ParamSpec> params_;
};

struct Context {
    uint32_t sampleRate = 48000;
    /* loads an impulse response as interleaved float at sampleRate */
    std::function<bool(const std::string &path, std::vector<float> &data, uint32_t &channels)> loadAudio;
};

/* {"type":"reverb","decay":2.5,...}. Unknown keys are errors: a silently
 * ignored typo would be undiagnosable for whoever writes the spec. */
std::unique_ptr<Effect> create(const auljson::Value &spec, const Context &context, std::string &error);

} // namespace aul::fx

#endif
