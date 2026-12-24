// SPDX-License-Identifier: MPL-2.0
#include "perform.h"

#include "core/math.h"

#include <algorithm>
#include <map>

namespace aul::studio {
namespace {

constexpr float kRingSeconds = 30.0f;  /* "until the recording ends" */
constexpr float kDynDbPerUnit = 22.0f; /* pp .. ff spans about 15 dB */
constexpr float kDynRef = 0.65f;       /* mf plays at unity */

float levelAt(const std::vector<DynPoint> &dyn, double beat) {
    if (dyn.empty()) return kDynRef;
    if (beat <= dyn.front().beat) return dyn.front().level;
    for (size_t i = 1; i < dyn.size(); ++i) {
        if (beat > dyn[i].beat) continue;
        const double span = dyn[i].beat - dyn[i - 1].beat;
        const float u = span > 1e-9 ? (float)((beat - dyn[i - 1].beat) / span) : 1.0f;
        return dyn[i - 1].level + (dyn[i].level - dyn[i - 1].level) * u;
    }
    return dyn.back().level;
}

void applyDynamics(const Score &score, const Track &track, Clip &clip) {
    std::vector<std::pair<size_t, float>> points; /* frame, level */
    for (const DynPoint &p : track.dyn)
        points.push_back({(size_t)(score.seconds(p.beat) * kRate), p.level});
    if (points.empty()) return;
    size_t next = 0;
    float gain = 1.0f;
    for (size_t i = 0; i < clip.frames(); ++i) {
        if (i % 64 == 0) {
            while (next < points.size() && points[next].first <= i) ++next;
            float level = points.back().second;
            if (next == 0) level = points.front().second;
            else if (next < points.size()) {
                const auto &a = points[next - 1], &b = points[next];
                level = a.second + (b.second - a.second) * (float)(i - a.first) / (float)(b.first - a.first);
            }
            gain = dbToGain((level - kDynRef) * kDynDbPerUnit);
        }
        clip.data[i * 2] *= gain;
        clip.data[i * 2 + 1] *= gain;
    }
}

struct Performer {
    const Score &score;
    Orchestra &orchestra;
    const std::string &baseDir;
    std::map<std::string, Player> drums;
    std::map<std::string, Player> arts;
    std::map<std::string, uint32_t> turns; /* round robin per key */

    bool playerFor(const Track &track, const Note &note, Player &out, std::string &error) {
        const bool drum = !note.drum.empty();
        const std::string key = drum ? note.drum : note.art;
        auto &cache = drum ? drums : arts;
        auto it = cache.find(key);
        if (it != cache.end()) { out = it->second; return true; }
        const bool ok = drum ? orchestra.drum(note.drum, baseDir, out, error)
                             : orchestra.instrument(track.instrument, note.art, baseDir, out, error);
        if (ok) cache[key] = out;
        return ok;
    }

    bool play(const Track &track, const Note &note, uint32_t seed, DryTrack &out, std::string &error) {
        Player player;
        if (!playerFor(track, note, player, error)) return false;
        const float early = (randomBipolar(seed) + randomBipolar(seed) + randomBipolar(seed)) * 0.58f;
        const float touch = 1.0f + randomBipolar(seed) * score.humanizeVel;
        const double onBeat = score.seconds(note.beat);
        const double at = std::max(0.0, onBeat + early * score.humanizeMs * 0.001 - player.lead);
        /* the early start of a bowed note must not shorten it */
        const float gate = (float)((score.seconds(note.beat + note.beats) - onBeat) * note.length) + player.lead;
        const float level = levelAt(track.dyn, note.beat);
        const size_t start = (size_t)(at * kRate);
        const float gain = std::pow(note.accent, 1.3f) * touch;
        if (player.sampled) {
            const float velocity = clampf(level * note.accent * touch, 0.05f, 1.0f);
            const float held = player.ring ? kRingSeconds : std::max(gate, 0.18f);
            const uint32_t turn = turns[note.drum + std::to_string(note.midi)]++;
            return player.sampled->play(note.midi, velocity, held, turn, nextRandom(seed), out.audio, start,
                                        gain, error);
        }
        const float hz = note.drum.empty() ? 440.0f * std::pow(2.0f, (note.midi - 69) / 12.0f) : 0.0f;
        const float velocity = clampf((0.45f + 0.55f * level) * gain, 0.05f, 1.3f);
        renderPatch(*player.patch, hz, gate, velocity, nextRandom(seed), out.audio, start);
        return true;
    }
};

} // namespace

bool performTrack(const Score &score, const Track &track, size_t trackIndex, Orchestra &orchestra,
                  const std::string &baseDir, DryTrack &out, std::string &error) {
    Performer performer{score, orchestra, baseDir, {}, {}, {}};
    for (size_t i = 0; i < track.notes.size(); ++i) {
        const uint32_t seed = score.seed * 2654435761u ^ (uint32_t)(trackIndex * 131071u + i + 1u);
        if (!performer.play(track, track.notes[i], seed, out, error)) {
            error = "track " + track.name + ": " + error;
            return false;
        }
    }
    /* the seat of the instrument (or of the first drum) unless the score says */
    Player seat;
    if (!track.notes.empty() && !performer.playerFor(track, track.notes[0], seat, error)) return false;
    const bool drums = !track.notes.empty() && !track.notes[0].drum.empty();
    out.pan = track.pan <= 1.0f ? track.pan : seat.pan;
    out.lowcut = track.lowcut >= 0 ? track.lowcut : seat.lowcut;
    out.send = track.send >= 0 ? track.send : (drums ? 0.18f : 0.28f);
    applyDynamics(score, track, out.audio);
    return true;
}

} // namespace aul::studio
