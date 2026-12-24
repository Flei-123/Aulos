// SPDX-License-Identifier: MPL-2.0
// Radix-2 FFT for convolution and analysis. Tables are built up front so that
// transform() is safe on the audio thread.
#ifndef AUL_CORE_FFT_H
#define AUL_CORE_FFT_H

#include "math.h"

#include <complex>
#include <utility>
#include <vector>

namespace aul {

class Fft {
public:
    explicit Fft(size_t size) : size_(size), reverse_(size), twiddle_(size / 2) {
        size_t bits = 0;
        while (((size_t)1 << bits) < size) ++bits;
        for (size_t i = 0; i < size; ++i) {
            size_t r = 0;
            for (size_t b = 0; b < bits; ++b) r |= ((i >> b) & 1u) << (bits - 1 - b);
            reverse_[i] = r;
        }
        for (size_t i = 0; i < size / 2; ++i) {
            const float a = -2.0f * kPi * (float)i / (float)size;
            twiddle_[i] = std::complex<float>(std::cos(a), std::sin(a));
        }
    }

    size_t size() const { return size_; }

    /* in place; the inverse includes the 1/N scale */
    void transform(std::complex<float> *x, bool inverse) const {
        for (size_t i = 0; i < size_; ++i)
            if (i < reverse_[i]) std::swap(x[i], x[reverse_[i]]);
        for (size_t len = 2; len <= size_; len <<= 1) {
            const size_t step = size_ / len;
            for (size_t i = 0; i < size_; i += len) {
                for (size_t j = 0; j < len / 2; ++j) {
                    std::complex<float> w = twiddle_[j * step];
                    if (inverse) w = std::conj(w);
                    const std::complex<float> u = x[i + j], v = x[i + j + len / 2];
                    /* spelled out: std::complex multiply carries NaN checks */
                    const std::complex<float> t(v.real() * w.real() - v.imag() * w.imag(),
                                                v.real() * w.imag() + v.imag() * w.real());
                    x[i + j] = u + t;
                    x[i + j + len / 2] = u - t;
                }
            }
        }
        if (inverse)
            for (size_t i = 0; i < size_; ++i) x[i] /= (float)size_;
    }

private:
    size_t size_;
    std::vector<size_t> reverse_;
    std::vector<std::complex<float>> twiddle_;
};

} // namespace aul

#endif
