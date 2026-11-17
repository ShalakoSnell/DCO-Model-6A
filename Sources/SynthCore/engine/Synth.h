// SPDX-License-Identifier: GPL-3.0-or-later
// Polyphonic analog-modelled synth engine. Not thread-safe: call everything from the audio thread.
#pragma once
#include "Chorus.h"
#include "Decimator.h"
#include "Params.h"
#include "Voice.h"
#include <array>
#include <vector>

namespace dco {

// Sound quality / model:
//   Basic - the original model (before measurement), no oversampling. Cheapest.
//   Eco   - the measured model, 2x oversampled voices.
//   Real  - the measured model, 4x oversampled voices: the least aliasing. Default.
enum class Quality : int { Basic = 0, Eco = 1, Real = 2 };

class Synth {
public:
    static constexpr int kMaxVoices = 16;
    static constexpr int kBlock = 32; // control-rate block (0.67 ms at 48 kHz)

    explicit Synth(float sampleRate, int numVoices = 6, Quality quality = Quality::Real);

    // Performance
    void noteOn(int note, int velocity);
    void noteOff(int note);
    void sustainPedal(bool down);
    void pitchBend(int value14);   // -8192..8191
    void modWheel(float amount);   // 0..1
    void aftertouch(float amount); // 0..1 (channel pressure)
    void allNotesOff(bool immediate);

    // Parameters: continuous params take 0..1, discrete params take an index.
    void setParam(P p, float value);
    float param(P p) const { return target_[static_cast<int>(p)]; }
    void setParamFromCc(P p, int value7);

    // Render n stereo frames (overwrites L and R).
    void render(float* L, float* R, int n);

    int activeVoices() const;
    int numVoices() const { return numVoices_; }
    float sampleRate() const { return fs_; }
    int oversample() const { return os_; }
    Quality quality() const { return quality_; }
    // Switch quality while running. Silences sounding notes.
    void setQuality(Quality q);

private:
    void prepareBlock(int n);
    void prepareMeasured(BlockCtx& c);
    void prepareBasic(BlockCtx& c);
    int discrete(P p) const { return static_cast<int>(target_[static_cast<int>(p)] + 0.5f); }
    float smooth(P p) const { return cur_[static_cast<int>(p)]; }

    float fs_;
    int numVoices_;
    Quality quality_;
    int os_;
    float fsInt_; // internal (oversampled) rate
    std::array<Voice, kMaxVoices> voices_;
    int nextVoice_ = 0;
    uint64_t noteCounter_ = 0;

    std::array<float, kNumParams> target_{};
    std::array<float, kNumParams> cur_{};
    float smoothCoef_ = 0.0f;

    bool sustain_ = false;
    float bendSemis_ = 0.0f;
    float mod_ = 0.0f;
    float lfoPhase_ = 0.0f;
    float lfoHz_ = 1.0f;
    float rateNoiseScale_ = 1.0f;

    BlockCtx ctx_;
    Chorus chorus_;
    OnePole dcBlock_, hpf_, bassLp_, outLpL_, outLpR_;
    // Real quality runs the HPF and chorus at 2x too (cleaner chorus delay interpolation near the top).
    Chorus chorus2x_;
    OnePole dcBlock2x_, hpf2x_, bassLp2x_;
    Decimator2 decimL_, decimR_;
    float l2x_[kBlock * 2], r2x_[kBlock * 2];
    static constexpr float kNoiseGain = 1.41f; // calibrated against the noise recordings
    static constexpr float kNoiseFloor = 4.6e-5f;
    static constexpr float kBasicGain = 0.69f; // level match for the Basic model (calibrated)
    int hpfMode_ = -1;
    Rng rng_{12345u};
    float mono_[kBlock];
    float mono2_[kBlock * 2];    // 2x rate
    float mono4_[kBlock * 4];    // 4x rate
    Decimator2 decim2to1_, decim4to2_;
    std::vector<float> gTable_;

    // Remembers the last input/output of an expensive curve, so it's only recomputed while a slider moves.
    struct Memo {
        float in = -1.0f, out = 0.0f;
        template <class F> float get(float x, F f) { if (x != in) { in = x; out = f(x); } return out; }
    };
    Memo memo_[8];
    float lfo2Phase_ = 0.0f, lfo2Held_ = 0.0f, lfo2Next_ = 0.0f;
    float aftertouch_ = 0.0f;
    Rng lfo2Rng_{0x2545F491u};
    void prepareExtras(BlockCtx& c);
    void buildFilterTable();
    void applyQuality();
};

} // namespace dco
