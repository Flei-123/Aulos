// SPDX-License-Identifier: MPL-2.0
// Coarticulation: the mouth does not jump. Shapes (formants, tube) blend over
// tens of milliseconds around each boundary, loudness over a few.
#include "track.h"

#include "det_math.h"

#include <algorithm>
#include <cmath>

namespace aul::voice {
namespace {

constexpr float kShapeMs = 35.0f, kLevelMs = 6.0f, kFrameMs = 5.0f;
constexpr float kVibratoDelayMs = 180.0f;

float mix(float a, float b, float k) { return a + (b - a) * k; }

/* Silence and h have no shape of their own: they take the next sound's. */
const Phone &shapeOwner(const std::vector<Segment> &s, size_t i) {
    for (size_t k = i; k < s.size(); ++k) {
        const PhoneKind kind = s[k].phone->kind;
        if (kind != PhoneKind::Silence && kind != PhoneKind::Aspirate) return *s[k].phone;
    }
    return *s[i].phone;
}

Frame shapeOf(const std::vector<Segment> &s, size_t i, float share) {
    const Phone &p = shapeOwner(s, i);
    Frame f;
    /* diphthongs hold their start, then move */
    const float glide = std::min(1.0f, std::max(0.0f, (share - 0.3f) * 2.0f));
    f.f1 = mix(p.from.f1, p.to.f1, glide);
    f.f2 = mix(p.from.f2, p.to.f2, glide);
    f.f3 = mix(p.from.f3, p.to.f3, glide);
    f.place = p.place;
    f.gap = p.gap;
    f.lips = p.lips;
    f.mouth = s[i].phone->kind == PhoneKind::Silence ? 0.0f : p.mouth;
    f.nasal = p.nasal;
    return f;
}

void levelsOf(const Segment &s, Frame &f) {
    const Phone &p = *s.phone;
    f.noiseHz = p.noiseHz;
    f.noiseWidth = p.noiseWidth;
    switch (s.part) {
        case Part::Closure: f.voice = p.voice; break;
        case Part::Burst: f.frication = p.frication; f.voice = p.voice; break;
        case Part::Breath: f.aspiration = 0.5f; break;
        case Part::Whole:
            f.voice = p.voice;
            f.frication = p.frication;
            if (p.kind == PhoneKind::Aspirate) f.aspiration = 0.6f;
            break;
    }
}

/* How far into the blend with a neighbour time t is: the neighbour and its share. */
float blend(float t, float start, float end, float window, int &neighbour) {
    const float half = std::min(window, (end - start)) * 0.5f;
    if (t - start < half) {
        neighbour = -1;
        return 0.5f * (1.0f - (t - start) / half);
    }
    if (end - t < half) {
        neighbour = 1;
        return 0.5f * (1.0f - (end - t) / half);
    }
    neighbour = 0;
    return 0.0f;
}

void blendShape(Frame &f, const Frame &other, float k) {
    f.f1 = mix(f.f1, other.f1, k);
    f.f2 = mix(f.f2, other.f2, k);
    f.f3 = mix(f.f3, other.f3, k);
    f.place = mix(f.place, other.place, k);
    f.gap = mix(f.gap, other.gap, k);
    f.lips = mix(f.lips, other.lips, k);
    f.mouth = mix(f.mouth, other.mouth, k);
    f.nasal = mix(f.nasal, other.nasal, k);
}

void blendLevels(Frame &f, const Frame &other, float k) {
    f.voice = mix(f.voice, other.voice, k);
    f.aspiration = mix(f.aspiration, other.aspiration, k);
    f.frication = mix(f.frication, other.frication, k);
}

float pitchAt(const std::vector<PitchPoint> &points, float t, size_t &next, float fallback) {
    while (next < points.size() && points[next].ms <= t) ++next;
    if (points.empty()) return fallback;
    if (next == 0) return points.front().hz;
    if (next == points.size()) return points.back().hz;
    const PitchPoint &a = points[next - 1], &b = points[next];
    return mix(a.hz, b.hz, (t - a.ms) / std::max(1.0f, b.ms - a.ms));
}

float vibrato(const Preset &p, float t, float noteStart) {
    const float since = t - noteStart - kVibratoDelayMs;
    if (since <= 0.0f) return 1.0f;
    const float depth = p.vibratoDepth * std::min(1.0f, since / 300.0f);
    return (float)det_semitones(depth * det_sin(kTau * p.vibratoRate * since / 1000.0));
}

Frame frameAt(const std::vector<Segment> &s, size_t i, float t, float start) {
    const float end = start + s[i].ms;
    Frame f = shapeOf(s, i, (t - start) / s[i].ms);
    levelsOf(s[i], f);
    int side = 0;
    float k = blend(t, start, end, kShapeMs * 2.0f, side);
    if (side && i + side < s.size()) blendShape(f, shapeOf(s, i + side, side < 0 ? 1.0f : 0.0f), k);
    k = blend(t, start, end, kLevelMs * 2.0f, side);
    if (side && i + side < s.size()) {
        Frame other = f;
        other.voice = other.aspiration = other.frication = 0.0f;
        levelsOf(s[i + side], other);
        blendLevels(f, other, k);
    }
    return f;
}

} // namespace

std::vector<Frame> buildFrames(const Utterance &u, const Preset &preset) {
    std::vector<Frame> frames;
    const std::vector<Segment> &s = u.segments;
    float start = 0.0f, noteStart = 0.0f;
    size_t i = 0, nextPitch = 0;
    int word = -2;
    for (float t = 0.0f; i < s.size(); t += kFrameMs) {
        while (i < s.size() && t >= start + s[i].ms) start += s[i++].ms;
        if (i == s.size()) break;
        if (s[i].word != word) {
            word = s[i].word;
            noteStart = start;
        }
        Frame f = frameAt(s, i, t, start);
        f.f0 = pitchAt(u.pitch, t, nextPitch, preset.pitch);
        if (u.sung) f.f0 *= vibrato(preset, t, noteStart);
        frames.push_back(f);
    }
    return frames;
}

} // namespace aul::voice
