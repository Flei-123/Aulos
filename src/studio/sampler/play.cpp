// SPDX-License-Identifier: MPL-2.0
// Region choice and resampled playback.
#include "sampler.h"

#include "core/files.h"
#include "core/math.h"

#include <algorithm>
#include <cstdlib>

namespace aul::studio {
namespace {

/* 4 point Hermite: far less dull and grainy than linear interpolation when a
 * recording is shifted by a few semitones */
float hermite(float a, float b, float c, float d, float t) {
    const float c1 = 0.5f * (c - a);
    const float c2 = a - 2.5f * b + 2.0f * c - 0.5f * d;
    const float c3 = 0.5f * (d - a) + 1.5f * (b - c);
    return ((c3 * t + c2) * t + c1) * t + b;
}

void readFrame(const Clip &clip, double cursor, float &left, float &right) {
    const size_t frames = clip.frames(), i = (size_t)cursor;
    const float t = (float)(cursor - (double)i);
    const size_t i0 = i > 0 ? i - 1 : 0, i2 = std::min(i + 1, frames - 1), i3 = std::min(i + 2, frames - 1);
    const float *d = clip.data.data();
    left = hermite(d[i0 * 2], d[i * 2], d[i2 * 2], d[i3 * 2], t);
    right = hermite(d[i0 * 2 + 1], d[i * 2 + 1], d[i2 * 2 + 1], d[i3 * 2 + 1], t);
}

float envelope(const Region &r, float t) {
    if (t < r.attack) return t / r.attack;
    const float held = t - r.attack - r.hold;
    const float sustain = r.sustain / 100.0f;
    if (held <= 0 || r.decay <= 0) return r.decay <= 0 && held > 0 ? sustain : 1.0f;
    return sustain + (1.0f - sustain) * std::exp(-4.0f * held / r.decay);
}

/* sample file frames -> clip frames, with a fallback loop for loopEnd 0 */
void loopBounds(const Region &r, const Loaded &s, double &from, double &to, double &fade) {
    const double frames = (double)s.clip.frames();
    from = r.loopStart * s.rateScale;
    to = r.loopEnd > r.loopStart ? r.loopEnd * s.rateScale : frames - 1;
    to = std::min(to, frames - 2);
    fade = std::min((double)r.loopCrossfade * kRate, std::min(from, (to - from) * 0.5));
}

} // namespace

void SampledInstrument::keyRange(int &low, int &high) const {
    low = 127;
    high = 0;
    for (const Region &r : regions_) {
        low = std::min(low, r.lokey);
        high = std::max(high, r.hikey);
    }
}

/* Exact matches first; otherwise the region whose recording is nearest, so a
 * note just outside the recorded range is transposed instead of dropped. */
const Region *SampledInstrument::pick(int midi, int velocity, uint32_t turn, float random) const {
    const Region *best = nullptr;
    long bestCost = 0;
    for (const Region &r : regions_) {
        const bool keyOk = midi >= r.lokey && midi <= r.hikey;
        const long keyCost = keyOk ? 0 : 1000 + std::abs(midi - r.center);
        const long velCost = velocity < r.lovel ? r.lovel - velocity : std::max(0, velocity - r.hivel);
        const long turnCost = (int)(turn % (uint32_t)r.seqLength) + 1 == r.seqPosition ? 0 : 1;
        const long randCost = random >= r.lorand && random < r.hirand ? 0 : 1;
        const long cost = keyCost * 100000 + velCost * 100 + std::abs(midi - r.center) * 10 + turnCost + randCost;
        if (!best || cost < bestCost) {
            best = &r;
            bestCost = cost;
        }
    }
    return best;
}

const Loaded *SampledInstrument::sample(const std::string &path, std::string &error) {
    auto it = cache_.find(path);
    if (it != cache_.end()) return it->second.get();
    std::unique_ptr<Loaded> loaded(new Loaded());
    std::vector<uint8_t> bytes;
    const uint32_t rate = FileSource().readAll(path, bytes) ? sourceRate(bytes) : 0;
    if (!rate || !readClip(path, loaded->clip) || loaded->clip.frames() < 4) {
        error = "cannot decode sample " + path;
        return nullptr;
    }
    loaded->rateScale = (double)kRate / (double)rate;
    return (cache_[path] = std::move(loaded)).get();
}

bool SampledInstrument::play(int midi, float velocity, float gateSeconds, uint32_t turn, uint32_t random,
                             Clip &out, size_t start, float gain, std::string &error) {
    const int v = (int)clampf(velocity * 127.0f, 1.0f, 127.0f);
    const Region *r = pick(midi, v, turn, (float)(random % 1000u) / 1000.0f);
    if (!r) return false;
    const Loaded *s = sample(r->sample, error);
    if (!s) return false;

    const double ratio = std::pow(2.0, (midi - r->center) / 12.0 + r->tune / 1200.0);
    double from = 0, to = 0, fade = 0;
    if (r->loop) loopBounds(*r, *s, from, to, fade);
    const bool loop = r->loop && to - from > 64;
    const size_t total = (size_t)((gateSeconds + r->release) * kRate);
    out.grow(start + total);

    const float level = gain * dbToGain(r->volume);
    const float panL = std::min(1.0f, 1.0f - r->pan), panR = std::min(1.0f, 1.0f + r->pan);
    double cursor = r->offset * s->rateScale;
    for (size_t n = 0; n < total; ++n) {
        if (loop && cursor >= to) cursor -= to - from;
        if (cursor >= (double)(s->clip.frames() - 1)) break;
        float left, right;
        readFrame(s->clip, cursor, left, right);
        if (loop && fade > 1 && cursor > to - fade) {
            /* blend into what precedes the loop start, so the jump is seamless */
            const float u = (float)((cursor - (to - fade)) / fade);
            float l2, r2;
            readFrame(s->clip, cursor - (to - from), l2, r2);
            const float a = std::cos(u * kPi * 0.5f), b = std::sin(u * kPi * 0.5f);
            left = left * a + l2 * b;
            right = right * a + r2 * b;
        }
        const float t = (float)n / kRate;
        float env = envelope(*r, std::min(t, gateSeconds));
        if (t > gateSeconds) {
            const float u = 1.0f - (t - gateSeconds) / r->release;
            env *= u > 0 ? u * u : 0;
        }
        out.data[(start + n) * 2] += left * env * level * panL;
        out.data[(start + n) * 2 + 1] += right * env * level * panR;
        cursor += ratio;
    }
    return true;
}

} // namespace aul::studio
