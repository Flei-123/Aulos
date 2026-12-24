// SPDX-License-Identifier: MPL-2.0
// Buses and the order in which they are folded towards the output.
#ifndef AUL_RUNTIME_BUS_H
#define AUL_RUNTIME_BUS_H

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace aul {

constexpr uint32_t kBlockFrames = 128; /* internal mixing block */

struct Bus {
    std::string name;
    int   parent = -1;
    std::atomic<float>   targetVolume{1.0f};
    std::atomic<uint8_t> muted{0};  /* separate from the fader, see aul_set_bus_mute */
    float currentVolume = 1.0f;
    std::vector<float> buffer;      /* audio thread scratch, stereo interleaved */
};

struct BusGraph {
    std::vector<std::unique_ptr<Bus>> buses;
    std::unordered_map<std::string, int> index;
    std::vector<int> order; /* every bus comes before the buses it feeds */

    int find(const std::string &name) const;
    int findOrCreate(const std::string &name);
    void setParent(int bus, int parent);
    void rebuildOrder();
    void clearBuffers(uint32_t frames);
    /* Applies the faders and sums every bus into its parent, roots into out. */
    void foldDown(float *out, uint32_t frames);
};

} // namespace aul

#endif
