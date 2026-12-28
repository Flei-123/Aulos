// SPDX-License-Identifier: MPL-2.0
// Banks and samples held in memory, so event tests need no asset files.
#ifndef AUL_TESTS_EVENT_FIXTURE_H
#define AUL_TESTS_EVENT_FIXTURE_H

#include "aulos.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace fixture {

constexpr uint32_t kRate = 48000;

inline std::map<std::string, std::string> &files() {
    static std::map<std::string, std::string> held;
    return held;
}

/* 16 bit mono WAV of the given samples */
inline std::string wav(const std::vector<float> &samples) {
    std::string out = "RIFF....WAVEfmt ";
    auto put = [&out](uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i) out += (char)((value >> (8 * i)) & 0xFF);
    };
    put(16, 4); put(1, 2); put(1, 2); put(kRate, 4); put(kRate * 2, 4); put(2, 2); put(16, 2);
    out += "data";
    put((uint32_t)samples.size() * 2, 4);
    for (float s : samples) put((uint32_t)(int32_t)std::lround(s * 32767.0f), 2);
    const uint32_t size = (uint32_t)out.size() - 8;
    for (int i = 0; i < 4; ++i) out[4 + i] = (char)((size >> (8 * i)) & 0xFF);
    return out;
}

inline std::vector<float> constant(float level, double seconds) {
    return std::vector<float>((size_t)(seconds * kRate), level);
}

inline std::vector<float> tone(float level, double hz, double seconds) {
    std::vector<float> out = constant(0.0f, seconds);
    for (size_t i = 0; i < out.size(); ++i)
        out[i] = level * (float)std::sin(6.283185307179586 * hz * (double)i / kRate);
    return out;
}

inline int readFile(const char *path, void **out, size_t *len, void *) {
    auto it = files().find(path);
    if (it == files().end()) return 0;
    *out = std::malloc(it->second.size());
    std::memcpy(*out, it->second.data(), it->second.size());
    *len = it->second.size();
    return 1;
}

inline void releaseFile(void *bytes, void *) { std::free(bytes); }

/* An offline system with the bank loaded; NULL plus `error` when refused. */
inline aul_system *open(const std::string &bank, std::string *error = nullptr) {
    files()["bank.json"] = bank;
    aul_config config = {kRate, 32, 0, nullptr};
    aul_system *sys = nullptr;
    aul_create(&config, &sys);
    aul_set_reader(sys, readFile, releaseFile, nullptr);
    if (aul_load_bank(sys, "bank.json") == AUL_OK) return sys;
    if (error) *error = aul_last_error(sys);
    aul_destroy(sys);
    return nullptr;
}

/* Left channel of the next `seconds`. */
inline std::vector<float> render(aul_system *sys, double seconds) {
    const uint32_t frames = (uint32_t)(seconds * kRate + 0.5);
    std::vector<float> stereo((size_t)frames * 2), left(frames);
    aul_render(sys, stereo.data(), frames);
    aul_update(sys);
    for (uint32_t i = 0; i < frames; ++i) left[i] = stereo[(size_t)i * 2];
    return left;
}

inline float peak(const std::vector<float> &x, double from = 0.0, double to = 1e9) {
    float top = 0.0f;
    for (size_t i = (size_t)(from * kRate); i < x.size() && i < (size_t)(to * kRate); ++i)
        top = std::fabs(x[i]) > top ? std::fabs(x[i]) : top;
    return top;
}

struct Score {
    int passed = 0, failed = 0;
    void check(const char *what, bool ok, const std::string &detail = "") {
        (ok ? passed : failed) += 1;
        std::printf("  %s  %-55s %s\n", ok ? "PASS" : "FAIL", what, detail.c_str());
    }
    int finish() const {
        std::printf("%d passed, %d failed\n", passed, failed);
        return failed ? 1 : 0;
    }
};

} // namespace fixture

#endif
