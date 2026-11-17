// SPDX-License-Identifier: GPL-3.0-or-later
// Small DSP helpers shared by the engine.
#pragma once
#include <cmath>
#include <cstdint>

#if defined(__SSE__) || defined(__x86_64__)
#include <xmmintrin.h>
#endif

namespace dco {

constexpr float kPi = 3.14159265358979f;

// Band-limited step correction (PolyBLEP). t = phase 0..1, dt = phase increment.
inline float polyblep(float t, float dt) {
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

// Cheap, smooth saturator (rational tanh approximation, exact clip beyond +-3).
inline float softClip(float x) {
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    const float x2 = x * x;
    const float y = x * (27.0f + x2) / (27.0f + 9.0f * x2);
    return y > 1.0f ? 1.0f : (y < -1.0f ? -1.0f : y);
}

// Fast xorshift noise, deterministic per seed.
struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed = 0x9E3779B9u) : s(seed ? seed : 1u) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float bipolar() { return static_cast<float>(next() >> 8) * (2.0f / 16777216.0f) - 1.0f; }
    float unipolar() { return static_cast<float>(next() >> 8) * (1.0f / 16777216.0f); }
};

// One-pole smoothing coefficient for a time constant in seconds.
inline float onePoleCoef(float tauSeconds, float sampleRate) {
    if (tauSeconds <= 0.0f) return 1.0f;
    return 1.0f - std::exp(-1.0f / (tauSeconds * sampleRate));
}

// Topology-preserving one-pole filter (lowpass and highpass outputs).
struct OnePole {
    float s = 0.0f, G = 0.0f;
    void setCutoff(float fc, float fs) {
        const float g = std::tan(kPi * fc / fs);
        G = g / (1.0f + g);
    }
    float lp(float x) { const float v = (x - s) * G; const float y = v + s; s = y + v; return y; }
    float hp(float x) { return x - lp(x); }
};

// Piecewise-linear interpolation in the log domain: knob positions xs (ascending) -> positive values ys.
// Used for the curves measured on the reference hardware.
template <int N>
inline float logInterp(float knob, const float (&xs)[N], const float (&ys)[N]) {
    if (knob <= xs[0]) return ys[0];
    for (int i = 1; i < N; ++i) {
        if (knob <= xs[i]) {
            const float t = (knob - xs[i - 1]) / (xs[i] - xs[i - 1]);
            return std::exp(std::log(ys[i - 1]) + t * (std::log(ys[i]) - std::log(ys[i - 1])));
        }
    }
    return ys[N - 1];
}

// Plain piecewise-linear interpolation.
template <int N>
inline float linInterp(float knob, const float (&xs)[N], const float (&ys)[N]) {
    if (knob <= xs[0]) return ys[0];
    for (int i = 1; i < N; ++i)
        if (knob <= xs[i]) return ys[i - 1] + (knob - xs[i - 1]) / (xs[i] - xs[i - 1]) * (ys[i] - ys[i - 1]);
    return ys[N - 1];
}

// Turn denormals into zeros for the calling thread, so quiet tails don't spike the CPU.
inline void disableDenormals() {
#if defined(__SSE__) || defined(__x86_64__)
    _mm_setcsr(_mm_getcsr() | 0x8040);
#elif defined(__aarch64__)
    uint64_t fpcr;
    asm volatile("mrs %0, fpcr" : "=r"(fpcr));
    fpcr |= (1ull << 24);
    asm volatile("msr fpcr, %0" ::"r"(fpcr));
#elif defined(__arm__) && defined(__ARM_FP)
    uint32_t fpscr;
    asm volatile("vmrs %0, fpscr" : "=r"(fpscr));
    fpscr |= (1u << 24);
    asm volatile("vmsr fpscr, %0" ::"r"(fpscr));
#endif
}

} // namespace dco
