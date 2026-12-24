// SPDX-License-Identifier: MPL-2.0
// JSON bank -> buses and events. Game thread, with the audio thread parked.
#include "bank_files.h"
#include "core/json.h"
#include "runtime/bus_config.h"
#include "runtime/system.h"

#include <algorithm>

using aul::EventDef;
using aul::ParamMapping;

namespace aul {

/* Decodes a sample once per path; -1 with lastError set on failure. */
int loadSample(aul_system *sys, const std::string &relativePath) {
    auto it = sys->sampleIndex.find(relativePath);
    if (it != sys->sampleIndex.end()) return it->second;

    const std::string full = aul::joinPath(sys->assetRoot, relativePath);
    std::vector<uint8_t> bytes;
    if (!sys->files.readAll(full, bytes)) {
        sys->lastError = "cannot read sample: " + full;
        return -1;
    }
    aul::Sample sample;
    if (!aul::decodeAudio(bytes, sys->sampleRate, sample.data, sample.channels)) {
        sys->lastError = "cannot decode sample: " + full;
        return -1;
    }
    sample.frames = sample.data.size() / sample.channels;

    int id = (int)sys->samples.size();
    sys->samples.push_back(std::move(sample));
    sys->sampleIndex[relativePath] = id;
    return id;
}

/* A streamed file stays on disk; an archive entry stays encoded in memory. */
int loadStreamSource(aul_system *sys, const std::string &relativePath) {
    auto it = sys->streamIndex.find(relativePath);
    if (it != sys->streamIndex.end()) return it->second;

    aul::StreamSource source;
    source.path = aul::joinPath(sys->assetRoot, relativePath);
    if (sys->files.read) {
        std::shared_ptr<std::vector<uint8_t>> bytes(new std::vector<uint8_t>());
        if (!sys->files.readAll(source.path, *bytes)) {
            sys->lastError = "cannot read stream: " + source.path;
            return -1;
        }
        source.bytes = bytes;
    }
    /* open once now, so a broken file fails the load and not the first play */
    int probe = sys->streams.open(source, false, sys->sampleRate);
    if (probe < 0) {
        sys->lastError = "cannot decode stream: " + source.path;
        return -1;
    }
    sys->streams.release(probe);
    sys->streams.service();

    int id = (int)sys->streamSources.size();
    sys->streamSources.push_back(std::move(source));
    sys->streamIndex[relativePath] = id;
    return id;
}

} // namespace aul

