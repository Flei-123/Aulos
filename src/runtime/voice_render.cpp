// SPDX-License-Identifier: MPL-2.0
// Audio thread: applying commands and mixing voices into their buses.
#include "system.h"

#include <algorithm>
#include <cmath>

namespace aul {
namespace {

constexpr float kSpeedOfSound = 343.0f;

void stopVoice(aul_system *sys, uint32_t slot, Voice &v, float fadeSeconds) {
    if (fadeSeconds <= 0.0f) {
        endVoice(sys, slot, v);
    } else {
        v.stopping = true;
        v.fadeDelta = -1.0f / (fadeSeconds * (float)sys->sampleRate);
    }
}

void startVoice(aul_system *sys, const Command &cmd) {
    /* A start on an already playing slot is a steal: just overwrite. No
     * reclaim is pushed for the old voice, so the slot stays owned. */
    Voice &v = sys->voices[cmd.slot];
    if (v.playing && v.stream >= 0) sys->streams.release(v.stream);
    v = Voice();
    v.stream     = cmd.stream;
    v.playing    = true;
    v.generation = cmd.generation;
    v.eventId    = cmd.a;
    v.sampleId   = cmd.b;
    v.baseVolume = cmd.f0;
    v.basePitch  = cmd.f1;
    v.position   = Vec3{cmd.px, cmd.py, cmd.pz};
    v.velocity   = Vec3{cmd.vx, cmd.vy, cmd.vz};

    const EventDef &def = sys->events[(size_t)cmd.a];
    v.bus     = (cmd.busOverride >= 0 && (size_t)cmd.busOverride < sys->mix.buses.size())
                ? cmd.busOverride : def.bus;
    v.loop    = def.loop;
    v.spatial = def.spatial;
    for (size_t p = 0; p < def.params.size() && p < kMaxParams; ++p)
        v.paramValues[p] = def.params[p].defaultValue;
}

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

struct Targets {
    float gainL, gainR;
    double pitch;
    float cutoff;
};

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

/* Per block gains, pitch and filter cutoff for one voice. */
Targets voiceTargets(const aul_system *sys, const Voice &v, const EventDef &def, bool stereoSource) {
    float volume = v.baseVolume * v.userVolume * v.fade;
    double pitch = (double)v.basePitch * (double)v.userPitch;
    float cutoff = def.lowpassHz;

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

/* A decoded sample held in memory, read with linear interpolation. */
struct SampleReader {
    const Sample &smp;
    bool loop;

    uint32_t channels() const { return smp.channels; }

    bool read(Voice &v, float &left, float &right) const {
        const uint64_t frames = smp.frames;
        if (v.cursor >= (double)frames) {
            if (!loop) return false;
            v.cursor -= (double)frames;
            if (v.cursor < 0.0) v.cursor = 0.0;
        }
        uint64_t i0 = (uint64_t)v.cursor;
        uint64_t i1 = i0 + 1;
        if (i1 >= frames) i1 = loop ? 0 : i0;
        float frac = (float)(v.cursor - (double)i0);
        const uint32_t ch = smp.channels;
        if (ch == 1) {
            float a = smp.data[(size_t)i0];
            float b = smp.data[(size_t)i1];
            left = right = a + (b - a) * frac;
        } else {
            float a0 = smp.data[(size_t)(i0 * ch + 0)];
            float b0 = smp.data[(size_t)(i1 * ch + 0)];
            float a1 = smp.data[(size_t)(i0 * ch + 1)];
            float b1 = smp.data[(size_t)(i1 * ch + 1)];
            left  = a0 + (b0 - a0) * frac;
            right = a1 + (b1 - a1) * frac;
        }
        return true;
    }

    void advance(Voice &v, double pitch) const { v.cursor += pitch; }
};

/* The same reading rule over a ring that a worker thread keeps filling. */
struct StreamReader {
    StreamPool &pool;
    const int slot;
    bool starved = false;

    uint32_t channels() const { return pool.channels(slot); }

    bool read(Voice &v, float &left, float &right) {
        const uint32_t ready = pool.available(slot);
        const bool ended = pool.ended(slot);
        starved = !ended && ready < 2;
        if (starved) {
            pool.underruns.fetch_add(1, std::memory_order_relaxed);
            left = right = 0.0f;
            return true;
        }
        if (ready == 0) return false;
        const float *a = pool.frame(slot, 0);
        const float *b = pool.frame(slot, ready > 1 ? 1 : 0);
        const float frac = (float)v.cursor;
        left = a[0] + (b[0] - a[0]) * frac;
        right = a[1] + (b[1] - a[1]) * frac;
        return true;
    }

    void advance(Voice &v, double pitch) {
        if (starved) return;
        v.cursor += pitch;
        uint32_t whole = (uint32_t)v.cursor;
        v.cursor -= whole;
        pool.consume(slot, std::min(whole, pool.available(slot)));
    }
};

struct LowPass {
    bool active = false;
    float a = 1.0f;

    LowPass(float cutoff, double sampleRate) {
        active = cutoff < (float)(sampleRate * 0.45);
        if (!active) return;
        float fc = clampf(cutoff, 20.0f, (float)(sampleRate * 0.45));
        a = 1.0f - std::exp(-2.0f * kPi * fc / (float)sampleRate);
    }

    /* A mono source feeds both sides with the same signal, so the right hand
     * filter would compute a bit identical result. Running one chain and
     * copying it halves the filter cost. */
    void run(Voice &v, uint32_t channels, float &left, float &right) const {
        v.lpStateL  += a * (left - v.lpStateL);
        v.lpState2L += a * (v.lpStateL - v.lpState2L);
        if (channels == 1) {
            left = right = v.lpState2L;
            return;
        }
        v.lpStateR  += a * (right - v.lpStateR);
        v.lpState2R += a * (v.lpStateR - v.lpState2R);
        left  = v.lpState2L;
        right = v.lpState2R;
    }
};

/* Returns true when the voice has finished. */
template <class Reader>
bool mixVoice(Voice &v, Reader reader, const Targets &t, const LowPass &filter, float *dst,
              uint32_t frames) {
    if (!v.gainPrimed) {
        v.gainL = t.gainL;
        v.gainR = t.gainR;
        v.gainPrimed = true;
    }
    const float stepL = (t.gainL - v.gainL) / (float)frames;
    const float stepR = (t.gainR - v.gainR) / (float)frames;

    /* locals: stores through dst could alias the voice and force reloads */
    float gainL = v.gainL, gainR = v.gainR;
    bool finished = true;
    for (uint32_t n = 0; n < frames; ++n) {
        float left, right;
        if (!reader.read(v, left, right)) break;
        if (filter.active) filter.run(v, reader.channels(), left, right);

        gainL += stepL;
        gainR += stepR;
        dst[n * 2 + 0] += left  * gainL;
        dst[n * 2 + 1] += right * gainR;
        reader.advance(v, t.pitch);

        if (v.stopping) {
            v.fade += v.fadeDelta;
            if (v.fade <= 0.0f) {
                v.fade = 0.0f;
                break;
            }
        }
        if (n + 1 == frames) finished = false;
    }
    v.gainL = gainL;
    v.gainR = gainR;
    return finished;
}

} // namespace

void endVoice(aul_system *sys, uint32_t slot, Voice &v) {
    v.playing = false;
    if (v.stream >= 0) sys->streams.release(v.stream);
    v.stream = -1;
    sys->reclaims.push(Reclaim{slot, v.generation});
}

void processCommands(aul_system *sys) {
    Command cmd;
    while (sys->commands.pop(cmd)) {
        if (cmd.type == CMD_STOP_ALL) {
            for (uint32_t i = 0; i < sys->maxVoices; ++i)
                if (sys->voices[i].playing) stopVoice(sys, i, sys->voices[i], cmd.f0);
            continue;
        }
        if (cmd.type == CMD_SET_EFFECT) {
            sys->mix.buses[cmd.slot]->effects[(size_t)cmd.a]->set(cmd.b, cmd.f0);
            continue;
        }
        if (cmd.type >= CMD_MUSIC_INTENSITY) {
            musicCommand(sys, cmd);
            continue;
        }
        if (cmd.slot >= sys->maxVoices) continue;
        if (cmd.type == CMD_START) {
            startVoice(sys, cmd);
            continue;
        }

        /* every other command targets a live voice of a matching generation */
        Voice &v = sys->voices[cmd.slot];
        if (!v.playing || v.generation != cmd.generation) continue;
        switch (cmd.type) {
            case CMD_STOP: stopVoice(sys, cmd.slot, v, cmd.f0); break;
            case CMD_SET_POSITION:
                v.position = Vec3{cmd.px, cmd.py, cmd.pz};
                v.velocity = Vec3{cmd.vx, cmd.vy, cmd.vz};
                break;
            case CMD_SET_VOLUME: v.userVolume = cmd.f0; break;
            case CMD_SET_PITCH:  v.userPitch = cmd.f0; break;
            case CMD_SET_PARAM:
                if (cmd.a >= 0 && cmd.a < (int)kMaxParams) v.paramValues[cmd.a] = cmd.f0;
                break;
            default: break;
        }
    }
}

void renderVoices(aul_system *sys, uint32_t frames, uint32_t &activeCount) {
    const double sampleRate = (double)sys->sampleRate;
    for (uint32_t i = 0; i < sys->maxVoices; ++i) {
        Voice &v = sys->voices[i];
        if (!v.playing) continue;
        ++activeCount;

        const EventDef &def = sys->events[(size_t)v.eventId];
        const bool streamed = v.stream >= 0;
        const uint32_t channels = streamed ? sys->streams.channels(v.stream)
                                           : sys->samples[(size_t)v.sampleId].channels;
        const Targets t = voiceTargets(sys, v, def, channels >= 2);
        const LowPass filter(t.cutoff, sampleRate);
        float *dst = sys->mix.buses[(size_t)v.bus]->buffer.data();

        const bool finished =
            streamed ? mixVoice(v, StreamReader{sys->streams, v.stream}, t, filter, dst, frames)
                     : mixVoice(v, SampleReader{sys->samples[(size_t)v.sampleId], v.loop}, t, filter,
                                dst, frames);
        if (finished) endVoice(sys, i, v);
    }
}

} // namespace aul
