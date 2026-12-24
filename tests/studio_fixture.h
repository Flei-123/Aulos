// SPDX-License-Identifier: MPL-2.0
// Shared helpers of the studio tests: a scratch folder that removes itself,
// generated tones and the command entry point as parsed JSON.
#ifndef AUL_TESTS_STUDIO_FIXTURE_H
#define AUL_TESTS_STUDIO_FIXTURE_H

#include "aulos_studio.h"
#include "core/json.h"
#include "core/math.h"
#include "harness.h"
#include "studio/clip.h"

#include <cstdlib>
#include <filesystem>

namespace fixture {

struct Scratch {
    std::string dir;
    Scratch() {
        const char *base = std::getenv("TMPDIR");
        std::string pattern = std::string(base ? base : "/tmp") + "/aulos-studio-XXXXXX";
        if (mkdtemp(&pattern[0])) dir = pattern;
    }
    ~Scratch() {
        std::error_code ignored;
        if (!dir.empty()) std::filesystem::remove_all(dir, ignored);
    }
};

inline std::vector<float> tone(double hz, double seconds, float amp = 0.5f) {
    std::vector<float> out((size_t)(seconds * aul::studio::kRate) * 2);
    for (size_t i = 0; i < out.size() / 2; ++i)
        out[i * 2] = out[i * 2 + 1] = amp * (float)std::sin(2.0 * aul::kPi * hz * (double)i / aul::studio::kRate);
    return out;
}

inline auljson::Value run(const char *command, const std::string &params) {
    char *reply = aul_studio_run(command, params.c_str());
    auljson::Value out;
    std::string error;
    auljson::parse(reply ? reply : "{}", out, error);
    aul_studio_free(reply);
    if (!out.memberBool("ok", false))
        std::printf("  %s: %s\n", command, out.memberString("error", "no reply").c_str());
    return out;
}

/* "data"."key" of a reply as a number */
inline double number(const auljson::Value &reply, const char *key) {
    const auljson::Value *data = reply.find("data");
    return data ? data->memberNumber(key, -999) : -999;
}

} // namespace fixture

#endif
