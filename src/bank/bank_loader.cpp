// SPDX-License-Identifier: MPL-2.0
// JSON bank -> buses and events. Game thread, with the audio thread parked.
#include "bank_files.h"
#include "core/json.h"
#include "keys.h"
#include "loaders.h"
#include "runtime/bus_config.h"
#include "runtime/system.h"

#include <algorithm>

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

bool checkBusKeys(aul_system *sys, const auljson::Value &list) {
    std::string error;
    for (const auljson::Value &entry : list.array) {
        const std::string name = "bus \"" + entry.memberString("name", "") + "\"";
        bool ok = aul::checkKeys(entry, {"name", "parent", "volume", "sends", "effects"}, name, error);
        if (const auljson::Value *sends = entry.find("sends"))
            for (const auljson::Value &send : sends->array)
                ok = ok && aul::checkKeys(send, {"to", "level"}, "send of " + name, error);
        if (ok) continue;
        sys->lastError = error;
        return false;
    }
    return true;
}

aul_result loadEvents(aul_system *sys, const auljson::Value &list) {
    aul::loadSamplesAhead(sys, list);
    for (const auljson::Value &entry : list.array) {
        aul_result result = aul::loadEvent(sys, entry);
        if (result != AUL_OK) return result;
    }
    return aul::linkEvents(sys);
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
    std::string unknown;
    if (!aul::checkKeys(root, {"buses", "events", "music", "states"}, "bank", unknown)) {
        sys->lastError = unknown;
        return AUL_ERR_PARSE;
    }

    /* buses first, so events can reference them */
    const auljson::Value *buses = root.find("buses");
    if (buses && buses->isArray()) {
        if (!checkBusKeys(sys, *buses)) return AUL_ERR_PARSE;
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
        aul_result result = loadEvents(sys, *events);
        if (result != AUL_OK) return result;
    }
    if (music && !aul::loadMusicSets(sys, *music)) return AUL_ERR_FILE;
    sys->states.clear();
    sys->stateMix.clear();
    if (const auljson::Value *states = root.find("states")) {
        aul_result result = aul::loadStates(sys, *states);
        if (result != AUL_OK) return result;
    }
    sys->mix.rebuildOrder(); /* events may have created buses */
    sys->eventState.assign(sys->events.size(), aul::EventState());
    aul::reserveAddedSounds(sys);

    sys->lastError = "no error";
    return AUL_OK;
}

} // namespace

extern "C" aul_result aul_load_bank(aul_system *sys, const char *path) {
    if (!sys || !path) return AUL_ERR_INVALID_ARG;
    aul::AudioPause pause(sys); /* the tables the audio thread reads are rewritten */
    return loadBank(sys, path);
}
