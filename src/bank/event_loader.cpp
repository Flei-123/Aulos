// SPDX-License-Identifier: MPL-2.0
// One "events" entry of a bank.
#include "bank_files.h"
#include "keys.h"
#include "loaders.h"
#include "runtime/system.h"

#include <algorithm>

namespace aul {
namespace {

aul_result fail(aul_system *sys, const EventDef &def, const std::string &what) {
    sys->lastError = "event \"" + def.name + "\": " + what;
    return AUL_ERR_PARSE;
}

bool readStrings(const auljson::Value &list, std::vector<std::string> &out) {
    for (const auljson::Value &item : list.array) {
        if (item.type != auljson::Type::String) return false;
        out.push_back(item.string);
    }
    return list.isArray() && !out.empty();
}

aul_result loadSamples(aul_system *sys, const auljson::Value &entry, EventDef &def) {
    def.stream = entry.memberBool("stream", false);
    std::vector<std::string> paths;
    if (const auljson::Value *list = entry.find("samples")) {
        if (!readStrings(*list, paths)) return fail(sys, def, "\"samples\" must be a list of paths");
    } else if (const auljson::Value *single = entry.find("sample")) {
        if (single->type != auljson::Type::String) return fail(sys, def, "\"sample\" must be a path");
        paths.push_back(single->string);
    }
    if (paths.empty()) return fail(sys, def, "has no samples");
    for (const std::string &path : paths) {
        int id = def.stream ? loadStreamSource(sys, path) : loadSample(sys, path);
        if (id < 0) return AUL_ERR_FILE; /* lastError already set */
        def.samples.push_back(id);
    }
    return AUL_OK;
}

std::vector<std::pair<float, float>> readCurve(const auljson::Value &param) {
    std::vector<std::pair<float, float>> curve;
    const auljson::Value *points = param.find("curve");
    if (points && points->isArray()) {
        for (const auljson::Value &pt : points->array)
            if (pt.isArray() && pt.array.size() >= 2)
                curve.emplace_back((float)pt.array[0].numberOr(0.0), (float)pt.array[1].numberOr(0.0));
    }
    std::sort(curve.begin(), curve.end(),
              [](const std::pair<float, float> &a, const std::pair<float, float> &b) {
                  return a.first < b.first;
              });
    return curve;
}

aul_result loadParam(aul_system *sys, const auljson::Value &p, EventDef &def) {
    std::string error;
    if (!checkKeys(p, {"name", "target", "curve", "default"}, "parameter of event \"" + def.name + "\"", error)) {
        sys->lastError = error;
        return AUL_ERR_PARSE;
    }
    ParamMapping mapping;
    mapping.name = p.memberString("name", "");
    if (mapping.name.empty()) return fail(sys, def, "a parameter has no name");
    const std::string target = p.memberString("target", "volume");
    if (target == "volume") mapping.target = PARAM_VOLUME;
    else if (target == "pitch") mapping.target = PARAM_PITCH;
    else if (target == "lowpass") mapping.target = PARAM_LOWPASS;
    else return fail(sys, def, "parameter \"" + mapping.name + "\" has unknown target \"" + target + "\"");
    mapping.curve = readCurve(p);
    if (mapping.curve.empty()) return fail(sys, def, "parameter \"" + mapping.name + "\" has an empty curve");
    mapping.defaultValue = (float)p.memberNumber("default", mapping.curve.front().first);
    def.params.push_back(std::move(mapping));
    return AUL_OK;
}

aul_result loadParams(aul_system *sys, const auljson::Value &entry, EventDef &def) {
    const auljson::Value *params = entry.find("parameters");
    if (!params) return AUL_OK;
    if (!params->isArray() || params->array.size() > kMaxParams)
        return fail(sys, def, "\"parameters\" must be a list of at most 8");
    for (const auljson::Value &p : params->array) {
        aul_result result = loadParam(sys, p, def);
        if (result != AUL_OK) return result;
    }
    return AUL_OK;
}

/* "delay": 0.2 or "delay": [0.1, 0.4] */
bool readDelay(const auljson::Value &entry, EventDef &def) {
    const auljson::Value *delay = entry.find("delay");
    if (!delay) return true;
    if (delay->type == auljson::Type::Number) {
        def.delayMin = def.delayMax = (float)delay->numberOr(0.0);
    } else if (delay->isArray() && delay->array.size() == 2) {
        def.delayMin = (float)delay->array[0].numberOr(-1.0);
        def.delayMax = (float)delay->array[1].numberOr(-1.0);
    } else {
        return false;
    }
    return def.delayMin >= 0.0f && def.delayMax >= def.delayMin;
}

/* "random_start": true or the largest fraction of the sample to skip */
float readRandomStart(const auljson::Value &entry) {
    const auljson::Value *value = entry.find("random_start");
    if (!value) return 0.0f;
    if (value->type == auljson::Type::Bool) return entry.memberBool("random_start", false) ? 1.0f : 0.0f;
    return std::min(1.0f, std::max(0.0f, (float)value->numberOr(0.0)));
}

/* What every kind of event understands. */
aul_result loadCommon(aul_system *sys, const auljson::Value &entry, EventDef &def) {
    def.volume       = (float)entry.memberNumber("volume", 1.0);
    def.pitch        = (float)entry.memberNumber("pitch", 1.0);
    def.cooldown     = (float)entry.memberNumber("cooldown", 0.0);
    def.maxInstances = (int)entry.memberNumber("max_instances", 0.0);
    def.priority     = (int)entry.memberNumber("priority", 128.0);
    if (!readDelay(entry, def)) return fail(sys, def, "\"delay\" must be seconds or [min, max]");
    return AUL_OK;
}

void loadVoiceSettings(aul_system *sys, const auljson::Value &entry, EventDef &def) {
    def.bus           = sys->mix.findOrCreate(entry.memberString("bus", "master"));
    def.volumeRandom  = (float)entry.memberNumber("volume_random", 0.0);
    def.pitchRandom   = (float)entry.memberNumber("pitch_random", 0.0);
    def.loop          = entry.memberBool("loop", false);
    def.spatial       = entry.memberBool("spatial", false);
    def.minDistance   = (float)entry.memberNumber("min_distance", 1.0);
    def.maxDistance   = (float)entry.memberNumber("max_distance", 100.0);
    def.rolloffFactor = (float)entry.memberNumber("rolloff_factor", 1.0);
    def.doppler       = (float)entry.memberNumber("doppler", 0.0);
    def.lowpassHz     = (float)entry.memberNumber("lowpass", 22000.0);
    def.noRepeat      = entry.memberBool("no_repeat", true);
    def.fadeIn        = (float)entry.memberNumber("fade_in", 0.0);
    def.randomStart   = readRandomStart(entry);
    if (def.maxDistance <= def.minDistance) def.maxDistance = def.minDistance + 0.001f;
}

aul_result loadSampleEvent(aul_system *sys, const auljson::Value &entry, EventDef &def) {
    std::string error;
    if (!checkKeys(entry,
                   {"name", "sample", "samples", "stream", "bus", "volume", "volume_random", "pitch",
                    "pitch_random", "loop", "priority", "spatial", "min_distance", "max_distance",
                    "rolloff", "rolloff_factor", "doppler", "max_instances", "lowpass", "parameters",
                    "no_repeat", "cooldown", "delay", "fade_in", "random_start"},
                   "event \"" + def.name + "\"", error)) {
        sys->lastError = error;
        return AUL_ERR_PARSE;
    }
    const std::string rolloff = entry.memberString("rolloff", "inverse");
    if (rolloff != "inverse" && rolloff != "linear") return fail(sys, def, "unknown rolloff \"" + rolloff + "\"");
    def.rolloff = rolloff == "linear" ? 1 : 0;
    aul_result result = loadSamples(sys, entry, def);
    if (result != AUL_OK) return result;
    loadVoiceSettings(sys, entry, def);
    if (def.stream && def.randomStart > 0.0f) return fail(sys, def, "a streamed event cannot use random_start");
    return loadParams(sys, entry, def);
}

aul_result loadSwitch(aul_system *sys, const auljson::Value &spec, EventDef &def) {
    std::string error;
    if (!checkKeys(spec, {"group", "cases", "default"}, "switch of event \"" + def.name + "\"", error)) {
        sys->lastError = error;
        return AUL_ERR_PARSE;
    }
    def.switchGroup = spec.memberString("group", "");
    def.defaultCase = spec.memberString("default", "");
    const auljson::Value *cases = spec.find("cases");
    if (def.switchGroup.empty() || !cases || !cases->isObject() || cases->object.empty())
        return fail(sys, def, "a switch needs a \"group\" and \"cases\"");
    for (const auto &member : cases->object) {
        if (member.second.type != auljson::Type::String) return fail(sys, def, "a case must name an event");
        def.caseNames.push_back(member.first);
        def.childNames.push_back(member.second.string);
    }
    if (!def.defaultCase.empty() &&
        std::find(def.caseNames.begin(), def.caseNames.end(), def.defaultCase) == def.caseNames.end())
        return fail(sys, def, "default \"" + def.defaultCase + "\" is not a case");
    return AUL_OK;
}

aul_result loadContainer(aul_system *sys, const auljson::Value &entry, EventDef &def) {
    const char *key = entry.find("switch") ? "switch" : entry.find("layers") ? "layers" : "chain";
    std::string error;
    if (!checkKeys(entry, {"name", key, "volume", "pitch", "cooldown", "delay", "max_instances", "priority"},
                   "event \"" + def.name + "\"", error)) {
        sys->lastError = error;
        return AUL_ERR_PARSE;
    }
    const auljson::Value &spec = *entry.find(key);
    if (std::string(key) == "switch") {
        def.kind = EventKind::Switch;
        return loadSwitch(sys, spec, def);
    }
    def.kind = std::string(key) == "layers" ? EventKind::Layers : EventKind::Chain;
    if (!readStrings(spec, def.childNames))
        return fail(sys, def, std::string("\"") + key + "\" must be a list of event names");
    return AUL_OK;
}

void store(aul_system *sys, EventDef &&def) {
    auto existing = sys->eventIndex.find(def.name);
    if (existing != sys->eventIndex.end()) {
        sys->events[(size_t)existing->second] = std::move(def);
        return;
    }
    sys->eventIndex[def.name] = (int)sys->events.size();
    sys->events.push_back(std::move(def));
}

} // namespace

aul_result loadEvent(aul_system *sys, const auljson::Value &entry) {
    EventDef def;
    def.name = entry.memberString("name", "");
    if (def.name.empty()) {
        sys->lastError = "an event has no name";
        return AUL_ERR_PARSE;
    }
    aul_result result = loadCommon(sys, entry, def);
    if (result != AUL_OK) return result;
    const bool container = entry.find("switch") || entry.find("layers") || entry.find("chain");
    result = container ? loadContainer(sys, entry, def) : loadSampleEvent(sys, entry, def);
    if (result == AUL_OK) store(sys, std::move(def));
    return result;
}

} // namespace aul
