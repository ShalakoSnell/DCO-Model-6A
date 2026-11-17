// SPDX-License-Identifier: GPL-3.0-or-later
// Stereo BBD-style chorus.
// Measured model (reference hardware, 2026-11-16):
//   - triangle LFO, left and right delays move in exact opposition
//   - mode I 0.535 Hz, mode II 0.877 Hz, same depth: ±1.93 ms
//   - left delay 1.85–5.76 ms, right 1.37–5.19 ms (includes the BBD filters' own delay)
//   - dry and wet gains relative to chorus off (wet ≈ 1.5× dry); wet rolls off above ~12 kHz
//   - hiss about 47 dB below a saw note (above 200 Hz), the same in I and II
// Basic model: the original textbook values (0.513 / 0.863 Hz, ±1.85 ms around 3.5 ms, equal dry/wet).
// Mode 3 (I+II) is an extra fast, shallow mode the reference hardware lacks.
#pragma once
#include "Dsp.h"
#include <vector>

namespace dco {

struct ChorusModel {
    float rateI, rateII;
    float centerL, centerR, depth;   // ms
    float dry, wet;
    float hissPerAnalog;             // hiss level per unit of the Analog control
    bool filteredHiss;
    float bbdFilterHz;

    static ChorusModel measured() { return {0.535f, 0.877f, 3.80f, 3.28f, 1.93f, 1.13f, 1.69f, 0.0015f, true, 13000.0f}; }
    static ChorusModel basic()    { return {0.513f, 0.863f, 3.50f, 3.50f, 1.85f, 0.70f, 0.70f, 0.0006f, false, 9000.0f}; }
};

class Chorus {
public:
    void init(float fs, const ChorusModel& m = ChorusModel::measured()) {
        fs_ = fs;
        // Power-of-two length (>= 20 ms) so wrapping is a mask, not a division.
        size_t len = 1;
        while (len < static_cast<size_t>(fs * 0.02f) + 8) len <<= 1;
        buf_.assign(len, 0.0f);
        mask_ = len - 1;
        w_ = 0;
        setModel(m);
    }

    void setModel(const ChorusModel& m) {
        model_ = m;
        pre1_.setCutoff(m.bbdFilterHz, fs_); pre2_.setCutoff(m.bbdFilterHz, fs_);
        postL_.setCutoff(m.bbdFilterHz, fs_); postR_.setCutoff(m.bbdFilterHz, fs_);
        hissLp_.setCutoff(9000.0f, fs_);
    }

    // mode: 0 off, 1 = I, 2 = II, 3 = I+II
    void process(const float* in, float* L, float* R, int n, int mode, float analog, Rng& rng) {
        if (mode == 0) {
            for (int i = 0; i < n; ++i) { L[i] = R[i] = in[i]; write(in[i]); }
            return;
        }
        const ChorusModel& m = model_;
        float rate = m.rateI, depthMs = m.depth, cL = m.centerL, cR = m.centerR;
        if (mode == 2) rate = m.rateII;
        if (mode == 3) { rate = 9.75f; depthMs = 0.25f; cL = cR = 3.3f; }
        const float inc = rate / fs_;
        const float centerL = cL * 0.001f * fs_;
        const float centerR = cR * 0.001f * fs_;
        const float depth = depthMs * 0.001f * fs_;
        // Hiss calibrated at 48 kHz; white noise at a higher rate needs scaling to sound the same.
        const float hiss = m.hissPerAnalog * analog * std::sqrt(fs_ / 48000.0f);

        for (int i = 0; i < n; ++i) {
            const float tri = 4.0f * std::fabs(lfo_ - 0.5f) - 1.0f;
            lfo_ += inc; if (lfo_ >= 1.0f) lfo_ -= 1.0f;

            // BBD input anti-alias filter, plus the BBD's own hiss, then into the line.
            const float h = m.filteredHiss ? hissLp_.lp(rng.bipolar()) : rng.bipolar();
            const float x = pre2_.lp(pre1_.lp(in[i])) + hiss * h;
            write(x);

            const float wl = postL_.lp(read(centerL + depth * tri));
            const float wr = postR_.lp(read(centerR - depth * tri));
            L[i] = m.dry * in[i] + m.wet * wl;
            R[i] = m.dry * in[i] + m.wet * wr;
        }
    }

private:
    void write(float x) {
        buf_[w_] = x;
        w_ = (w_ + 1) & mask_;
    }
    // Cubic Hermite read 'delay' samples behind the most recent write.
    float read(float delay) const {
        const float pos = static_cast<float>(w_) - 1.0f - delay + static_cast<float>(buf_.size());
        const size_t ip = static_cast<size_t>(pos);
        const float f = pos - static_cast<float>(ip);
        const size_t i1 = ip & mask_;
        const float y0 = buf_[(i1 - 1) & mask_], y1 = buf_[i1], y2 = buf_[(i1 + 1) & mask_], y3 = buf_[(i1 + 2) & mask_];
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }

    float fs_ = 48000.0f;
    ChorusModel model_ = ChorusModel::measured();
    std::vector<float> buf_;
    size_t w_ = 0;
    size_t mask_ = 0;
    float lfo_ = 0.0f;
    OnePole pre1_, pre2_, postL_, postR_, hissLp_;
};

} // namespace dco
