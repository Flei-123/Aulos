// SPDX-License-Identifier: MPL-2.0
#include "bus.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace aul {

int BusGraph::find(const std::string &name) const {
    auto it = index.find(name);
    return it == index.end() ? -1 : it->second;
}

int BusGraph::findOrCreate(const std::string &name) {
    int id = find(name);
    if (id >= 0) return id;
    std::unique_ptr<Bus> bus(new Bus());
    bus->name = name;
    bus->buffer.assign(kBlockFrames * 2, 0.0f);
    id = (int)buses.size();
    buses.push_back(std::move(bus));
    index[name] = id;
    return id;
}

void BusGraph::setParent(int bus, int parent) {
    if (bus != parent) buses[(size_t)bus]->parent = parent;
}

/* Each bus must be processed before every bus it feeds: its parent, its send
 * targets and the buses whose compressors listen to it. */
bool BusGraph::rebuildOrder() {
    const size_t count = buses.size();
    std::vector<std::pair<int, int>> edges; /* from -> to */
    for (size_t i = 0; i < count; ++i) {
        const Bus &bus = *buses[i];
        if (bus.parent >= 0) edges.emplace_back((int)i, bus.parent);
        for (const auto &send : bus.sends) edges.emplace_back((int)i, send->target);
        for (int key : bus.keys)
            if (key >= 0 && key != (int)i) edges.emplace_back(key, (int)i);
    }
    std::vector<size_t> level(count, 0); /* longest path to an output */
    for (bool changed = true; changed;) {
        changed = false;
        for (const auto &edge : edges) {
            if (level[(size_t)edge.first] > level[(size_t)edge.second]) continue;
            level[(size_t)edge.first] = level[(size_t)edge.second] + 1;
            if (level[(size_t)edge.first] > count) return false;
            changed = true;
        }
    }
    order.resize(count);
    for (size_t i = 0; i < count; ++i) order[i] = (int)i;
    std::stable_sort(order.begin(), order.end(),
                     [&](int a, int b) { return level[(size_t)a] > level[(size_t)b]; });
    return true;
}

void BusGraph::clearBuffers(uint32_t frames) {
    for (auto &bus : buses) std::memset(bus->buffer.data(), 0, sizeof(float) * (size_t)frames * 2);
}

bool silenceIfNotFinite(float *stereo, uint32_t frames) {
    for (uint32_t n = 0; n < frames * 2; ++n) {
        if (std::isfinite(stereo[n])) continue;
        std::memset(stereo, 0, sizeof(float) * (size_t)frames * 2);
        return true;
    }
    return false;
}

namespace {

bool runEffects(BusGraph &graph, Bus &bus, uint32_t frames) {
    float *data = bus.buffer.data();
    bool clean = !silenceIfNotFinite(data, frames);
    if (bus.effects.empty()) return clean;
    for (size_t i = 0; i < bus.effects.size(); ++i) {
        const int key = bus.keys[i];
        bus.effects[i]->process(data, frames, key < 0 ? nullptr : graph.buses[(size_t)key]->buffer.data());
    }
    if (silenceIfNotFinite(data, frames)) {
        for (auto &effect : bus.effects) effect->reset();
        clean = false;
    }
    return clean;
}

void applyStateFilter(Bus &bus, uint32_t frames, uint32_t sampleRate) {
    const LowPass filter(bus.stateCutoff, (double)sampleRate);
    if (!filter.active) return;
    float *data = bus.buffer.data();
    for (uint32_t n = 0; n < frames; ++n)
        filter.run(bus.stateFilter, 2, data[n * 2 + 0], data[n * 2 + 1]);
}

void applyFader(Bus &bus, uint32_t frames) {
    const float fader = bus.muted.load(std::memory_order_relaxed)
                            ? 0.0f : bus.targetVolume.load(std::memory_order_relaxed);
    const float target = fader * bus.stateGain;
    float gain = bus.currentVolume;
    const float step = (target - gain) / (float)frames;
    float *data = bus.buffer.data();
    for (uint32_t n = 0; n < frames; ++n) {
        gain += step;
        data[n * 2 + 0] *= gain;
        data[n * 2 + 1] *= gain;
    }
    bus.currentVolume = target;
}

void addScaled(float *dst, const float *src, uint32_t frames, float from, float to) {
    const float step = (to - from) / (float)frames;
    float gain = from;
    for (uint32_t n = 0; n < frames; ++n) {
        gain += step;
        dst[n * 2 + 0] += src[n * 2 + 0] * gain;
        dst[n * 2 + 1] += src[n * 2 + 1] * gain;
    }
}

} // namespace

bool BusGraph::foldDown(float *out, uint32_t frames, uint32_t sampleRate) {
    bool clean = true;
    for (int id : order) {
        Bus &bus = *buses[(size_t)id];
        clean &= runEffects(*this, bus, frames);
        applyStateFilter(bus, frames, sampleRate);
        applyFader(bus, frames);
        for (auto &send : bus.sends) {
            const float level = send->level.load(std::memory_order_relaxed);
            addScaled(buses[(size_t)send->target]->buffer.data(), bus.buffer.data(), frames,
                      send->current, level);
            send->current = level;
        }
        float *dst = bus.parent >= 0 ? buses[(size_t)bus.parent]->buffer.data() : out;
        addScaled(dst, bus.buffer.data(), frames, 1.0f, 1.0f);
    }
    return clean;
}

} // namespace aul
