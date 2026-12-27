// SPDX-License-Identifier: MPL-2.0
// JSON -> Patch. Unknown keys are errors so that a typo is never silent.
#include "patch.h"

#include "core/files.h"

#include <algorithm>

namespace aul::studio {
namespace {

struct NumberField { const char *name; float Layer::*field; float min, max; };

const NumberField kNumbers[] = {
    {"q", &Layer::q, 0.05f, 30},              {"keytrack", &Layer::keytrack, 0, 1},
    {"filter_env", &Layer::filterEnv, -8, 8}, {"filter_attack", &Layer::filterAttack, 0, 30},
    {"filter_decay", &Layer::filterDecay, 0.001f, 30},
    {"lfo_rate", &Layer::lfoRate, 0, 200},    {"lfo_depth", &Layer::lfoDepth, 0, 8},
    {"vibrato_rate", &Layer::vibratoRate, 0, 30}, {"vibrato_cents", &Layer::vibratoCents, 0, 200},
    {"vibrato_delay", &Layer::vibratoDelay, 0, 10},
    {"attack", &Layer::attack, 0, 60},        {"decay", &Layer::decay, 0.001f, 60},
    {"sustain", &Layer::sustain, 0, 1},       {"release", &Layer::release, 0.001f, 60},
    {"gain", &Layer::gain, -80, 36},          {"drive", &Layer::drive, 0, 48},
    {"semitones", &Layer::semitones, -96, 96}, {"detune", &Layer::detune, 0, 200},
    {"width", &Layer::width, 0, 1},           {"fm_ratio", &Layer::fmRatio, 0.01f, 40},
    {"gate_rate", &Layer::gateRate, 0, 60},   {"gate_duty", &Layer::gateDuty, 0.02f, 1},
    {"at", &Layer::at, 0, 600},               {"length", &Layer::length, 0, 600},
    {"excite", &Layer::excite, 0.0002f, 10},  {"start", &Layer::sampleStart, 0, 600},
};

struct CurveField { const char *name; Curve Layer::*field; };

const CurveField kCurves[] = {
    {"freq", &Layer::freq}, {"amp", &Layer::amp}, {"pan", &Layer::pan},
    {"cutoff", &Layer::cutoff}, {"fm_index", &Layer::fmIndex},
};

const std::pair<const char *, Source> kSources[] = {
    {"sine", Source::Sine},     {"triangle", Source::Triangle}, {"saw", Source::Saw},
    {"square", Source::Square}, {"white", Source::White},       {"pink", Source::Pink},
    {"brown", Source::Brown},   {"fm", Source::Fm},             {"resonator", Source::Resonator},
    {"sample", Source::Sample},
};

bool parseCurve(const auljson::Value &v, Curve &out) {
    out.points.clear();
    out.relative = false;
    if (v.type == auljson::Type::Number) {
        out.points.push_back({0.0f, (float)v.number});
        return true;
    }
    const auljson::Value *list = &v;
    if (v.isObject()) {
        list = v.find("rel");
        out.relative = true;
    }
    if (!list || !list->isArray() || list->array.empty()) return false;
    for (const auljson::Value &p : list->array) {
        if (!p.isArray() || p.array.size() != 2) return false;
        out.points.push_back({(float)p.array[0].numberOr(0), (float)p.array[1].numberOr(0)});
    }
    std::stable_sort(out.points.begin(), out.points.end(),
                     [](const auto &a, const auto &b) { return a.first < b.first; });
    return true;
}

bool parseModes(const auljson::Value &v, std::vector<Mode> &out) {
    if (!v.isArray()) return false;
    for (const auljson::Value &m : v.array) {
        if (!m.isArray() || m.array.size() != 3 || out.size() >= 64) return false;
        out.push_back({(float)m.array[0].numberOr(1), (float)m.array[1].numberOr(0.2),
                       (float)m.array[2].numberOr(1)});
    }
    return !out.empty();
}

bool parseSpecial(const std::string &key, const auljson::Value &v, const std::string &baseDir, Layer &layer) {
    if (key == "source") {
        for (const auto &s : kSources)
            if (v.string == s.first) { layer.source = s.second; return true; }
        return false;
    }
    if (key == "filter") {
        layer.filtered = true;
        return filterTypeFromName(v.string, layer.filter);
    }
    if (key == "voices") {
        layer.voices = (int)v.numberOr(1);
        return layer.voices >= 1 && layer.voices <= 16;
    }
    if (key == "modes") return parseModes(v, layer.modes);
    if (key == "file") return readClip(joinPath(baseDir, v.string), layer.sample);
    return false;
}

bool parseMember(const std::string &key, const auljson::Value &v, const std::string &baseDir, Layer &layer) {
    for (const NumberField &f : kNumbers) {
        if (key != f.name) continue;
        if (v.type != auljson::Type::Number) return false;
        layer.*f.field = std::min(f.max, std::max(f.min, (float)v.number));
        return true;
    }
    for (const CurveField &f : kCurves)
        if (key == f.name) return parseCurve(v, layer.*f.field);
    return parseSpecial(key, v, baseDir, layer);
}

} // namespace

bool parsePatch(const auljson::Value &spec, const std::string &baseDir, Patch &out, std::string &error) {
    const auljson::Value *layers = spec.find("layers");
    if (!layers || !layers->isArray() || layers->array.empty() || layers->array.size() > 32) {
        error = "a patch needs \"layers\": 1 to 32 objects";
        return false;
    }
    out = Patch();
    out.gain = (float)spec.memberNumber("gain", 0.0);
    for (size_t i = 0; i < layers->array.size(); ++i) {
        Layer layer;
        for (const auto &member : layers->array[i].object) {
            if (parseMember(member.first, member.second, baseDir, layer)) continue;
            error = "layer " + std::to_string(i) + ": bad key or value \"" + member.first + "\"";
            return false;
        }
        if (layer.source == Source::Resonator && layer.modes.empty()) layer.modes = {{1.0f, 0.4f, 1.0f}};
        out.release = std::max(out.release, layer.release);
        out.layers.push_back(std::move(layer));
    }
    return true;
}

} // namespace aul::studio
