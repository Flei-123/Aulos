// SPDX-License-Identifier: MPL-2.0
// Does the audio play what the score says?
#include "measure.h"
#include "pitch.h"

#include "core/fft.h"

#include <algorithm>

namespace aul::studio {

double scoreAgreement(const Clip &mix, const Score &score) {
    constexpr size_t kWindow = 8192;
    Fft fft(kWindow);
    std::vector<std::complex<float>> work(kWindow);
    double inScore = 0, total = 0;
    for (size_t at = 0; at + kWindow < mix.frames(); at += kWindow) {
        const double time = (double)(at + kWindow / 2) / kRate;
        bool sounding[12] = {};
        int classes = 0;
        for (const Track &t : score.tracks)
            for (const Note &n : t.notes) {
                if (!n.drum.empty() || score.seconds(n.beat) > time + 0.1) continue;
                if (score.seconds(n.beat + n.beats) < time - 0.25) continue; /* release and hall */
                if (!sounding[n.midi % 12]) ++classes;
                sounding[n.midi % 12] = true;
            }
        if (!classes) continue;
        for (size_t i = 0; i < kWindow; ++i) {
            const float window = 0.5f - 0.5f * std::cos(2 * kPi * (float)i / kWindow);
            work[i] = window * 0.5f * (mix.data[(at + i) * 2] + mix.data[(at + i) * 2 + 1]);
        }
        fft.transform(work.data(), false);
        for (size_t k = 1; k < kWindow / 2; ++k) {
            const float hz = (float)k * kRate / kWindow;
            if (hz < 110 || hz > 2000) continue;
            const double power = std::norm(work[k]);
            total += power;
            if (sounding[(int)std::lround(midiFromHz(hz)) % 12]) inScore += power;
        }
    }
    return total > 0 ? 100.0 * inScore / total : 0.0;
}

namespace {

/* seconds after a note starts: the attack is skipped, then about 170 ms */
constexpr double kReadFrom = 0.08, kReadTo = 0.26;

} // namespace

void findWrongNotes(const Clip &stem, const Score &score, const Track &track, std::vector<WrongNote> &out,
                    int &checked) {
    for (const Note &n : track.notes) {
        if (!n.drum.empty()) continue;
        const double from = score.seconds(n.beat), to = score.seconds(n.beat + n.beats * n.length);
        if (to - from < 0.3) continue;
        /* YIN knows one voice: no other note may be written inside the window it
         * reads. The neighbours of a legato line only touch it, and count as alone. */
        const bool alone = std::none_of(track.notes.begin(), track.notes.end(), [&](const Note &m) {
            return &m != &n && score.seconds(m.beat) < from + kReadTo &&
                   score.seconds(m.beat + m.beats) > from + kReadFrom;
        });
        if (!alone) continue;
        const Pitch p = detectPitch(stem, (size_t)((from + kReadFrom) * kRate));
        if (p.hz <= 0 || p.confidence < 0.8f) continue;
        ++checked;
        double cents = std::fmod((midiFromHz(p.hz) - (float)n.midi) * 100.0, 1200.0);
        if (cents > 600) cents -= 1200;
        if (cents < -600) cents += 1200; /* octave doubling is not a wrong note */
        if (std::fabs(cents) > 60) out.push_back({track.name, from, cents, n.midi});
    }
}

} // namespace aul::studio
