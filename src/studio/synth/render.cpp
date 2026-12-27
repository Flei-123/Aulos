// SPDX-License-Identifier: MPL-2.0
// Offline synthesis of one patch.
#include "patch.h"

#include <algorithm>

namespace aul::studio {

float Curve::at(float seconds, float length) const {
    if (points.empty()) return 0.0f;
    const float t = relative ? (length > 0 ? seconds / length : 0.0f) : seconds;
    if (t <= points.front().first) return points.front().second;
    for (size_t i = 1; i < points.size(); ++i) {
        if (t > points[i].first) continue;
        const float span = points[i].first - points[i - 1].first;
        const float u = span > 1e-9f ? (t - points[i - 1].first) / span : 1.0f;
        return points[i - 1].second + (points[i].second - points[i - 1].second) * u;
    }
    return points.back().second;
}

namespace {

constexpr int kControl = 32; /* samples between curve and filter updates */

/* Subtracts the step of a naive saw/square around the wrap point, which is
 * where almost all of the aliasing comes from. */
float polyBlep(float t, float dt) {
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

float envelope(const Layer &l, float t, float gate) {
    auto held = [&](float at) {
        if (at < l.attack) return l.attack > 0 ? at / l.attack : 1.0f;
        /* exponential fall towards sustain, like a damped string */
        return l.sustain + (1.0f - l.sustain) * std::exp(-4.0f * (at - l.attack) / l.decay);
    };
    if (t < gate) return held(t);
    const float u = (t - gate) / l.release;
    if (u >= 1.0f) return 0.0f;
    return held(gate) * (1.0f - u) * (1.0f - u);
}

struct Oscillator {
    float phase = 0, modPhase = 0;
    float brown = 0, pink[3] = {0, 0, 0};
    uint32_t seed = 1;

    float noise(Source source) {
        const float white = randomBipolar(seed);
        if (source == Source::White) return white;
        if (source == Source::Brown) {
            brown = (brown + 0.02f * white) / 1.02f;
            return brown * 3.5f;
        }
        /* Paul Kellet's economy pink filter */
        pink[0] = 0.99765f * pink[0] + white * 0.0990460f;
        pink[1] = 0.96300f * pink[1] + white * 0.2965164f;
        pink[2] = 0.57000f * pink[2] + white * 1.0526913f;
        return (pink[0] + pink[1] + pink[2] + white * 0.1848f) * 0.2f;
    }

    float tick(Source source, float freq, float fmRatio, float fmIndex) {
        const float dt = std::min(freq / (float)kRate, 0.49f);
        float out = 0.0f;
        switch (source) {
            case Source::Sine: out = std::sin(2 * kPi * phase); break;
            case Source::Triangle: out = 4.0f * std::fabs(phase - 0.5f) - 1.0f; break;
            case Source::Saw: out = 2.0f * phase - 1.0f - polyBlep(phase, dt); break;
            case Source::Square:
                out = (phase < 0.5f ? 1.0f : -1.0f) + polyBlep(phase, dt) -
                      polyBlep(std::fmod(phase + 0.5f, 1.0f), dt);
                break;
            case Source::Fm:
                out = std::sin(2 * kPi * phase + fmIndex * std::sin(2 * kPi * modPhase));
                modPhase += dt * fmRatio;
                modPhase -= std::floor(modPhase);
                break;
            default: return noise(source);
        }
        phase += dt;
        if (phase >= 1.0f) phase -= 1.0f;
        return out;
    }
};

/* One unison voice of a layer, or the whole resonator / sample. */
struct LayerVoice {
    Oscillator osc;
    float ratio = 1.0f, panOffset = 0.0f;
    Biquad filter;
};

struct Resonator {
    std::vector<Biquad> bands;
    std::vector<float> gains;

    void tune(const std::vector<Mode> &modes, float freq) {
        bands.resize(modes.size());
        gains.resize(modes.size());
        for (size_t i = 0; i < modes.size(); ++i) {
            const float f = clampf(freq * modes[i].ratio, 20.0f, kRate * 0.45f);
            /* a bandpass rings for about Q / (pi f) per neper */
            const float q = clampf(kPi * f * modes[i].decay / 6.9f, 0.5f, 3000.0f);
            bands[i].set(FilterType::BandPass, f, q, 0, (float)kRate);
            gains[i] = modes[i].gain * std::sqrt(q);
        }
    }
    float tick(float in) {
        float sum = 0;
        for (size_t i = 0; i < bands.size(); ++i) sum += bands[i].process(in) * gains[i];
        return sum;
    }
};

struct LayerPlayer {
    const Layer &l;
    float noteHz, velocity, gate, length;
    std::vector<LayerVoice> voices;
    Resonator resonator;
    double samplePos = 0;

    LayerPlayer(const Layer &layer, float hz, float vel, float gateSeconds, uint32_t seed)
        : l(layer), noteHz(hz), velocity(vel), gate(gateSeconds), length(gateSeconds) {
        samplePos = (double)l.sampleStart * kRate;
        const bool noisy = l.source == Source::Resonator || l.source == Source::Sample;
        voices.resize(noisy ? 1 : (size_t)l.voices);
        for (size_t i = 0; i < voices.size(); ++i) {
            const float spread = voices.size() > 1 ? 2.0f * i / (voices.size() - 1) - 1.0f : 0.0f;
            voices[i].osc.seed = seed * 2654435761u + (uint32_t)i + 1u;
            /* free running phases, otherwise every attack sounds identical */
            voices[i].osc.phase = voices.size() > 1 ? randomUnit(voices[i].osc.seed) : 0.0f;
            voices[i].ratio = std::pow(2.0f, spread * l.detune / 1200.0f);
            voices[i].panOffset = spread * l.width;
        }
    }

    float frequency(float t) const {
        float f = l.freq.at(t, length) * (noteHz > 0 ? noteHz : 1.0f) * std::pow(2.0f, l.semitones / 12.0f);
        if (l.vibratoCents > 0 && t > l.vibratoDelay) {
            const float fade = std::min(1.0f, (t - l.vibratoDelay) * 2.0f);
            f *= std::pow(2.0f, fade * l.vibratoCents * std::sin(2 * kPi * l.vibratoRate * t) / 1200.0f);
        }
        return f;
    }

    float cutoff(float t) const {
        float c = l.cutoff.at(t, length);
        if (noteHz > 0) c *= std::pow(noteHz / 261.63f, l.keytrack) * (0.55f + 0.45f * velocity);
        float octaves = 0;
        if (l.filterEnv != 0) {
            const float env = t < l.filterAttack ? t / std::max(l.filterAttack, 1e-4f)
                                                 : std::exp(-4.0f * (t - l.filterAttack) / l.filterDecay);
            octaves += l.filterEnv * env;
        }
        if (l.lfoDepth > 0) octaves += l.lfoDepth * std::sin(2 * kPi * l.lfoRate * t);
        return c * std::pow(2.0f, octaves);
    }

    void control(float t) {
        if (l.filtered) {
            const float c = cutoff(t);
            for (LayerVoice &v : voices) v.filter.set(l.filter, c, l.q, 0, (float)kRate);
        }
        if (l.source == Source::Resonator) resonator.tune(l.modes, frequency(t));
    }

    float sourceSample(LayerVoice &v, float t, float freq, float &right) {
        if (l.source == Source::Sample) {
            const size_t i = (size_t)samplePos;
            if (i + 1 >= l.sample.frames()) { right = 0; return 0; }
            const float f = (float)(samplePos - (double)i);
            const float *d = &l.sample.data[i * 2];
            samplePos += freq; /* for samples freq is the playback rate */
            right = d[1] + (d[3] - d[1]) * f;
            return d[0] + (d[2] - d[0]) * f;
        }
        float x;
        if (l.source == Source::Resonator) {
            const float hit = t < l.excite ? v.osc.noise(Source::White) * (1.0f - t / l.excite) : 0.0f;
            x = resonator.tick(hit);
        } else {
            x = v.osc.tick(l.source, freq * v.ratio, l.fmRatio, l.fmIndex.at(t, length));
        }
        right = x;
        return x;
    }

    /* adds frames to out; gain is the linear layer and velocity gain */
    void render(Clip &out, size_t start, size_t frames, float gain) {
        const float drive = dbToGain(l.drive), norm = 1.0f / std::tanh(std::max(drive, 1.0f));
        const float unison = 1.0f / std::sqrt((float)voices.size());
        float freq = 0, amp = 0, pan = 0;
        for (size_t n = 0; n < frames; ++n) {
            const float t = (float)n / kRate;
            if (n % kControl == 0) {
                control(t);
                freq = frequency(t);
                amp = l.amp.at(t, length);
                pan = l.pan.at(t, length);
            }
            float sumL = 0, sumR = 0;
            for (LayerVoice &v : voices) {
                float r, x = sourceSample(v, t, freq, r);
                if (l.filtered) {
                    x = v.filter.process(x);
                    r = l.source == Source::Sample ? r : x;
                }
                const float p = clampf(pan + v.panOffset, -1.0f, 1.0f);
                sumL += x * std::min(1.0f, 1.0f - p);
                sumR += r * std::min(1.0f, 1.0f + p);
            }
            float env = envelope(l, t, gate) * amp;
            if (l.gateRate > 0) {
                const float u = std::fmod(t * l.gateRate, 1.0f);
                /* 3 ms edges: a hard chop clicks */
                const float edge = 0.003f * l.gateRate;
                env *= clampf(std::min(u / edge, (l.gateDuty - u) / edge), 0.0f, 1.0f);
            }
            sumL *= unison * env;
            sumR *= unison * env;
            if (l.drive > 0) {
                sumL = std::tanh(sumL * drive) * norm;
                sumR = std::tanh(sumR * drive) * norm;
            }
            out.data[(start + n) * 2] += sumL * gain;
            out.data[(start + n) * 2 + 1] += sumR * gain;
        }
    }
};

} // namespace

void renderPatch(const Patch &patch, float noteHz, float gateSeconds, float velocity, uint32_t seed,
                 Clip &out, size_t start) {
    for (size_t i = 0; i < patch.layers.size(); ++i) {
        const Layer &l = patch.layers[i];
        float gate = l.length > 0 ? l.length : std::max(0.0f, gateSeconds - l.at);
        /* a ringing source outlives its gate by its longest partial */
        float ring = 0;
        for (const Mode &m : l.modes) ring = std::max(ring, m.decay);
        const size_t frames = (size_t)((gate + l.release + ring) * kRate);
        const size_t from = start + (size_t)(l.at * kRate);
        out.grow(from + frames);
        LayerPlayer player(l, noteHz, velocity, gate, seed + (uint32_t)i * 7919u);
        player.render(out, from, frames, dbToGain(l.gain + patch.gain) * std::pow(velocity, 1.4f));
    }
}

} // namespace aul::studio
