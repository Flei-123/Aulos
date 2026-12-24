// SPDX-License-Identifier: MPL-2.0
// Spectrum, stereo image, tempo and audible defects.
#include "measure.h"

#include "core/fft.h"

#include <algorithm>

namespace aul::studio {

const char *const kBandNames[kBandCount] = {"sub", "bass", "low_mid", "mid", "high_mid", "presence", "air"};

namespace {

constexpr size_t kWindow = 4096;

/* power spectrum of the mono sum, Hann windowed, from frame `at` */
void powerAt(const Fft &fft, const Clip &clip, size_t at, std::vector<std::complex<float>> &work,
             std::vector<float> &power) {
    for (size_t i = 0; i < fft.size(); ++i) {
        const float x = at + i < clip.frames()
                            ? 0.5f * (clip.data[(at + i) * 2] + clip.data[(at + i) * 2 + 1]) : 0.0f;
        const float window = 0.5f - 0.5f * std::cos(2 * kPi * (float)i / (float)fft.size());
        work[i] = x * window;
    }
    fft.transform(work.data(), false);
    for (size_t k = 0; k < power.size(); ++k) power[k] = std::norm(work[k]);
}

} // namespace

Spectrum measureSpectrum(const Clip &clip) {
    static const float kEdges[kBandCount + 1] = {20, 60, 250, 500, 2000, 4000, 8000, 20000};
    Fft fft(kWindow);
    std::vector<std::complex<float>> work(kWindow);
    std::vector<float> power(kWindow / 2);
    double bands[kBandCount] = {}, total = 0;
    for (size_t at = 0; at < clip.frames(); at += kWindow / 2) {
        powerAt(fft, clip, at, work, power);
        for (size_t k = 1; k < power.size(); ++k) {
            const float hz = (float)k * kRate / kWindow;
            for (int b = 0; b < kBandCount; ++b)
                if (hz >= kEdges[b] && hz < kEdges[b + 1]) {
                    bands[b] += power[k];
                    total += power[k];
                }
        }
    }
    Spectrum out;
    for (int b = 0; b < kBandCount; ++b)
        out.bandDb[b] = total > 0 ? 10.0 * std::log10(bands[b] / total + 1e-12) : -120.0;
    return out;
}

Stereo measureStereo(const Clip &clip) {
    double l = 0, r = 0, lr = 0, side = 0, mid = 0;
    for (size_t i = 0; i < clip.frames(); ++i) {
        const double a = clip.data[i * 2], b = clip.data[i * 2 + 1];
        l += a * a; r += b * b; lr += a * b;
        side += (a - b) * (a - b); mid += (a + b) * (a + b);
    }
    Stereo out;
    if (l <= 0 || r <= 0) return out;
    out.balanceDb = 10.0 * std::log10(l / r);
    out.correlation = lr / std::sqrt(l * r);
    out.width = mid > 0 ? std::sqrt(side / mid) : 1.0;
    return out;
}

double estimateTempo(const Clip &clip, double expected) {
    constexpr size_t kFrame = 1024, kHop = 480; /* 10 ms */
    Fft fft(kFrame);
    std::vector<std::complex<float>> work(kFrame);
    std::vector<float> power(kFrame / 2), last(kFrame / 2, 0.0f), flux;
    for (size_t at = 0; at + kFrame < clip.frames(); at += kHop) {
        powerAt(fft, clip, at, work, power);
        float rise = 0;
        for (size_t k = 1; k < power.size(); ++k) {
            const float level = std::log1p(1000.0f * std::sqrt(power[k]));
            rise += std::max(0.0f, level - last[k]);
            last[k] = level;
        }
        flux.push_back(rise);
    }
    if (flux.size() < 300) return 0;
    double mean = 0;
    for (float v : flux) mean += v;
    mean /= (double)flux.size();
    auto strength = [&](double bpm) {
        const double lag = 60.0 / bpm * 100.0; /* in 10 ms hops */
        double sum = 0;
        size_t n = 0;
        for (size_t i = (size_t)lag + 1; i < flux.size(); ++i, ++n) {
            const double at = (double)i - lag;
            const size_t a = (size_t)at;
            const double earlier = flux[a] + (flux[a + 1] - flux[a]) * (at - (double)a);
            sum += (flux[i] - mean) * (earlier - mean);
        }
        return n ? sum / (double)n : 0.0;
    };
    double best = 0, bestScore = 0;
    for (double bpm = 50; bpm <= 200; bpm += 0.5) {
        const double s = strength(bpm);
        if (s > bestScore) { best = bpm; bestScore = s; }
    }
    if (expected > 0)
        for (double near = expected * 0.98; near <= expected * 1.02; near += 0.25)
            if (strength(near) > 0.6 * bestScore) return near;
    return best;
}

namespace {

/* A click happens once. A blaring brass note kinks just as hard, but again in
 * every period, so a pulse of similar size nearby means it is part of the tone. */
template <class Bend>
bool repeats(const Bend &bend, size_t where, size_t frames, double peak) {
    constexpr size_t kNear = 96, kFar = kRate * 30 / 1000; /* 2 ms .. 30 ms */
    for (size_t i = where > kFar ? where - kFar : 2; i < std::min(frames, where + kFar); ++i) {
        const size_t distance = i > where ? i - where : where - i;
        if (distance > kNear && std::fabs(bend(i)) > 0.4 * peak) return true;
    }
    return false;
}

} // namespace

std::vector<double> findClicks(const Clip &clip) {
    std::vector<double> out;
    constexpr size_t kBlock = 480;
    for (int channel = 0; channel < 2; ++channel) {
        auto bend = [&](size_t i) { /* second difference: a click is a kink */
            return clip.data[i * 2 + channel] - 2 * clip.data[(i - 1) * 2 + channel] +
                   clip.data[(i - 2) * 2 + channel];
        };
        for (size_t at = 2; at + kBlock < clip.frames(); at += kBlock) {
            double sum = 0, peak = 0;
            size_t where = at;
            for (size_t i = at; i < at + kBlock; ++i) {
                const double d = std::fabs(bend(i));
                sum += d * d;
                if (d > peak) { peak = d; where = i; }
            }
            if (peak < 0.2) continue;
            /* alone among its neighbours, unlike a drum hit or bright noise */
            const double rest = std::sqrt(std::max(0.0, sum - peak * peak) / (double)(kBlock - 1));
            const double time = (double)where / kRate;
            if (peak <= 14.0 * rest || repeats(bend, where, clip.frames(), peak)) continue;
            if (out.empty() || std::fabs(out.back() - time) > 0.02) out.push_back(time);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::pair<double, double>> findGaps(const Clip &clip) {
    constexpr size_t kBlock = kRate / 20;
    std::vector<bool> quiet;
    for (size_t at = 0; at + kBlock <= clip.frames(); at += kBlock) {
        double sum = 0;
        for (size_t i = at * 2; i < (at + kBlock) * 2; ++i) sum += (double)clip.data[i] * clip.data[i];
        quiet.push_back(std::sqrt(sum / (kBlock * 2)) < 0.0018); /* -55 dBFS */
    }
    size_t first = 0, last = quiet.size();
    while (first < last && quiet[first]) ++first;
    while (last > first && quiet[last - 1]) --last;
    std::vector<std::pair<double, double>> out;
    for (size_t i = first, run = 0; i < last; ++i) {
        run = quiet[i] ? run + 1 : 0;
        if (run == 10) out.push_back({(double)(i - 9) / 20.0, (double)(i + 1) / 20.0});
        else if (run > 10) out.back().second = (double)(i + 1) / 20.0;
    }
    return out;
}

size_t countClipped(const Clip &clip) {
    size_t out = 0, run = 0;
    for (size_t i = 0; i < clip.data.size(); ++i) {
        run = std::fabs(clip.data[i]) > 0.999f ? run + 1 : 0;
        if (run >= 2) ++out;
    }
    return out;
}

} // namespace aul::studio