namespace {

using aul::loadSample;
using aul::loadStreamSource;

void loadBuses(aul_system *sys, const auljson::Value &list) {
    for (const auljson::Value &entry : list.array) {
        std::string name = entry.memberString("name", "");
        if (name.empty()) continue;
        aul::Bus &bus = *sys->mix.buses[(size_t)sys->mix.findOrCreate(name)];
        bus.currentVolume = (float)entry.memberNumber("volume", 1.0);
        bus.targetVolume.store(bus.currentVolume, std::memory_order_relaxed);
    }
    /* second pass for parents, order in the file must not matter */
    for (const auljson::Value &entry : list.array) {
        std::string name = entry.memberString("name", "");
        std::string parent = entry.memberString("parent", "");
        if (name.empty() || parent.empty() || parent == name) continue;
        int id = sys->mix.findOrCreate(name);
        sys->mix.setParent(id, sys->mix.findOrCreate(parent));
    }
}

bool loadEventSamples(aul_system *sys, const auljson::Value &entry, EventDef &def) {
    def.stream = entry.memberBool("stream", false);
    std::vector<const auljson::Value *> paths;
    const auljson::Value *list = entry.find("samples");
    if (list && list->isArray()) {
        for (const auljson::Value &s : list->array) paths.push_back(&s);
    } else if (const auljson::Value *single = entry.find("sample")) {
        paths.push_back(single);
    }
    for (const auljson::Value *path : paths) {
        if (path->type != auljson::Type::String) continue;
        int id = def.stream ? loadStreamSource(sys, path->string) : loadSample(sys, path->string);
        if (id < 0) return false;
        def.samples.push_back(id);
    }
    return true;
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

aul_result loadParams(aul_system *sys, const auljson::Value &entry, EventDef &def) {
    const auljson::Value *params = entry.find("parameters");
    if (!params || !params->isArray()) return AUL_OK;
    for (const auljson::Value &p : params->array) {
        if (def.params.size() >= aul::kMaxParams) {
            sys->lastError = "event \"" + def.name + "\" declares more than 8 parameters";
            return AUL_ERR_PARSE;
        }
        ParamMapping mapping;
        mapping.name = p.memberString("name", "");
        if (mapping.name.empty()) continue;
        std::string target = p.memberString("target", "volume");
        mapping.target = target == "pitch"   ? aul::PARAM_PITCH :
                         target == "lowpass" ? aul::PARAM_LOWPASS : aul::PARAM_VOLUME;
        mapping.curve = readCurve(p);
        if (mapping.curve.empty()) {
            sys->lastError = "parameter \"" + mapping.name + "\" has an empty curve";
            return AUL_ERR_PARSE;
        }
        mapping.defaultValue = (float)p.memberNumber("default", mapping.curve.front().first);
        def.params.push_back(std::move(mapping));
    }
    return AUL_OK;
}

void loadSettings(aul_system *sys, const auljson::Value &entry, EventDef &def) {
    def.bus           = sys->mix.findOrCreate(entry.memberString("bus", "master"));
    def.volume        = (float)entry.memberNumber("volume", 1.0);
    def.volumeRandom  = (float)entry.memberNumber("volume_random", 0.0);
    def.pitch         = (float)entry.memberNumber("pitch", 1.0);
    def.pitchRandom   = (float)entry.memberNumber("pitch_random", 0.0);
    def.loop          = entry.memberBool("loop", false);
    def.priority      = (int)entry.memberNumber("priority", 128.0);
    def.spatial       = entry.memberBool("spatial", false);
    def.minDistance   = (float)entry.memberNumber("min_distance", 1.0);
    def.maxDistance   = (float)entry.memberNumber("max_distance", 100.0);
    def.rolloffFactor = (float)entry.memberNumber("rolloff_factor", 1.0);
    def.doppler       = (float)entry.memberNumber("doppler", 0.0);
    def.maxInstances  = (int)entry.memberNumber("max_instances", 0.0);
    def.lowpassHz     = (float)entry.memberNumber("lowpass", 22000.0);
    def.rolloff       = entry.memberString("rolloff", "inverse") == "linear" ? 1 : 0;
    if (def.maxDistance <= def.minDistance) def.maxDistance = def.minDistance + 0.001f;
}

aul_result loadEvent(aul_system *sys, const auljson::Value &entry) {
    EventDef def;
    def.name = entry.memberString("name", "");
    if (def.name.empty()) {
        sys->lastError = "an event has no name";
        return AUL_ERR_PARSE;
    }
    if (!loadEventSamples(sys, entry, def)) return AUL_ERR_FILE; /* lastError already set */
    if (def.samples.empty()) {
        sys->lastError = "event \"" + def.name + "\" has no samples";
        return AUL_ERR_PARSE;
    }
    loadSettings(sys, entry, def);
    aul_result result = loadParams(sys, entry, def);
    if (result != AUL_OK) return result;

    auto existing = sys->eventIndex.find(def.name);
    if (existing != sys->eventIndex.end()) {
        sys->events[(size_t)existing->second] = std::move(def);
    } else {
        sys->eventIndex[def.name] = (int)sys->events.size();
        sys->events.push_back(std::move(def));
    }
    return AUL_OK;
}

aul_result loadBank(aul_system *sys, const char *path) {
    /* the caller has parked the audio thread, so draining here is safe */
    aul_stop_all(sys, 0.0f);
    aul::silenceMusic(sys);
    sys->musicCurrent = -1;
    aul::processCommands(sys);
    aul_update(sys);

    std::vector<uint8_t> bytes;
    if (!sys->files.readAll(path, bytes)) {
        sys->lastError = std::string("cannot open bank: ") + path;
        return AUL_ERR_FILE;
    }
    auljson::Value root;
    std::string error;
    if (!auljson::parse(std::string(bytes.begin(), bytes.end()), root, error)) {
        sys->lastError = std::string("bank is not valid JSON: ") + error;
        return AUL_ERR_PARSE;
    }
    if (!root.isObject()) {
        sys->lastError = "bank root must be an object";
        return AUL_ERR_PARSE;
    }

    /* buses first, so events can reference them */
    const auljson::Value *buses = root.find("buses");
    if (buses && buses->isArray()) {
        loadBuses(sys, *buses);
        aul_result routed = aul::loadBusRouting(sys, *buses);
        if (routed != AUL_OK) return routed;
    }

    const auljson::Value *events = root.find("events");
    const auljson::Value *music = root.find("music");
    if ((!events || !events->isArray()) && (!music || !music->isArray())) {
        sys->lastError = "bank has neither \"events\" nor \"music\"";
        return AUL_ERR_PARSE;
    }
    if (events) {
        for (const auljson::Value &entry : events->array) {
            aul_result result = loadEvent(sys, entry);
            if (result != AUL_OK) return result;
        }
    }
    if (music && !aul::loadMusicSets(sys, *music)) return AUL_ERR_FILE;
    sys->mix.rebuildOrder(); /* events may have created buses */

    sys->lastError = "no error";
    return AUL_OK;
}

} // namespace

extern "C" aul_result aul_load_bank(aul_system *sys, const char *path) {
    if (!sys || !path) return AUL_ERR_INVALID_ARG;
    aul::AudioPause pause(sys); /* the tables the audio thread reads are rewritten */
    return loadBank(sys, path);
}
