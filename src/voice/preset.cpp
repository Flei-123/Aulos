// SPDX-License-Identifier: MPL-2.0
// The built in voices are compiled in, so an exported game needs no files;
// voices/*.voice.json hold the same settings as a starting point for new ones
// (tests/test_voice.cpp keeps the two equal).
#include "preset.h"

#include "bank/keys.h"

namespace aul::voice {
namespace {

struct Builtin {
    const char *name, *json;
};
const Builtin kBuiltins[] = {
    {"default", R"({"generator":"formant","pitch":115})"},
    {"1961", R"({"generator":"tube","pitch":110,"rate":0.95,"flutter":0.1,"range":0.8,"vibrato_depth":0.2})"},
    {"robot", R"({"generator":"formant","pitch":95,"range":0,"flutter":0,"vibrato_depth":0,"effect":"robot"})"},
    {"speaker", R"({"generator":"formant","pitch":125,"range":1.1,"effect":"speaker"})"},
    {"gibber", R"({"generator":"formant","pitch":230,"range":2.2,"rate":1.5,"formants":1.25,"breath":0.2,"flutter":0.6,"effect":"gibber"})"},
};

bool builtin(const std::string &name, Preset &out, std::string &error) {
    for (const Builtin &b : kBuiltins) {
        if (name != b.name) continue;
        auljson::Value spec;
        return auljson::parse(b.json, spec, error) && readPreset(&spec, out, error);
    }
    error = "unknown voice \"" + name + "\"";
    return false;
}

bool readEffect(const std::string &name, Effect &out) {
    const char *const names[] = {"none", "robot", "speaker", "gibber"};
    for (int i = 0; i < 4; ++i)
        if (name == names[i]) {
            out = (Effect)i;
            return true;
        }
    return false;
}

void number(const auljson::Value &v, const char *key, float &field, float low, float high) {
    const float value = (float)v.memberNumber(key, field);
    field = value < low ? low : value > high ? high : value;
}

} // namespace

bool readPreset(const auljson::Value *voice, Preset &out, std::string &error) {
    if (!voice) return true;
    if (voice->type == auljson::Type::String) return builtin(voice->string, out, error);
    if (!voice->isObject()) {
        error = "a voice is a name or an object";
        return false;
    }
    if (!checkKeys(*voice, {"base", "generator", "pitch", "range", "rate", "volume", "formants", "breath",
                            "flutter", "vibrato_rate", "vibrato_depth", "effect"}, "voice", error))
        return false;
    const std::string base = voice->memberString("base", "");
    if (!base.empty() && !builtin(base, out, error)) return false;
    out.generator = voice->memberString("generator", out.generator.c_str());
    if (out.generator != "formant" && out.generator != "tube") {
        error = "voice: unknown generator \"" + out.generator + "\"";
        return false;
    }
    const std::string effect = voice->memberString("effect", "");
    if (!effect.empty() && !readEffect(effect, out.effect)) {
        error = "voice: unknown effect \"" + effect + "\"";
        return false;
    }
    number(*voice, "pitch", out.pitch, 40.0f, 600.0f);
    number(*voice, "range", out.range, 0.0f, 4.0f);
    number(*voice, "rate", out.rate, 0.3f, 3.0f);
    number(*voice, "volume", out.volume, 0.0f, 1.0f);
    number(*voice, "formants", out.timbre.formantScale, 0.6f, 1.8f);
    number(*voice, "breath", out.timbre.breath, 0.0f, 1.0f);
    number(*voice, "flutter", out.timbre.flutter, 0.0f, 1.0f);
    number(*voice, "vibrato_rate", out.vibratoRate, 0.0f, 12.0f);
    number(*voice, "vibrato_depth", out.vibratoDepth, 0.0f, 2.0f);
    return true;
}

} // namespace aul::voice
