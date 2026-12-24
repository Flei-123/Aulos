// SPDX-License-Identifier: MPL-2.0
// Minimal assertions shared by the Aulos test programs.
#ifndef AUL_TESTS_HARNESS_H
#define AUL_TESTS_HARNESS_H

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace harness {

inline int passed = 0, failed = 0;

inline void check(const char *name, bool ok, const std::string &detail = "") {
    ok ? ++passed : ++failed;
    std::printf("  %s  %-52s %s\n", ok ? "PASS" : "FAIL", name, detail.c_str());
}

inline void near(const char *name, double measured, double expected, double tolerance) {
    check(name, std::fabs(measured - expected) <= tolerance,
          "measured " + std::to_string(measured) + ", expected " + std::to_string(expected));
}

inline int report() {
    std::printf("\n%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}

/* a 16 bit wav file from interleaved floats, for tests that need their own input */
inline bool writeWav(const std::string &path, const std::vector<float> &data, int channels, int rate) {
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const auto u32 = [f](unsigned v) { std::fwrite(&v, 4, 1, f); };
    const auto u16 = [f](unsigned short v) { std::fwrite(&v, 2, 1, f); };
    const unsigned bytes = (unsigned)data.size() * 2;
    std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f);
    u32(16); u16(1); u16((unsigned short)channels); u32(rate); u32(rate * channels * 2);
    u16((unsigned short)(channels * 2)); u16(16);
    std::fwrite("data", 1, 4, f); u32(bytes);
    for (float v : data) {
        const float c = v < -1 ? -1 : (v > 1 ? 1 : v);
        u16((unsigned short)(short)std::lround(c * 32767.0f));
    }
    std::fclose(f);
    return true;
}

} // namespace harness

#endif
