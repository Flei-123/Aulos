// SPDX-License-Identifier: MPL-2.0
// Long files are decoded while they play. A worker thread (offline systems:
// the render call itself) fills one ring per stream, the audio thread drains it.
#ifndef AUL_STREAM_STREAM_H
#define AUL_STREAM_STREAM_H

#include "core/miniaudio_config.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace aul {

/* Where a stream reads from: a path on disk, or the still encoded bytes of an
 * archive entry kept in memory. */
struct StreamSource {
    std::string path;
    std::shared_ptr<const std::vector<uint8_t>> bytes; /* null -> the file */
};

class StreamPool {
public:
    static constexpr int kSlots = 16;
    static constexpr uint32_t kRingFrames = 1u << 16; /* 1.4 s at 48 kHz */

    StreamPool() = default;
    ~StreamPool();

    /* game threads */
    int open(const StreamSource &source, bool loop, uint32_t sampleRate); /* -1: no slot / bad file */
    void startWorker();
    void service(); /* refill playing streams, close released ones */

    /* audio thread */
    void release(int slot);
    uint32_t channels(int slot) const { return slots_[slot].channels; }
    bool ended(int slot) const { return slots_[slot].eof.load(std::memory_order_acquire); }
    uint32_t available(int slot) const {
        const Slot &s = slots_[slot];
        return (uint32_t)(s.written.load(std::memory_order_acquire) -
                          s.read.load(std::memory_order_relaxed));
    }
    const float *frame(int slot, uint32_t ahead) const {
        const Slot &s = slots_[slot];
        const uint64_t index = s.read.load(std::memory_order_relaxed) + ahead;
        return &s.ring[(size_t)(index % kRingFrames) * 2];
    }
    void consume(int slot, uint32_t frames) {
        Slot &s = slots_[slot];
        s.read.store(s.read.load(std::memory_order_relaxed) + frames, std::memory_order_release);
    }
    std::atomic<uint64_t> underruns{0};

private:
    enum State { Free = 0, Playing, Released };

    struct Slot {
        std::atomic<int> state{Free};
        std::atomic<uint64_t> read{0}, written{0};
        std::atomic<bool> eof{false};
        uint32_t channels = 2; /* of the source; the ring is always stereo */
        bool loop = false;
        StreamSource source;
        ma_decoder decoder{};
        std::vector<float> ring;
    };

    bool openDecoder(Slot &slot, uint32_t sampleRate);
    void fill(Slot &slot, uint32_t limit);
    void close(Slot &slot);

    Slot slots_[kSlots];
    std::mutex mutex_; /* game and worker threads only, never the audio thread */
    std::thread worker_;
    std::condition_variable wake_;
    bool quit_ = false;
};

} // namespace aul

#endif
