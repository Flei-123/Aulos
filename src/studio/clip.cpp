// SPDX-License-Identifier: MPL-2.0
#include "clip.h"

#include "core/files.h"
#include "core/math.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>

namespace aul::studio {

void Clip::mix(const Clip &other, size_t at, float gain) {
    grow(at + other.frames());
    for (size_t i = 0; i < other.data.size(); ++i) data[at * 2 + i] += other.data[i] * gain;
}

void Clip::scale(float gain) {
    for (float &v : data) v *= gain;
}

float Clip::peak() const {
    float p = 0.0f;
    for (float v : data) p = std::max(p, std::fabs(v));
    return p;
}

bool writeWav(const std::string &path, const Clip &clip) {
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const auto u32 = [f](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    const auto u16 = [f](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    const uint32_t bytes = (uint32_t)clip.data.size() * 2;
    std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f);
    u32(16); u16(1); u16(2); u32(kRate); u32(kRate * 4); u16(4); u16(16);
    std::fwrite("data", 1, 4, f); u32(bytes);

    std::vector<int16_t> pcm(clip.data.size());
    uint32_t seed = 0x5eed5eedu;
    for (size_t i = 0; i < clip.data.size(); ++i) {
        /* digital silence stays silent, so loops and tails end clean */
        const float dither = clip.data[i] == 0.0f ? 0.0f : (randomUnit(seed) - randomUnit(seed));
        const float v = clip.data[i] * 32767.0f + dither;
        pcm[i] = (int16_t)std::lround(clampf(v, -32768.0f, 32767.0f));
    }
    const bool ok = std::fwrite(pcm.data(), 2, pcm.size(), f) == pcm.size();
    return std::fclose(f) == 0 && ok;
}

bool readClip(const std::string &path, Clip &out) {
    std::vector<uint8_t> bytes;
    std::vector<float> data;
    uint32_t channels = 0;
    if (!FileSource().readAll(path, bytes) || !decodeAudio(bytes, kRate, data, channels)) return false;
    const size_t frames = data.size() / channels;
    out.data.clear();
    out.resize(frames);
    for (size_t i = 0; i < frames; ++i) {
        out.data[i * 2] = data[i * channels];
        out.data[i * 2 + 1] = data[i * channels + (channels > 1 ? 1 : 0)];
    }
    return true;
}

bool makeDirs(const std::string &path) {
    std::error_code error;
    if (path.empty()) return true;
    std::filesystem::create_directories(path, error);
    return std::filesystem::is_directory(path, error);
}

bool readText(const std::string &path, std::string &out) {
    std::vector<uint8_t> bytes;
    if (!FileSource().readAll(path, bytes)) return false;
    out.assign(bytes.begin(), bytes.end());
    return true;
}

bool writeText(const std::string &path, const std::string &text) {
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    return std::fclose(f) == 0 && ok;
}

} // namespace aul::studio
