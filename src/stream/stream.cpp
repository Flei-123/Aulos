// SPDX-License-Identifier: MPL-2.0
#include "stream.h"

#include <algorithm>
#include <chrono>
#include <cmath>

#if defined(__EMSCRIPTEN__) || defined(AULOS_NO_DEVICE)
#  define AUL_STREAM_NO_THREAD 1
#endif

namespace aul {
namespace {

constexpr uint32_t kChunk = 2048;
constexpr uint32_t kPrefill = 16384; /* decoded before play() returns */

} // namespace

StreamPool::~StreamPool() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        quit_ = true;
    }
    wake_.notify_all();
    if (worker_.joinable()) worker_.join();
    for (Slot &slot : slots_)
        if (slot.state.load() != Free) close(slot);
}

bool StreamPool::openDecoder(Slot &slot, uint32_t sampleRate) {
    /* channel count 0 keeps the file's own; more than two is folded down */
    for (ma_uint32 wanted = 0;; wanted = 2) {
        ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, wanted, sampleRate);
        const StreamSource &src = slot.source;
        const ma_result result =
            src.bytes ? ma_decoder_init_memory(src.bytes->data(), src.bytes->size(), &cfg, &slot.decoder)
                      : ma_decoder_init_file(src.path.c_str(), &cfg, &slot.decoder);
        if (result != MA_SUCCESS) return false;
        if (slot.decoder.outputChannels <= 2) return true;
        ma_decoder_uninit(&slot.decoder);
    }
}

int StreamPool::open(const StreamSource &source, bool loop, uint32_t sampleRate) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (int i = 0; i < kSlots; ++i) {
        Slot &slot = slots_[i];
        if (slot.state.load(std::memory_order_acquire) != Free) continue;
        slot.source = source;
        if (!openDecoder(slot, sampleRate)) return -1;
        slot.channels = slot.decoder.outputChannels;
        slot.loop = loop;
        slot.ring.resize((size_t)kRingFrames * 2);
        slot.read.store(0);
        slot.written.store(0);
        slot.eof.store(false);
        fill(slot, kPrefill);
        slot.state.store(Playing, std::memory_order_release);
        return i;
    }
    return -1;
}

void StreamPool::fill(Slot &slot, uint32_t limit) {
    float chunk[kChunk * 2];
    uint64_t written = slot.written.load(std::memory_order_relaxed);
    bool rewound = false;
    while (!slot.eof.load(std::memory_order_relaxed)) {
        const uint32_t used = (uint32_t)(written - slot.read.load(std::memory_order_acquire));
        if (used + kChunk > std::min(limit, kRingFrames)) break;
        ma_uint64 got = 0;
        ma_decoder_read_pcm_frames(&slot.decoder, chunk, kChunk, &got);
        for (ma_uint64 n = 0; n < got; ++n) {
            float *out = &slot.ring[(size_t)((written + n) % kRingFrames) * 2];
            const float l = chunk[n * slot.channels];
            const float r = slot.channels > 1 ? chunk[n * slot.channels + 1] : l;
            out[0] = std::isfinite(l) ? l : 0.0f;
            out[1] = std::isfinite(r) ? r : 0.0f;
        }
        written += got;
        slot.written.store(written, std::memory_order_release);
        if (got == kChunk) continue;
        /* a second rewind without data means the file is empty */
        if (!slot.loop || (rewound && got == 0)) slot.eof.store(true, std::memory_order_release);
        else {
            ma_decoder_seek_to_pcm_frame(&slot.decoder, 0);
            rewound = got == 0;
        }
    }
}

void StreamPool::close(Slot &slot) {
    ma_decoder_uninit(&slot.decoder);
    slot.source = StreamSource();
    slot.state.store(Free, std::memory_order_release);
}

void StreamPool::release(int slot) {
    if (slot >= 0 && slot < kSlots) slots_[slot].state.store(Released, std::memory_order_release);
}

void StreamPool::service() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (Slot &slot : slots_) {
        const int state = slot.state.load(std::memory_order_acquire);
        if (state == Playing) fill(slot, kRingFrames);
        else if (state == Released) close(slot);
    }
}

void StreamPool::startWorker() {
#if !defined(AUL_STREAM_NO_THREAD)
    if (worker_.joinable()) return;
    worker_ = std::thread([this] {
        std::unique_lock<std::mutex> lock(mutex_);
        while (!quit_) {
            lock.unlock();
            service();
            lock.lock();
            wake_.wait_for(lock, std::chrono::milliseconds(20), [this] { return quit_; });
        }
    });
#endif
}

} // namespace aul
