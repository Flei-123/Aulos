// SPDX-License-Identifier: MPL-2.0
#include "placement.h"

#include <algorithm>
#include <cmath>

namespace aul {
namespace {

constexpr float kSpeedOfSound = 343.0f;
constexpr float kOpenHz = 22000.0f;
/* fully occluded: what is left of the highs and of the loudness */
constexpr float kOccludedHz = 650.0f;
constexpr float kOccludedLoss = 0.55f;

float evaluateCurve(const std::vector<std::pair<float, float>> &curve, float x, float fallback) {
    if (curve.empty()) return fallback;
    if (x <= curve.front().first) return curve.front().second;
    if (x >= curve.back().first)  return curve.back().second;
    for (size_t i = 1; i < curve.size(); ++i) {
        if (x <= curve[i].first) {
            float x0 = curve[i - 1].first, y0 = curve[i - 1].second;
            float x1 = curve[i].first,     y1 = curve[i].second;
            float span = x1 - x0;
            if (span <= 1e-9f) return y1;
            float t = (x - x0) / span;
            return y0 + (y1 - y0) * t;
        }
    }
    return curve.back().second;
}

struct Placement {
    float attenuation = 1.0f;
    float panL = 0.70710678f, panR = 0.70710678f;
    float doppler = 1.0f;
};

Vec3 loadVec(const std::atomic<float> &x, const std::atomic<float> &y, const std::atomic<float> &z) {
    return Vec3{x.load(std::memory_order_relaxed), y.load(std::memory_order_relaxed),
                z.load(std::memory_order_relaxed)};
}

Placement place(const aul_system *sys, const Voice &v, const EventDef &def) {
    Placement out;
    Vec3 listenerPos = loadVec(sys->lx, sys->ly, sys->lz);
    Vec3 forward = loadVec(sys->fx, sys->fy, sys->fz);
    Vec3 up = loadVec(sys->ux, sys->uy, sys->uz);

    Vec3 rel = sub(v.position, listenerPos);
    float distance = length(rel);

    float d = clampf(distance, def.minDistance, def.maxDistance);
    if (def.rolloff == 1) {
        float span = def.maxDistance - def.minDistance;
        out.attenuation = span <= 1e-6f ? 1.0f : (def.maxDistance - d) / span;
    } else {
        out.attenuation = def.minDistance /
                          (def.minDistance + def.rolloffFactor * (d - def.minDistance));
    }
    out.attenuation = clampf(out.attenuation, 0.0f, 1.0f);

    Vec3 right = normalized(cross(normalized(forward), normalized(up)));
    float pan = 0.0f;
    if (distance > 1e-5f) pan = clampf(dot(rel, right) / distance, -1.0f, 1.0f);
    float angle = (pan + 1.0f) * (kPi * 0.25f);
    out.panL = std::cos(angle);
    out.panR = std::sin(angle);

    if (def.doppler > 0.0f) {
        Vec3 listenerVel = loadVec(sys->lvx, sys->lvy, sys->lvz);
        /* Direction from the SOURCE towards the LISTENER. Using the opposite
         * vector flips the effect: an approaching car would drop in pitch
         * instead of rising. Measured with tools/analyse_demo.py. */
        Vec3 dir = normalized(sub(listenerPos, v.position));
        float num = kSpeedOfSound - def.doppler * dot(dir, listenerVel);
        float den = kSpeedOfSound - def.doppler * dot(dir, v.velocity);
        if (den > 1e-3f && num > 1e-3f) out.doppler = clampf(num / den, 0.25f, 4.0f);
    }
    return out;
}

} // namespace

/* Per block gains, pitch and filter cutoff for one voice. */
Targets voiceTargets(const aul_system *sys, const Voice &v, const EventDef &def, bool stereoSource) {
    /* a wall takes some loudness and much more of the highs */
    float volume = v.baseVolume * v.userVolume * v.fade * (1.0f - kOccludedLoss * v.occlusion);
    double pitch = (double)v.basePitch * (double)v.userPitch;
    float cutoff = def.lowpassHz;
    if (v.occlusion > 0.0f)
        cutoff = std::min(cutoff, kOpenHz * std::pow(kOccludedHz / kOpenHz, v.occlusion));

    for (size_t p = 0; p < def.params.size() && p < kMaxParams; ++p) {
        const ParamMapping &m = def.params[p];
        float mapped = evaluateCurve(m.curve, v.paramValues[p], 1.0f);
        if (m.target == PARAM_VOLUME)       volume *= mapped;
        else if (m.target == PARAM_PITCH)   pitch  *= (double)mapped;
        else if (m.target == PARAM_LOWPASS) cutoff = std::min(cutoff, mapped);
    }

    Placement where;
    if (v.spatial) {
        where = place(sys, v, def);
        volume *= where.attenuation;
        pitch *= (double)where.doppler;
    } else if (stereoSource) {
        /* A stereo file already carries its own image. Folding the centre pan
         * law over it would quietly cost 3 dB, so 2D stereo passes at unity. */
        where.panL = where.panR = 1.0f;
    }

    pitch = pitch < 0.01 ? 0.01 : (pitch > 16.0 ? 16.0 : pitch);
    return Targets{volume * where.panL, volume * where.panR, pitch, cutoff};
}

} // namespace aul
