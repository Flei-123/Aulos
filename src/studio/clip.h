// SPDX-License-Identifier: MPL-2.0
// Offline audio: a growable stereo buffer and its file formats.
#ifndef AUL_STUDIO_CLIP_H
#define AUL_STUDIO_CLIP_H

#include "core/math.h"

#include <cstdint>
#include <string>
#include <vector>

namespace aul::studio {

constexpr uint32_t kRate = 48000; /* everything the studio writes */

struct Clip {
    std::vector<float> data; /* interleaved stereo */

    size_t frames() const { return data.size() / 2; }
    void resize(size_t frames) { data.resize(frames * 2, 0.0f); }
    void grow(size_t frames) { if (frames > this->frames()) resize(frames); }
    void mix(const Clip &other, size_t at, float gain = 1.0f);
    void scale(float gain);
    float peak() const;
};

/* 16 bit with seeded TPDF dither: the same input writes the same file */
bool writeWav(const std::string &path, const Clip &clip);
/* any wav/flac/mp3, resampled to kRate; mono is copied to both sides */
bool readClip(const std::string &path, Clip &out);

bool makeDirs(const std::string &path);
bool readText(const std::string &path, std::string &out);
bool writeText(const std::string &path, const std::string &text);

} // namespace aul::studio

#endif
