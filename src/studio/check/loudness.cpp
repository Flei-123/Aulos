// SPDX-License-Identifier: MPL-2.0
#include "loudness.h"

#include "core/biquad.h"

#include <algorithm>
#include <deque>

namespace aul::studio {
namespace {

constexpr size_t kHop = kRate / 10; /* 100 ms */
constexpr int kTaps = 12;           /* per oversampling phase */
constexpr double kSilence = -69;    /* LUFS */
constexpr int kMostPasses = 7;      /* of the limiter; a mix of one bang never gets there */

/* K weighting of BS.1770 at 48 kHz: head shelf, then a highpass */
void kWeighting(Biquad &shelf, Biquad &highpass) {
    shelf.b0 = 1.53512485958697f; shelf.b1 = -2.69169618940638f; shelf.b2 = 1.19839281085285f;
    shelf.a1 = -1.69065929318241f; shelf.a2 = 0.73248077421585f;
    highpass.b0 = 1.0f; highpass.b1 = -2.0f; highpass.b2 = 1.0f;
    highpass.a1 = -1.99004745483398f; highpass.a2 = 0.99007225036621f;
}

/* mean square of both channels per 100 ms */
std::vector<double> hopPower(const Clip &clip) {
    std::vector<double> out((clip.frames() + kHop - 1) / kHop, 0.0);
    for (int channel = 0; channel < 2; ++channel) {
        Biquad shelf, highpass;
        kWeighting(shelf, highpass);
        for (size_t i = 0; i < clip.frames(); ++i) {
            const float y = highpass.process(shelf.process(clip.data[i * 2 + channel]));
            out[i / kHop] += (double)y * y / (double)kHop;
        }
    }
    return out;
}

double lufs(double power) { return power > 0 ? -0.691 + 10.0 * std::log10(power) : -120.0; }

/* power of each window of `hops` hops, advancing by `step` */
std::vector<double> windows(const std::vector<double> &power, size_t hops, size_t step) {
    std::vector<double> out;
    for (size_t at = 0; at + hops <= power.size(); at += step) {
        double sum = 0;
        for (size_t i = 0; i < hops; ++i) sum += power[at + i];
        out.push_back(sum / (double)hops);
    }
    return out;
}

double gatedMean(const std::vector<double> &blocks, double gateLufs, std::vector<double> *kept = nullptr) {
    double sum = 0;
    size_t count = 0;
    for (double p : blocks) {
        if (lufs(p) < gateLufs) continue;
        sum += p;
        ++count;
        if (kept) kept->push_back(lufs(p));
    }
    return count ? sum / (double)count : 0.0;
}

/* largest value of the signal between sample i and i + 1, four times finer */
float interpolatedPeak(const float *data, size_t frames, size_t i, int channel) {
    static const auto table = [] {
        std::vector<float> t(3 * kTaps);
        for (int phase = 1; phase < 4; ++phase)
            for (int k = 0; k < kTaps; ++k) {
                const float x = (float)(k - kTaps / 2 + 1) - (float)phase / 4.0f;
                const float window = 0.5f + 0.5f * std::cos(kPi * x / (kTaps / 2));
                t[(size_t)((phase - 1) * kTaps + k)] = std::sin(kPi * x) / (kPi * x) * window;
            }
        return t;
    }();
    float peak = std::fabs(data[i * 2 + channel]);
    if (i < kTaps || i + kTaps >= frames) return peak;
    for (int phase = 0; phase < 3; ++phase) {
        float sum = 0;
        for (int k = 0; k < kTaps; ++k)
            sum += data[(i + (size_t)k - kTaps / 2 + 1) * 2 + channel] * table[(size_t)(phase * kTaps + k)];
        peak = std::max(peak, std::fabs(sum));
    }
    return peak;
}

float framePeak(const Clip &clip, size_t i) {
    return std::max(interpolatedPeak(clip.data.data(), clip.frames(), i, 0),
                    interpolatedPeak(clip.data.data(), clip.frames(), i, 1));
}

} // namespace

Loudness measureLoudness(const Clip &clip) {
    Loudness out;
    const std::vector<double> power = hopPower(clip);
    std::vector<double> blocks = windows(power, 4, 1);
    if (blocks.empty()) blocks = windows(power, power.size(), 1);
    const double absolute = gatedMean(blocks, -70.0);
    if (absolute > 0) out.integrated = lufs(gatedMean(blocks, lufs(absolute) - 10.0));

    const std::vector<double> shortBlocks = windows(power, std::min<size_t>(30, power.size()), 10);
    for (double p : shortBlocks) out.shortTerm.push_back(lufs(p));
    std::vector<double> loud;
    const double mean = gatedMean(shortBlocks, -70.0);
    if (mean > 0) gatedMean(shortBlocks, lufs(mean) - 20.0, &loud);
    if (loud.size() > 1) {
        std::sort(loud.begin(), loud.end());
        out.range = loud[(size_t)(0.95 * (double)(loud.size() - 1))] - loud[(size_t)(0.10 * (double)(loud.size() - 1))];
    }
    float truePeak = 0;
    const float samplePeak = clip.peak();
    for (size_t i = 0; i < clip.frames(); ++i) {
        const float near = std::max(std::fabs(clip.data[i * 2]), std::fabs(clip.data[i * 2 + 1]));
        /* interpolation only matters near the maximum */
        if (near > samplePeak * 0.6f) truePeak = std::max(truePeak, framePeak(clip, i));
    }
    out.samplePeakDb = gainToDb(samplePeak);
    out.truePeakDb = gainToDb(std::max(truePeak, samplePeak));
    return out;
}

void limit(Clip &clip, float ceilingDb) {
    const size_t frames = clip.frames(), look = kRate / 200;
    /* a little below the ceiling: smoothing and dither must not reach it */
    const float ceiling = dbToGain(ceilingDb - 0.1f);
    std::vector<float> need(frames, 1.0f);
    for (size_t i = 0; i < frames; ++i) {
        const float near = std::max(std::fabs(clip.data[i * 2]), std::fabs(clip.data[i * 2 + 1]));
        const float peak = near > ceiling * 0.5f ? framePeak(clip, i) : near;
        if (peak > ceiling) need[i] = ceiling / peak;
    }
    /* minimum over the coming `look` samples, released slowly, then averaged
     * over the past `look`: the gain is fully down exactly at the peak */
    std::deque<size_t> window;
    std::vector<float> held(frames);
    const float release = 1.0f - std::exp(-1.0f / (0.080f * kRate));
    float state = 1.0f;
    size_t next = 0;
    for (size_t i = 0; i < frames; ++i) {
        for (; next < frames && next <= i + look; ++next) {
            while (!window.empty() && need[window.back()] >= need[next]) window.pop_back();
            window.push_back(next);
        }
        while (window.front() < i) window.pop_front();
        state = std::min(need[window.front()], state + release * (1.0f - state));
        held[i] = state;
    }
    double sum = 0;
    for (size_t i = 0; i < frames; ++i) {
        sum += held[i];
        if (i > look) sum -= held[i - look - 1];
        const float gain = (float)(sum / (double)std::min(i + 1, look + 1));
        clip.data[i * 2] *= gain;
        clip.data[i * 2 + 1] *= gain;
    }
}

float bringTo(Clip &mix, float lufs, float ceilingDb, float mostDb, Loudness &result) {
    result = measureLoudness(mix);
    if (result.integrated <= kSilence) mostDb = 0;
    const Clip before = mix;
    float gain = std::min(lufs - (float)result.integrated, mostDb);
    for (int pass = 0;; ++pass) {
        mix = before;
        mix.scale(dbToGain(gain));
        limit(mix, ceilingDb);
        result = measureLoudness(mix);
        /* the limiter has taken some of it away again */
        const float missing = std::min(lufs - (float)result.integrated, mostDb - gain);
        if (std::fabs(missing) < 0.3f || pass == kMostPasses) return gain;
        gain += missing;
    }
}

} // namespace aul::studio
