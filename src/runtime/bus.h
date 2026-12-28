// SPDX-License-Identifier: MPL-2.0
// Buses and the order in which they are folded towards the output.
#ifndef AUL_RUNTIME_BUS_H
#define AUL_RUNTIME_BUS_H

#include "core/lowpass.h"
#include "fx/effect.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace aul {

constexpr uint32_t kBlockFrames = 128; /* internal mixing block */

/* Post fader copy of a bus into another one, e.g. everything into one hall. */
struct Send {
    int target = 0;
    std::atomic<float> level{0.0f};
    float current = 0.0f; /* audio thread */
};

struct Bus {
    std::string name;
    int   parent = -1;
    std::atomic<float>   targetVolume{1.0f};
    std::atomic<uint8_t> muted{0};  /* separate from the fader, see aul_set_bus_mute */
    float currentVolume = 1.0f;
    /* what the active mix states add on top of the fader, audio thread only */
    float stateGain = 1.0f;
    float stateCutoff = 22000.0f;
    LowPassState stateFilter;
    std::vector<float> buffer;      /* audio thread scratch, stereo interleaved */
    std::vector<std::unique_ptr<fx::Effect>> effects; /* pre fader, in order */
    std::vector<int> keys;          /* per effect: sidechain bus or -1 */
    std::vector<std::unique_ptr<Send>> sends;
};

struct BusGraph {
    std::vector<std::unique_ptr<Bus>> buses;
    std::unordered_map<std::string, int> index;
    std::vector<int> order; /* every bus comes before the buses it feeds */

    int find(const std::string &name) const;
    int findOrCreate(const std::string &name);
    void setParent(int bus, int parent);
    /* false when parents, sends and sidechains form a loop */
    bool rebuildOrder();
    void clearBuffers(uint32_t frames);
    /* Runs effects and faders, feeds sends and sums every bus into its parent,
     * roots into out. Returns false if a bus had to be silenced (NaN/Inf). */
    bool foldDown(float *out, uint32_t frames, uint32_t sampleRate);
};

/* A single NaN would poison every filter downstream and stay there forever. */
bool silenceIfNotFinite(float *stereo, uint32_t frames);

} // namespace aul

#endif
