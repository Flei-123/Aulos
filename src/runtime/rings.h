// SPDX-License-Identifier: MPL-2.0
// The only two paths between game threads and the audio thread.
#ifndef AUL_RUNTIME_RINGS_H
#define AUL_RUNTIME_RINGS_H

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

namespace aul {

enum CmdType {
    CMD_START = 0,
    CMD_STOP,
    CMD_STOP_ALL,
    CMD_SET_POSITION,
    CMD_SET_VOLUME,
    CMD_SET_PITCH,
    CMD_SET_PARAM,
    CMD_SET_EFFECT, /* slot = bus, a = effect, b = parameter */
    CMD_SET_OCCLUSION,
    CMD_PAUSE_VOICES, /* a = bus that goes on or -1, b = on */
    CMD_STATE,    /* a = state, b = on, f0 = fade seconds */
    CMD_MUSIC_INTENSITY, /* f0 */
    CMD_MUSIC_STINGER,   /* a = stinger */
    CMD_MUSIC_STOP       /* f0 = fade seconds */
};

struct Command {
    uint32_t type = 0;
    uint32_t slot = 0;
    uint32_t generation = 0;
    int32_t  a = 0;            /* eventId / param index                       */
    int32_t  b = 0;            /* sampleId / effect parameter                 */
    int32_t  stream = -1;      /* CMD_START: stream slot of a streamed event  */
    int32_t  busOverride = -1; /* CMD_START: >= 0 routes the voice to this bus */
    float    f0 = 0, f1 = 0;   /* volume / pitch / fade / param value         */
    float    px = 0, py = 0, pz = 0;
    float    vx = 0, vy = 0, vz = 0;
    /* CMD_START: what the caller asked for on top of the bank */
    float    userVolume = 1.0f, userPitch = 1.0f, occlusion = 0.0f;
    uint32_t delayFrames = 0;
    double   cursor = 0.0;
};

struct Reclaim {
    uint32_t slot = 0;
    uint32_t generation = 0;
};

/* Fixed size ring with one consumer that never blocks. */
template <class T>
class Ring {
public:
    explicit Ring(size_t capacity) : buf_(capacity) {}

    /* single producer only */
    bool push(const T &item) {
        size_t head = head_.load(std::memory_order_relaxed);
        size_t next = (head + 1) % buf_.size();
        if (next == tail_.load(std::memory_order_acquire)) return false; /* full */
        buf_[head] = item;
        head_.store(next, std::memory_order_release);
        return true;
    }

    bool pop(T &out) {
        size_t tail = tail_.load(std::memory_order_relaxed);
        if (tail == head_.load(std::memory_order_acquire)) return false;
        out = buf_[tail];
        tail_.store((tail + 1) % buf_.size(), std::memory_order_release);
        return true;
    }

private:
    std::vector<T>      buf_;
    std::atomic<size_t> head_{0};
    std::atomic<size_t> tail_{0};
};

/* Many game threads may post commands: producers serialise on a mutex, the
 * audio thread (consumer) still never locks. */
class CommandRing {
public:
    explicit CommandRing(size_t capacity) : ring_(capacity) {}
    bool push(const Command &c) {
        std::lock_guard<std::mutex> lock(mutex_);
        return ring_.push(c);
    }
    bool pop(Command &out) { return ring_.pop(out); }

private:
    Ring<Command> ring_;
    std::mutex    mutex_;
};

} // namespace aul

#endif
