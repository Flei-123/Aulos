// SPDX-License-Identifier: MPL-2.0
// The entry point: request -> utterance -> frames -> samples.
#include "aulos_voice.h"

#include "bank/keys.h"
#include "effects.h"
#include "sing.h"
#include "track.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace aul::voice {
namespace {

constexpr size_t kLongestText = 4000;

bool readUtterance(const auljson::Value &request, const Preset &preset, Utterance &out, std::string &error) {
    const std::string lang = request.memberString("lang", "en");
    if (lang != "en" && lang != "de") {
        error = "lang must be \"de\" or \"en\"";
        return false;
    }
    const Language language = lang == "de" ? Language::German : Language::English;
    const auljson::Value *song = request.find("sing");
    if (song) {
        if (!checkKeys(*song, {"tempo", "notes"}, "sing", error)) return false;
        return songUtterance(*song, language, preset, out, error);
    }
    const std::string text = request.memberString("text", "");
    if (text.empty() || text.size() > kLongestText) {
        error = "text must have 1 to 4000 bytes";
        return false;
    }
    std::vector<Word> words = analyse(text, language);
    if (preset.effect == Effect::Gibber) gibber(words);
    if (words.empty()) {
        error = "there is nothing to say in this text";
        return false;
    }
    out = speechUtterance(words, preset);
    return true;
}

std::vector<float> synthesise(const Utterance &u, const Preset &preset) {
    const std::vector<Frame> frames = buildFrames(u, preset);
    std::unique_ptr<Generator> generator = makeGenerator(preset.generator, preset.timbre);
    std::vector<float> out(frames.size() * kFrameSamples);
    for (size_t i = 0; i < frames.size(); ++i) generator->render(frames[i], &out[i * kFrameSamples]);
    applyEffect(preset.effect, out);
    float peak = 0.0f;
    for (float v : out) peak = std::max(peak, std::fabs(v));
    if (peak > 0.0f)
        for (float &v : out) v *= preset.volume / peak;
    return out;
}

aul_speech_mark mark(float startMs, float endMs, const std::string &text) {
    aul_speech_mark m = {startMs / 1000.0f, endMs / 1000.0f, {0}};
    std::snprintf(m.text, sizeof(m.text), "%s", text.c_str());
    return m;
}

void marks(const Utterance &u, std::vector<aul_speech_mark> &phones, std::vector<aul_speech_mark> &words) {
    float at = 0.0f;
    int word = -1;
    for (const Segment &s : u.segments) {
        const float end = at + s.ms;
        if (s.phone->kind != PhoneKind::Silence) {
            /* the parts of a stop are one sound */
            if (s.part == Part::Burst || s.part == Part::Breath) phones.back().end = end / 1000.0f;
            else phones.push_back(mark(at, end, s.phone->name));
        }
        if (s.word >= 0 && s.word != word) words.push_back(mark(at, end, u.words[(size_t)s.word]));
        else if (s.word >= 0) words.back().end = end / 1000.0f;
        word = s.word;
        at = end;
    }
}

template <class T> T *copy(const std::vector<T> &v) {
    T *out = static_cast<T *>(std::malloc(sizeof(T) * (v.size() ? v.size() : 1)));
    if (out && !v.empty()) std::memcpy(out, v.data(), sizeof(T) * v.size());
    return out;
}

/* two mouth values per 10 ms of frames: 100 per second */
std::vector<float> mouthCurve(const Utterance &u, const Preset &preset) {
    const std::vector<Frame> frames = buildFrames(u, preset);
    std::vector<float> out;
    for (size_t i = 0; i < frames.size(); i += 2) out.push_back(frames[i].mouth);
    return out;
}

bool run(const char *json, aul_speech *out, std::string &error) {
    auljson::Value request;
    if (!auljson::parse(json, request, error)) return false;
    if (!request.isObject() || !checkKeys(request, {"text", "sing", "lang", "voice"}, "request", error))
        return false;
    Preset preset;
    Utterance u;
    if (!readPreset(request.find("voice"), preset, error)) return false;
    if (!readUtterance(request, preset, u, error)) return false;
    const std::vector<float> samples = synthesise(u, preset);
    std::vector<aul_speech_mark> phones, words;
    marks(u, phones, words);
    const std::vector<float> mouth = mouthCurve(u, preset);
    *out = {copy(samples), (uint32_t)samples.size(), (uint32_t)kRate, copy(phones), (uint32_t)phones.size(),
            copy(words), (uint32_t)words.size(), copy(mouth), (uint32_t)mouth.size(), 100u};
    return true;
}

} // namespace
} // namespace aul::voice

extern "C" aul_result aul_speak(const char *json, aul_speech *out, char *error, size_t errorLen) {
    if (!json || !out) return AUL_ERR_INVALID_ARG;
    *out = aul_speech();
    std::string why;
    if (aul::voice::run(json, out, why)) return AUL_OK;
    if (error && errorLen) std::snprintf(error, errorLen, "%s", why.c_str());
    return AUL_ERR_PARSE;
}

extern "C" void aul_speech_free(aul_speech *speech) {
    if (!speech) return;
    std::free(speech->samples);
    std::free(speech->phones);
    std::free(speech->words);
    std::free(speech->mouth);
    *speech = aul_speech();
}
