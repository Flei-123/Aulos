// SPDX-License-Identifier: MPL-2.0
// Track chains, the shared hall, the master bus and the files.
#include "build.h"
#include "game_set.h"
#include "perform.h"

#include "core/math.h"
#include "fx/effect.h"
#include "studio/check/loudness.h"
#include "studio/json_out.h"

#include <algorithm>

namespace aul::studio {
namespace {

fx::Context context(const std::string &baseDir) {
    fx::Context c;
    c.sampleRate = kRate;
    c.loadAudio = [baseDir](const std::string &path, std::vector<float> &data, uint32_t &channels) {
        Clip clip;
        if (!readClip(baseDir + "/" + path, clip)) return false;
        data = std::move(clip.data);
        channels = 2;
        return true;
    };
    return c;
}

/* runs a JSON effect array over a clip; key drives any sidechain */
bool apply(const std::string &json, const std::string &baseDir, Clip &clip, const Clip *key,
           std::string &error) {
    auljson::Value list;
    if (!auljson::parse(json, list, error) || !list.isArray()) {
        error = "effects must be a JSON array: " + json;
        return false;
    }
    Clip padded;
    if (key) {
        padded = *key;
        padded.resize(clip.frames());
    }
    for (const auljson::Value &spec : list.array) {
        std::unique_ptr<fx::Effect> effect = fx::create(spec, context(baseDir), error);
        if (!effect) return false;
        for (size_t at = 0; at < clip.frames(); at += 128) {
            const uint32_t n = (uint32_t)std::min<size_t>(128, clip.frames() - at);
            effect->process(&clip.data[at * 2], n, key ? &padded.data[at * 2] : nullptr);
        }
    }
    return true;
}

std::string highpass(float freq) {
    return "[{\"type\":\"eq\",\"bands\":[{\"type\":\"highpass\",\"freq\":" + number(freq) + "}]}]";
}

void place(Clip &clip, float pan, float width, float gain) {
    for (size_t i = 0; i < clip.frames(); ++i) {
        const float mid = 0.5f * (clip.data[i * 2] + clip.data[i * 2 + 1]);
        const float side = 0.5f * (clip.data[i * 2] - clip.data[i * 2 + 1]) * width;
        clip.data[i * 2] = (mid + side) * std::min(1.0f, 1.0f - pan) * gain;
        clip.data[i * 2 + 1] = (mid - side) * std::min(1.0f, 1.0f + pan) * gain;
    }
}

/* dry track -> stem with its share of the hall */
bool makeStem(const Score &score, const Track &track, DryTrack &dry, const Clip *duckKey,
              const std::string &baseDir, Clip &stem, std::string &error) {
    stem = dry.audio;
    stem.grow(stem.frames() + (size_t)((score.reverbDecay + 1.0f) * kRate));
    if (dry.lowcut > 10 && !apply(highpass(dry.lowcut), baseDir, stem, nullptr, error)) return false;
    if (!track.fx.empty() && !apply(track.fx, baseDir, stem, nullptr, error)) return false;
    if (duckKey) {
        const std::string duck = "[{\"type\":\"compressor\",\"threshold\":-34,\"ratio\":" +
                                 number(1.0 + track.duckDb / 4.0) + ",\"attack\":5,\"release\":220}]";
        if (!apply(duck, baseDir, stem, duckKey, error)) return false;
    }
    place(stem, clampf(dry.pan, -1.0f, 1.0f), track.width, dbToGain(track.gain));
    if (dry.send <= 0) return true;
    Clip wet = stem;
    wet.scale(dry.send);
    const std::string hall = "[{\"type\":\"reverb\",\"mix\":1,\"decay\":" + number(score.reverbDecay) +
                             ",\"predelay\":" + number(score.predelay) + "}]";
    if (!apply(hall, baseDir, wet, nullptr, error)) return false;
    stem.mix(wet, 0);
    return true;
}

/* glue compression, then loudness to target under the true peak ceiling */
bool master(const Score &score, const std::string &baseDir, Clip &mix, float &gain, Loudness &result,
            std::string &error) {
    if (!apply(highpass(28), baseDir, mix, nullptr, error)) return false;
    if (!score.masterFx.empty() && !apply(score.masterFx, baseDir, mix, nullptr, error)) return false;
    const Loudness before = measureLoudness(mix);
    if (before.integrated <= -69) {
        error = "the piece renders as silence";
        return false;
    }
    /* drive the glue compressor at a known level whatever the score's volumes */
    gain = dbToGain((float)(-20.0 - before.integrated));
    mix.scale(gain);
    const std::string glue = "[{\"type\":\"compressor\",\"threshold\":-16,\"ratio\":1.6,\"knee\":8,"
                             "\"attack\":30,\"release\":250}]";
    if (!apply(glue, baseDir, mix, nullptr, error)) return false;

    const Clip glued = mix;
    float makeup = score.lufs - (float)measureLoudness(mix).integrated;
    for (int pass = 0; pass < 3; ++pass) {
        mix = glued;
        mix.scale(dbToGain(makeup));
        limit(mix, score.ceiling);
        result = measureLoudness(mix);
        const float missing = score.lufs - (float)result.integrated;
        if (std::fabs(missing) < 0.3f) break;
        makeup += missing;
    }
    gain *= dbToGain(makeup);
    return true;
}

/* Where the file ends: a cymbal recording rings for a quarter of a minute,
 * so the tail stops once it is inaudible, at the latest after the hall. */
size_t endFrame(const Score &score, const Clip &mix) {
    const size_t length = (size_t)(score.totalSeconds() * kRate);
    if (score.loop) return length;
    const size_t longest = length + (size_t)((score.reverbDecay + 2.0f) * kRate);
    const float floor = mix.peak() * 0.002f; /* -54 dB below the loudest sample */
    size_t end = std::min(mix.frames(), longest);
    while (end > length && std::fabs(mix.data[(end - 1) * 2]) < floor &&
           std::fabs(mix.data[(end - 1) * 2 + 1]) < floor) --end;
    return end;
}

/* cuts (or folds, for a loop) a mix or stem to the common length */
void finishLength(const Score &score, size_t end, Clip &clip) {
    if (score.loop) {
        /* what rings past the end belongs to the beginning */
        for (size_t i = end; i < clip.frames(); ++i) {
            clip.data[(i - end) % end * 2] += clip.data[i * 2];
            clip.data[(i - end) % end * 2 + 1] += clip.data[i * 2 + 1];
        }
        clip.resize(end);
        return;
    }
    clip.resize(end);
    const size_t length = (size_t)(score.totalSeconds() * kRate);
    const size_t tail = end > length ? end - length : 0;
    const size_t fade = std::min(end, std::max<size_t>(kRate / 20, std::min<size_t>(tail, kRate * 2)));
    for (size_t i = 0; i < fade; ++i) {
        clip.data[(end - 1 - i) * 2] *= (float)i / (float)fade;
        clip.data[(end - 1 - i) * 2 + 1] *= (float)i / (float)fade;
    }
}

std::string describe(const Score &score, const Clip &mix, const Loudness &loud,
                     const std::vector<std::string> &tracks) {
    std::string out = "{\"seconds\":" + number((double)mix.frames() / kRate) + ",\"tempo\":" +
                      number(score.bpm) + ",\"bars\":" + number(score.totalBeats / score.beatsPerBar) +
                      ",\"lufs\":" + number(loud.integrated) + ",\"true_peak_db\":" + number(loud.truePeakDb) +
                      ",\"loudness_range\":" + number(loud.range) + ",\"sections\":[";
    for (size_t i = 0; i < score.sections.size(); ++i) {
        const Section &s = score.sections[i];
        const size_t from = (size_t)(score.seconds(s.startBeat) * kRate);
        const size_t to = std::min(mix.frames(), (size_t)(score.seconds(s.startBeat + s.beats) * kRate));
        Clip part;
        if (to > from) part.data.assign(mix.data.begin() + from * 2, mix.data.begin() + to * 2);
        out += std::string(i ? "," : "") + "{\"name\":" + quote(s.name) + ",\"start\":" +
               number(score.seconds(s.startBeat)) + ",\"lufs\":" + number(measureLoudness(part).integrated) + "}";
    }
    out += "],\"tracks\":[";
    for (size_t i = 0; i < tracks.size(); ++i) out += (i ? "," : "") + tracks[i];
    return out + "]";
}

bool renderTracks(const Score &score, const MusicRequest &request, std::vector<Clip> &stems,
                  std::string &error) {
    Orchestra orchestra;
    if (!orchestra.open(request.libraryDir, error)) return false;
    std::vector<DryTrack> dry(score.tracks.size());
    for (size_t i = 0; i < score.tracks.size(); ++i)
        if (!performTrack(score, score.tracks[i], i, orchestra, request.baseDir, dry[i], error)) return false;

    stems.resize(score.tracks.size());
    for (size_t i = 0; i < score.tracks.size(); ++i) {
        const Track &track = score.tracks[i];
        const Clip *key = nullptr;
        for (size_t k = 0; k < score.tracks.size(); ++k)
            if (score.tracks[k].name == track.duckBy) key = &dry[k].audio;
        if (!track.duckBy.empty() && !key) {
            error = "track " + track.name + " ducks under unknown track \"" + track.duckBy + "\"";
            return false;
        }
        if (!makeStem(score, track, dry[i], key, request.baseDir, stems[i], error)) return false;
    }
    return true;
}

} // namespace

bool buildMusic(const MusicRequest &request, std::string &report, std::string &error) {
    Score score;
    std::vector<Clip> stems;
    if (!parseScore(request.score, score, error) || !renderTracks(score, request, stems, error)) return false;

    Clip mix;
    for (const Clip &stem : stems) mix.mix(stem, 0);
    float gain = 1.0f;
    Loudness loud;
    const size_t end = endFrame(score, mix);
    finishLength(score, end, mix);
    if (!master(score, request.baseDir, mix, gain, loud, error)) return false;
    if (!writeWav(request.outWav, mix)) {
        error = "cannot write " + request.outWav;
        return false;
    }

    /* stems get the master gain (not its compression or limiting), lowered
     * together if one of them would clip */
    for (Clip &stem : stems) finishLength(score, end, stem);
    for (const Clip &stem : stems) gain = std::min(gain, 0.98f / std::max(stem.peak(), 1e-6f));
    std::vector<std::string> tracks;
    if (!request.stemsDir.empty() && !makeDirs(request.stemsDir)) {
        error = "cannot create " + request.stemsDir;
        return false;
    }
    for (size_t i = 0; i < stems.size(); ++i) {
        const Track &t = score.tracks[i];
        stems[i].scale(gain);
        std::string entry = "{\"name\":" + quote(t.name) + ",\"instrument\":" + quote(t.instrument) +
                            ",\"notes\":" + number((double)t.notes.size()) + ",\"lufs\":" +
                            number(measureLoudness(stems[i]).integrated);
        if (!request.stemsDir.empty()) {
            const std::string path = request.stemsDir + "/" + t.name + ".wav";
            if (!writeWav(path, stems[i])) { error = "cannot write " + path; return false; }
            entry += ",\"stem\":" + quote(path);
        }
        tracks.push_back(entry + "}");
    }
    std::string gameSet;
    if (!request.bankPath.empty()) {
        auljson::Value spec;
        if (!auljson::parse(request.set, spec, error) ||
            !writeGameSet(score, stems, spec, request.bankPath, gameSet, error))
            return false;
    }
    report = describe(score, mix, loud, tracks) + ",\"mix\":" + quote(request.outWav) + gameSet + "}";
    return true;
}

} // namespace aul::studio
