// SPDX-License-Identifier: MPL-2.0
// The sound picture: spectrogram (log frequency) above the level curve.
#include "measure.h"
#include "png.h"

#include "core/fft.h"

#include <algorithm>

namespace aul::studio {
namespace {

constexpr int kWidth = 1200, kSpectrum = 420, kLevel = 140;
constexpr size_t kWindow = 4096;
constexpr float kLow = 30.0f, kHigh = 18000.0f;

int rowOf(float hz) {
    return (int)((1.0f - std::log(hz / kLow) / std::log(kHigh / kLow)) * (kSpectrum - 1));
}

/* black -> violet -> orange -> pale yellow */
void colour(Image &image, int x, int y, float v) {
    v = clampf(v, 0.0f, 1.0f);
    const float r = clampf(v * 2.2f - 0.2f, 0.0f, 1.0f), g = clampf(v * 2.0f - 0.9f, 0.0f, 1.0f);
    const float b = clampf(v < 0.45f ? v * 1.8f : 1.6f - v * 1.8f, 0.0f, 1.0f);
    image.set(x, y, (uint8_t)(r * 255), (uint8_t)(g * 255), (uint8_t)(b * 255));
}

void spectrogram(Image &image, const Clip &clip) {
    Fft fft(kWindow);
    std::vector<std::complex<float>> work(kWindow);
    for (int x = 0; x < kWidth; ++x) {
        const size_t at = (size_t)((double)x / kWidth * (double)clip.frames());
        for (size_t i = 0; i < kWindow; ++i) {
            const size_t n = at + i;
            const float window = 0.5f - 0.5f * std::cos(2 * kPi * (float)i / kWindow);
            work[i] = n < clip.frames() ? window * 0.5f * (clip.data[n * 2] + clip.data[n * 2 + 1]) : 0.0f;
        }
        fft.transform(work.data(), false);
        for (int y = 0; y < kSpectrum; ++y) {
            const float hz = kLow * std::pow(kHigh / kLow, 1.0f - (float)y / (kSpectrum - 1));
            const float bin = hz * kWindow / kRate;
            const size_t k = (size_t)bin;
            const float f = bin - (float)k;
            const float mag = std::abs(work[k]) * (1 - f) + std::abs(work[k + 1]) * f;
            const float db = 20.0f * std::log10(mag / (kWindow / 4) + 1e-9f);
            colour(image, x, y, (db + 90.0f) / 80.0f);
        }
    }
}

/* peak (dark) and RMS (bright) per column, 0 dB at the top, -60 at the bottom */
void levels(Image &image, const Clip &clip) {
    const int top = kSpectrum + 6, height = kLevel - 6;
    for (int x = 0; x < kWidth; ++x) {
        const size_t from = (size_t)((double)x / kWidth * (double)clip.frames());
        const size_t to = std::max(from + 1, (size_t)((double)(x + 1) / kWidth * (double)clip.frames()));
        float peak = 0;
        double sum = 0;
        for (size_t i = from * 2; i < std::min(to * 2, clip.data.size()); ++i) {
            peak = std::max(peak, std::fabs(clip.data[i]));
            sum += (double)clip.data[i] * clip.data[i];
        }
        const float rms = (float)std::sqrt(sum / (double)((to - from) * 2));
        auto bar = [&](float value, uint8_t shade) {
            const int h = (int)(clampf((gainToDb(value) + 60.0f) / 60.0f, 0.0f, 1.0f) * height);
            for (int y = 0; y < h; ++y) image.set(x, top + height - 1 - y, shade / 2, shade, shade);
        };
        bar(peak, 90);
        bar(rms, 220);
    }
}

} // namespace

bool writeSoundPicture(const std::string &path, const Clip &clip) {
    if (clip.frames() < 2) return false;
    Image image(kWidth, kSpectrum + kLevel);
    spectrogram(image, clip);
    levels(image, clip);
    for (float hz : {100.0f, 1000.0f, 10000.0f}) /* dotted frequency lines */
        for (int x = 0; x < kWidth; x += 6) image.set(x, rowOf(hz), 120, 120, 120);
    const double seconds = (double)clip.frames() / kRate;
    for (double t = 10; t < seconds; t += 10) /* a mark every ten seconds */
        for (int y = 0; y < image.height; y += 4) image.set((int)(t / seconds * kWidth), y, 160, 160, 160);
    return writePng(path, image);
}

} // namespace aul::studio
