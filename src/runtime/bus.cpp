// SPDX-License-Identifier: MPL-2.0
#include "bus.h"

#include <algorithm>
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

void BusGraph::rebuildOrder() {
    const size_t count = buses.size();
    std::vector<int> depth(count, 0);
    for (size_t i = 0; i < count; ++i) {
        size_t guard = 0; /* a parent cycle in a bank must not hang the loader */
        for (int p = buses[i]->parent; p >= 0 && guard++ < count; p = buses[(size_t)p]->parent) ++depth[i];
    }
    order.resize(count);
    for (size_t i = 0; i < count; ++i) order[i] = (int)i;
    std::stable_sort(order.begin(), order.end(),
                     [&](int a, int b) { return depth[(size_t)a] > depth[(size_t)b]; });
}

void BusGraph::clearBuffers(uint32_t frames) {
    for (auto &bus : buses) std::memset(bus->buffer.data(), 0, sizeof(float) * (size_t)frames * 2);
}

void BusGraph::foldDown(float *out, uint32_t frames) {
    for (int id : order) {
        Bus &bus = *buses[(size_t)id];
        float target = bus.muted.load(std::memory_order_relaxed)
                       ? 0.0f : bus.targetVolume.load(std::memory_order_relaxed);
        float gain = bus.currentVolume;
        float step = (target - gain) / (float)frames;
        const float *src = bus.buffer.data();
        float *dst = bus.parent >= 0 ? buses[(size_t)bus.parent]->buffer.data() : out;
        for (uint32_t n = 0; n < frames; ++n) {
            gain += step;
            dst[n * 2 + 0] += src[n * 2 + 0] * gain;
            dst[n * 2 + 1] += src[n * 2 + 1] * gain;
        }
        bus.currentVolume = target;
    }
}

} // namespace aul
