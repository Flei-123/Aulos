// SPDX-License-Identifier: MPL-2.0
#include "segment.h"

#include <algorithm>

namespace aul::voice {
namespace {

constexpr float kBurstMs = 12.0f;
constexpr float kBreathShare = 0.4f;   /* of an unvoiced stop */

} // namespace

float totalMs(const std::vector<Segment> &segments) {
    float total = 0.0f;
    for (const Segment &s : segments) total += s.ms;
    return total;
}

void addPhone(std::vector<Segment> &out, const Phone &phone, float ms, int word) {
    if (phone.kind != PhoneKind::Stop || phone.frication <= 0.0f) {
        out.push_back({&phone, Part::Whole, ms, word});
        return;
    }
    const float breath = phone.voice > 0.0f ? 0.0f : ms * kBreathShare;
    out.push_back({&phone, Part::Closure, std::max(20.0f, ms - kBurstMs - breath), word});
    out.push_back({&phone, Part::Burst, kBurstMs, word});
    if (breath > 0.0f) out.push_back({&phone, Part::Breath, breath, word});
}

std::vector<Sound> soundsOf(const std::string &transcription) {
    std::vector<Sound> out;
    size_t at = 0;
    while (at < transcription.size()) {
        size_t end = transcription.find(' ', at);
        if (end == std::string::npos) end = transcription.size();
        std::string name = transcription.substr(at, end - at);
        at = end + 1;
        const bool stressed = !name.empty() && name[0] == '\'';
        if (stressed) name.erase(0, 1);
        if (const Phone *phone = findPhone(name)) out.push_back({phone, stressed});
    }
    return out;
}

} // namespace aul::voice
