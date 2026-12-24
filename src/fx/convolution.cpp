// SPDX-License-Identifier: MPL-2.0
// Uniformly partitioned convolution with a measured or recorded impulse
// response: {"type":"convolution","file":"hall.wav","mix":0.3}
#include "core/fft.h"
#include "factories.h"

#include <algorithm>

namespace aul::fx {
namespace {

/* also the latency: 10.7 ms at 48 kHz, about a short natural pre delay */
constexpr size_t kPartition = 512;
constexpr size_t kBins = kPartition + 1;
constexpr size_t kMaxSeconds = 8;
using Spectrum = std::complex<float>;

class Channel {
public:
    Channel(const Fft &fft, const std::vector<float> &ir) : fft_(fft) {
        parts_ = (ir.size() + kPartition - 1) / kPartition;
        filter_.assign(parts_ * kBins, Spectrum());
        history_.assign(parts_ * kBins, Spectrum());
        work_.assign(kPartition * 2, Spectrum());
        sum_.assign(kBins, Spectrum());
        input_.assign(kPartition * 2, 0.0f);
        output_.assign(kPartition, 0.0f);
        for (size_t p = 0; p < parts_; ++p) {
            std::fill(work_.begin(), work_.end(), Spectrum());
            for (size_t i = 0; i < kPartition && p * kPartition + i < ir.size(); ++i)
                work_[i] = ir[p * kPartition + i];
            fft_.transform(work_.data(), false);
            std::copy(work_.begin(), work_.begin() + kBins, filter_.begin() + p * kBins);
        }
    }

    float tick(float x) {
        input_[kPartition + fill_] = x;
        const float y = output_[fill_];
        if (++fill_ == kPartition) {
            block();
            fill_ = 0;
        }
        return y;
    }

    void reset() {
        std::fill(history_.begin(), history_.end(), Spectrum());
        std::fill(input_.begin(), input_.end(), 0.0f);
        std::fill(output_.begin(), output_.end(), 0.0f);
        fill_ = head_ = 0;
    }

private:
    void block() {
        for (size_t i = 0; i < kPartition * 2; ++i) work_[i] = input_[i];
        fft_.transform(work_.data(), false);
        head_ = (head_ + parts_ - 1) % parts_;
        std::copy(work_.begin(), work_.begin() + kBins, history_.begin() + head_ * kBins);

        std::fill(sum_.begin(), sum_.end(), Spectrum());
        for (size_t p = 0; p < parts_; ++p) {
            const Spectrum *h = &filter_[p * kBins];
            const Spectrum *x = &history_[((head_ + p) % parts_) * kBins];
            for (size_t k = 0; k < kBins; ++k)
                sum_[k] += Spectrum(h[k].real() * x[k].real() - h[k].imag() * x[k].imag(),
                                    h[k].real() * x[k].imag() + h[k].imag() * x[k].real());
        }
        /* real signals: the upper half mirrors the lower one */
        for (size_t k = 0; k < kBins; ++k) work_[k] = sum_[k];
        for (size_t k = 1; k < kPartition; ++k) work_[kPartition * 2 - k] = std::conj(sum_[k]);
        fft_.transform(work_.data(), true);
        for (size_t i = 0; i < kPartition; ++i) output_[i] = work_[kPartition + i].real();
        std::copy(input_.begin() + kPartition, input_.end(), input_.begin());
    }

    const Fft &fft_;
    size_t parts_ = 0, head_ = 0, fill_ = 0;
    std::vector<Spectrum> filter_, history_, work_, sum_;
    std::vector<float> input_, output_;
};

class Convolution : public Effect {
public:
    Convolution(const std::vector<float> &left, const std::vector<float> &right)
        : fft_(kPartition * 2), left_(fft_, left), right_(fft_, right) {
        declare("mix", 0.25f, 0.0f, 1.0f);
        declare("gain", 0.0f, -36.0f, 24.0f);
        update();
    }

    void process(float *stereo, uint32_t frames, const float *) override {
        const float mix = at(0);
        for (uint32_t n = 0; n < frames; ++n) {
            const float l = stereo[n * 2], r = stereo[n * 2 + 1];
            stereo[n * 2] = l * (1.0f - mix) + left_.tick(l) * gain_ * mix;
            stereo[n * 2 + 1] = r * (1.0f - mix) + right_.tick(r) * gain_ * mix;
        }
    }

    void reset() override {
        left_.reset();
        right_.reset();
    }

protected:
    void update() override { gain_ = std::pow(10.0f, at(1) / 20.0f); }

private:
    Fft fft_;
    Channel left_, right_;
    float gain_ = 1.0f;
};

/* unit energy, so swapping the impulse response does not change the level */
void normalise(std::vector<float> &left, std::vector<float> &right) {
    double energy = 0.0;
    for (float v : left) energy += (double)v * v;
    for (float v : right) energy += (double)v * v;
    if (energy <= 0.0) return;
    const float scale = (float)(1.0 / std::sqrt(energy * 0.5));
    for (float &v : left) v *= scale;
    for (float &v : right) v *= scale;
}

} // namespace

std::unique_ptr<Effect> makeConvolution(const auljson::Value &spec, const Context &context,
                                        std::string &error) {
    const std::string file = spec.memberString("file", "");
    std::vector<float> data;
    uint32_t channels = 0;
    if (file.empty() || !context.loadAudio || !context.loadAudio(file, data, channels)) {
        error = "convolution cannot load impulse response \"" + file + "\"";
        return nullptr;
    }
    const size_t frames = std::min(data.size() / channels, kMaxSeconds * context.sampleRate);
    std::vector<float> left(frames), right(frames);
    for (size_t i = 0; i < frames; ++i) {
        left[i] = data[i * channels];
        right[i] = data[i * channels + (channels > 1 ? 1 : 0)];
    }
    normalise(left, right);
    return std::unique_ptr<Effect>(new Convolution(left, right));
}

} // namespace aul::fx
