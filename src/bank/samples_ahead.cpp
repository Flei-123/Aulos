// SPDX-License-Identifier: MPL-2.0
// Decodes the samples of a bank on every core before its events are read.
#include "bank_files.h"
#include "core/files.h"
#include "core/json.h"
#include "loaders.h"
#include "runtime/system.h"

#include <algorithm>
#include <atomic>
#include <mutex>
#include <set>
#include <thread>

namespace aul {
namespace {

struct Waiting {
    std::string path;
    Sample      sample;
    bool        decoded = false;
};

void collect(const aul_system *sys, const auljson::Value &path, std::set<std::string> &seen,
             std::vector<Waiting> &list) {
    if (path.type != auljson::Type::String || sys->sampleIndex.count(path.string)) return;
    if (!seen.insert(path.string).second) return;
    list.emplace_back();
    list.back().path = path.string;
}

std::vector<Waiting> samplesOf(const aul_system *sys, const auljson::Value &events) {
    std::vector<Waiting> list;
    std::set<std::string> seen;
    for (const auljson::Value &entry : events.array) {
        if (entry.memberBool("stream", false)) continue;
        if (const auljson::Value *samples = entry.find("samples"))
            for (const auljson::Value &path : samples->array) collect(sys, path, seen, list);
        else if (const auljson::Value *single = entry.find("sample"))
            collect(sys, *single, seen, list);
    }
    return list;
}

size_t workers() {
#if defined(__EMSCRIPTEN__) || defined(AULOS_NO_DEVICE)
    return 1; /* these builds have no threads */
#else
    return std::max(1u, std::min(16u, std::thread::hardware_concurrency()));
#endif
}

void decodeAll(const aul_system *sys, std::vector<Waiting> &list) {
    std::atomic<size_t> next{0};
    std::mutex reading; /* a host's reader is never called twice at once */
    auto work = [&] {
        std::vector<uint8_t> bytes;
        for (size_t i; (i = next.fetch_add(1)) < list.size();) {
            Waiting &w = list[i];
            {
                std::lock_guard<std::mutex> one(reading);
                if (!sys->files.readAll(joinPath(sys->assetRoot, w.path), bytes)) continue;
            }
            w.decoded = decodeAudio(bytes, sys->sampleRate, w.sample.data, w.sample.channels);
        }
    };
    std::vector<std::thread> helpers;
    for (size_t i = 1; i < std::min(workers(), list.size()); ++i) helpers.emplace_back(work);
    work();
    for (std::thread &helper : helpers) helper.join();
}

} // namespace

void loadSamplesAhead(aul_system *sys, const auljson::Value &events) {
    std::vector<Waiting> list = samplesOf(sys, events);
    decodeAll(sys, list);
    for (Waiting &w : list) {
        if (!w.decoded) continue; /* loadSample() meets it again and says why */
        w.sample.frames = w.sample.data.size() / w.sample.channels;
        sys->sampleIndex[w.path] = (int)sys->samples.size();
        sys->samples.push_back(std::move(w.sample));
    }
}

} // namespace aul
