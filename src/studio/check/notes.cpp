// SPDX-License-Identifier: MPL-2.0
// Does the audio play what the score says?
#include "measure.h"
#include "pitch.h"

#include "core/fft.h"

#include <algorithm>

namespace aul::studio {

namespace {

constexpr size_t kSpectrum = 8192;

/* Hann windowed spectrum of the mono sum, from frame `at` */
void spectrum(const Clip &clip, size_t at, Fft &fft, std::vector<std::complex<float>> &work) {
    for (size_t i = 0; i < kSpectrum; ++i) {
        const float window = 0.5f - 0.5f * std::cos(2 * kPi * (float)i / kSpectrum);
        const bool inside = at + i < clip.frames();
        work[i] = inside ? window * 0.5f * (clip.data[(at + i) * 2] + clip.data[(at + i) * 2 + 1]) : 0.0f;
    }
    fft.transform(work.data(), false);
}

} // namespace

double scoreAgreement(const Clip &mix, const Score &score) {
    Fft fft(kSpectrum);
    std::vector<std::complex<float>> work(kSpectrum);
    double inScore = 0, total = 0;
    for (size_t at = 0; at + kSpectrum < mix.frames(); at += kSpectrum) {
        const double time = (double)(at + kSpectrum / 2) / kRate;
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
        spectrum(mix, at, fft, work);
        for (size_t k = 1; k < kSpectrum / 2; ++k) {
            const float hz = (float)k * kRate / kSpectrum;
            if (hz < 110 || hz > 2000) continue;
            const double power = std::norm(work[k]);
            total += power;
            if (sounding[(int)std::lround(midiFromHz(hz)) % 12]) inScore += power;
        }
    }
    return total > 0 ? 100.0 * inScore / total : 0.0;
}

namespace {

/* One reading covers about 120 ms. It is taken from the middle of a note, where
 * slow attacks are over and the release of the note before has died away; a short
 * note is read right after its attack. */
constexpr double kReading = 0.13, kEarliest = 0.08, kLatest = 1.5, kGlideStep = 0.15;

constexpr double kRing = 2.0; /* plucked and struck notes ring on this long */

/* cents from hz to the note, folded into one octave: doubling is not a wrong note */
double offCents(float hz, float midi) {
    double off = std::fmod((midiFromHz(hz) - midi) * 100.0, 1200.0);
    if (off > 600) off -= 1200;
    if (off < -600) off += 1200;
    return off;
}

bool onPitch(float hz, float midi) { return std::fabs(offCents(hz, midi)) <= 60; }

/* The window is shared with no other written note. The neighbours of a legato
 * line only touch it, and count as alone. */
bool alone(const Score &score, const Track &track, const Note &n, double at) {
    return std::none_of(track.notes.begin(), track.notes.end(), [&](const Note &m) {
        return &m != &n && score.seconds(m.beat) < at + kReading && score.seconds(m.beat + m.beats) > at;
    });
}

/* a pitch that moves (riser, bend) is no note that could be wrong */
bool glides(const Clip &stem, double at, float hz) {
    const Pitch later = detectPitch(stem, (size_t)((at + kGlideStep) * kRate));
    return later.hz > 0 && !onPitch(later.hz, midiFromHz(hz));
}

/* Ringing notes (harp, bell, hall) add up to a pitch nobody played. Then the
 * question is whether the written fundamental is clearly there. */
bool ringsUnder(const Clip &stem, const Score &score, const Track &track, const Note &n, double at) {
    const double start = score.seconds(n.beat);
    const bool earlier = std::any_of(track.notes.begin(), track.notes.end(), [&](const Note &m) {
        return m.beat < n.beat && score.seconds(m.beat + m.beats) > start - kRing;
    });
    if (!earlier) return false;
    Fft fft(kSpectrum);
    std::vector<std::complex<float>> work(kSpectrum);
    spectrum(stem, (size_t)(at * kRate), fft, work);
    double strongest = 0, written = 0;
    for (size_t k = 1; k < kSpectrum / 2; ++k) {
        const double power = std::norm(work[k]);
        strongest = std::max(strongest, power);
        if (std::fabs((midiFromHz((float)k * kRate / kSpectrum) - (float)n.midi) * 100) <= 50)
            written = std::max(written, power);
    }
    return written > 0.25 * strongest;
}

} // namespace

void findWrongNotes(const Clip &stem, const Score &score, const Track &track, std::vector<WrongNote> &out,
                    int &checked) {
    for (const Note &n : track.notes) {
        if (!n.drum.empty()) continue;
        const double from = score.seconds(n.beat), to = score.seconds(n.beat + n.beats * n.length);
        if (to - from < 0.3) continue;
        const double at = from + std::clamp((to - from - kReading) * 0.5, kEarliest, kLatest);
        if (!alone(score, track, n, at)) continue; /* YIN knows one voice */
        const Pitch p = detectPitch(stem, (size_t)(at * kRate));
        if (p.hz <= 0 || p.confidence < 0.8f) continue;
        if (at + kGlideStep + kReading < to && glides(stem, at, p.hz)) continue;
        const bool wrong = !onPitch(p.hz, (float)n.midi);
        if (wrong && ringsUnder(stem, score, track, n, at)) continue;
        ++checked;
        if (wrong) out.push_back({track.name, from, offCents(p.hz, (float)n.midi), n.midi});
    }
}

} // namespace aul::studio
