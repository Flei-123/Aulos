// SPDX-License-Identifier: MPL-2.0
// Audio thread: the two ways a voice gets its source frames.
#ifndef AUL_RUNTIME_READERS_H
#define AUL_RUNTIME_READERS_H

#include "system.h"

#include <algorithm>

namespace aul {

/* A decoded sample held in memory, read with linear interpolation. */
struct SampleReader {
    const Sample &smp;
    bool loop;

    uint32_t channels() const { return smp.channels; }

    bool read(Voice &v, float &left, float &right) const {
        const uint64_t frames = smp.frames;
        if (v.cursor >= (double)frames) {
            if (!loop) return false;
            v.cursor -= (double)frames;
            if (v.cursor < 0.0) v.cursor = 0.0;
        }
        uint64_t i0 = (uint64_t)v.cursor;
        uint64_t i1 = i0 + 1;
        if (i1 >= frames) i1 = loop ? 0 : i0;
        float frac = (float)(v.cursor - (double)i0);
        const uint32_t ch = smp.channels;
        if (ch == 1) {
            float a = smp.data[(size_t)i0];
            float b = smp.data[(size_t)i1];
            left = right = a + (b - a) * frac;
        } else {
            float a0 = smp.data[(size_t)(i0 * ch + 0)];
            float b0 = smp.data[(size_t)(i1 * ch + 0)];
            float a1 = smp.data[(size_t)(i0 * ch + 1)];
            float b1 = smp.data[(size_t)(i1 * ch + 1)];
            left  = a0 + (b0 - a0) * frac;
            right = a1 + (b1 - a1) * frac;
        }
        return true;
    }

    void advance(Voice &v, double pitch) const { v.cursor += pitch; }
};

/* The same reading rule over a ring that a worker thread keeps filling. */
struct StreamReader {
    StreamPool &pool;
    const int slot;
    bool starved = false;

    uint32_t channels() const { return pool.channels(slot); }

    bool read(Voice &v, float &left, float &right) {
        const uint32_t ready = pool.available(slot);
        const bool ended = pool.ended(slot);
        starved = !ended && ready < 2;
        if (starved) {
            pool.underruns.fetch_add(1, std::memory_order_relaxed);
            left = right = 0.0f;
            return true;
        }
        if (ready == 0) return false;
        const float *a = pool.frame(slot, 0);
        const float *b = pool.frame(slot, ready > 1 ? 1 : 0);
        const float frac = (float)v.cursor;
        left = a[0] + (b[0] - a[0]) * frac;
        right = a[1] + (b[1] - a[1]) * frac;
        return true;
    }

    void advance(Voice &v, double pitch) {
        if (starved) return;
        v.cursor += pitch;
        uint32_t whole = (uint32_t)v.cursor;
        v.cursor -= whole;
        pool.consume(slot, std::min(whole, pool.available(slot)));
    }
};

} // namespace aul

#endif
