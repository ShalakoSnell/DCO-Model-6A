// SPDX-License-Identifier: GPL-3.0-or-later
// 2:1 decimator: windowed-sinc halfband FIR (47 taps, Blackman), used after 2x oversampled voices.
// Halfband: every other tap is zero and the taps are symmetric, so each output costs
// 12 multiplies instead of 47.
#pragma once
#include <cmath>

namespace dco {

class Decimator2 {
public:
    static constexpr int kTaps = 47;            // odd, centre tap at 23
    static constexpr int kCentre = (kTaps - 1) / 2;
    static constexpr int kPairs = (kCentre + 1) / 2; // non-zero symmetric pairs (odd distances 1,3,..,23)

    Decimator2() {
        double h[kTaps];
        double sum = 0.0;
        for (int k = 0; k < kTaps; ++k) {
            const double x = k - kCentre;
            const double sinc = (x == 0.0) ? 1.0 : std::sin(M_PI * x / 2.0) / (M_PI * x / 2.0);
            const double w = 0.42 - 0.5 * std::cos(2.0 * M_PI * k / (kTaps - 1))
                           + 0.08 * std::cos(4.0 * M_PI * k / (kTaps - 1));
            h[k] = sinc * w;
            sum += h[k];
        }
        centre_ = static_cast<float>(h[kCentre] / sum);
        for (int p = 0; p < kPairs; ++p) pair_[p] = static_cast<float>(h[kCentre + 1 + 2 * p] / sum);
        for (float& v : hist_) v = 0.0f;
    }

    // in: 2*n samples at the high rate, out: n samples at the base rate.
    void process(const float* in, float* out, int n) {
        for (int i = 0; i < n; ++i) {
            push(in[2 * i]);
            push(in[2 * i + 1]);
            // x[0..kTaps) = the last kTaps samples, oldest first (contiguous thanks to mirroring).
            const float* x = &hist_[pos_];
            float acc = centre_ * x[kCentre];
            for (int p = 0; p < kPairs; ++p) {
                const int d = 1 + 2 * p;
                acc += pair_[p] * (x[kCentre - d] + x[kCentre + d]);
            }
            out[i] = acc;
        }
    }

private:
    void push(float v) {
        hist_[pos_] = v;
        hist_[pos_ + kTaps] = v;
        if (++pos_ >= kTaps) pos_ = 0;
    }
    float centre_ = 0.5f;
    float pair_[kPairs];
    float hist_[2 * kTaps];
    int pos_ = 0;
};

} // namespace dco
