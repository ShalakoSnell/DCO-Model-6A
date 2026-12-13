// SPDX-License-Identifier: GPL-3.0-or-later
// One voice: DCO (saw, pulse, sub, noise) -> 24 dB ladder VCF -> VCA, one ADSR.
// DCO Model 6A extras (all optional): ENV 2, LFO 2, osc 2, and an 8-slot mod matrix.
// With every extra off, the per-sample maths is exactly the measured core.
#pragma once
#include "Dsp.h"
#include "Params.h"
#include <algorithm>
#include <cmath>

namespace dco {

// Values shared by all voices for one processing block (computed by Synth).
struct BlockCtx {
    float fs = 48000.0f;
    float blockSeconds = 0.0f;

    float lfo = 0.0f;           // global LFO, -1..1
    float lfoDelaySec = 0.0f;   // hold time after note on before the LFO fades in
    float lfoRampSec = 1.0f;    // fade-in length once the hold is over
    float pitchOffset = 0.0f;   // semitones: octave range + pitch bend
    float lfoPitchDepth = 0.0f; // semitones at full LFO

    float pw = 0.0f;            // PWM depth 0..1
    bool pwmFromLfo = true;
    float sawLvl = 1.0f, pulseLvl = 0.0f, subLvl = 0.0f, noiseLvl = 0.0f;

    float cutoffOct = 10.0f;    // log2 of the cutoff in Hz
    float resK = 0.0f;          // ladder feedback 0..~4
    float resComp = 1.0f;       // passband gain compensation
    float envOct = 0.0f;        // signed, octaves at full envelope
    float lfoOct = 0.0f;        // octaves at full LFO
    float kybd = 0.5f;          // keyboard tracking 0..1

    bool vcaGate = false;
    float vcaGain = 1.0f;

    // Envelope (measured on the reference hardware): linear attack over attackSec,
    // exponential decay/release with time constants decayTau/releaseTau.
    float attackSec = 0.01f, decayTau = 0.3f, sustain = 0.6f, releaseTau = 0.3f;
    float analog = 0.4f;

    // Model switches (Basic = the original, unmeasured model; otherwise the measured model).
    bool basic = false;
    float pwScale = 0.6f;         // pulse width = 0.5 - pwScale * PWM
    float cutoffTolScale = 0.1f;  // per-voice cutoff spread (octaves at Analog 1), Basic only
    float cutoffDrift = 0.05f;    // slow random cutoff drift (octaves at Analog 1)
    float drive = 0.35f;          // filter input drive
    float kMax = 4.07f;           // resonance cap (self-oscillation level)
    float resSlope = 0.06f;       // resonance boost per octave below ~1.9 kHz
    float thermal = 1e-3f;        // filter thermal noise

    // Filter coefficient table: G = g/(1+g), g = tan(pi*fc/fs), indexed by log2(fc).
    // Replaces exp2 + tan per sample with one table lookup (built by Synth for the current rate).
    const float* gTable = nullptr;
    float gMinOct = 3.32f;   // log2(10 Hz)
    float gMaxOct = 15.0f;   // log2 of the highest usable cutoff
    float gStepsPerOct = 64.0f;

    // ---- Extras ----
    float attack2Sec = 0.01f, decay2Tau = 0.3f, sustain2 = 0.5f, release2Tau = 0.3f;
    int vcfEnvSrc = 0, vcaEnvSrc = 0;   // 0 = ENV 1, 1 = ENV 2
    bool env2Used = false;
    int lfo2Mode = 0;                   // 0 global, 1 per voice, 2 per voice + key sync
    int lfo2Shape = 0;
    float lfo2Hz = 1.0f;
    float lfo2Global = 0.0f;            // global LFO 2 value (mode 0)
    float lfo2FadeSec = 0.0f;
    int osc2Wave = 0;                   // 0 off
    float osc2Semis = 0.0f;             // octave + semitone + fine, in semitones
    float osc2Level = 0.7f;
    float osc2Pw = 0.5f;
    bool osc2Sync = false;
    float modWheel = 0.0f, aftertouch = 0.0f;
    struct Slot { int src = 0; int dst = 0; float amt = 0.0f; };
    Slot slots[kModSlots];
    bool hasMods = false;
};

// LFO 2 shapes. phase 0..1; held/next are the random values for S&H and smooth random.
inline float lfoShape(int shape, float phase, float held, float next) {
    switch (shape) {
        case ShapeSine: return std::sin(6.28318530718f * phase);
        case ShapeSawUp: return 2.0f * phase - 1.0f;
        case ShapeSawDown: return 1.0f - 2.0f * phase;
        case ShapeSquare: return phase < 0.5f ? 1.0f : -1.0f;
        case ShapeSampleHold: return held;
        case ShapeSmoothRandom: { const float s = 0.5f - 0.5f * std::cos(3.14159265f * phase); return held + (next - held) * s; }
        default: return 4.0f * std::fabs(phase - 0.5f) - 1.0f;  // triangle
    }
}

class Voice {
public:
    void init(float fs, uint32_t seed) {
        fs_ = fs;
        rng_ = Rng(seed);
        thermalRng_ = Rng(seed ^ 0x5bd1e995u);
        driftRng_ = Rng(seed ^ 0x27d4eb2fu);
        modRng_ = Rng(seed ^ 0x165667b1u);
        // Fixed per-voice "component tolerance", scaled later by the Analog amount.
        pitchTol_ = driftRng_.bipolar();
        cutoffTol_ = driftRng_.bipolar();
        envTol_ = driftRng_.bipolar();
        phase_ = driftRng_.unipolar();
        gateCoef_ = onePoleCoef(0.002f, fs);
        noiseLp_.setCutoff(5500.0f, fs);  // the reference hardware's noise source is pink-ish above ~5 kHz
    }

    // Change the voice's internal sample rate (used when switching quality). Silences the voice.
    void setSampleRate(float fs) {
        fs_ = fs;
        cA_ = -1; // force coefficient refresh
        gateCoef_ = onePoleCoef(0.002f, fs);
        noiseLp_.setCutoff(5500.0f, fs);
        kill();
        for (float& s : s_) s = 0.0f;
    }

    void noteOn(int note, uint64_t order, int velocity = 100) {
        note_ = note;
        velocity_ = (static_cast<float>(velocity) - 64.0f) / 63.0f;   // -1..1, 64 = 0
        noteRandom_ = modRng_.bipolar();
        stage2_ = Stage::Attack;
        lfo2Time_ = 0.0f;
        if (lfo2KeySync_) { lfo2Phase_ = 0.0f; lfo2Held_ = modRng_.bipolar(); lfo2Next_ = modRng_.bipolar(); }
        gate_ = true;
        sustained_ = false;
        stage_ = Stage::Attack; // restart from the current level, like the hardware
        lfoFade_ = 0.0f;
        noteTime_ = 0.0f;
        order_ = order;
        active_ = true;
        jumpStart_ = true;
    }

    void release() {
        gate_ = false; sustained_ = false;
        if (stage_ != Stage::Idle) stage_ = Stage::Release;
        if (stage2_ != Stage::Idle) stage2_ = Stage::Release;
    }
    void setSustained() { sustained_ = true; }

    /// Measured filter-chip trims for this voice (see VoiceTrims.h); zero = an ideal voice.
    void setTrims(float octOffset, float slope, float kScale, float selfOscDb) {
        trimOct_ = octOffset; trimSlope_ = slope; trimK_ = kScale; trimLevelDb_ = selfOscDb;
    }
    static constexpr float kTrimRefOct = 10.9f;   // octave the cutoff trims are referenced to (~1.9 kHz)

    bool active() const { return active_; }
    bool gate() const { return gate_; }
    bool sustained() const { return sustained_; }
    int note() const { return note_; }
    uint64_t order() const { return order_; }
    float level() const { return std::max(std::max(env_, gateAmp_), env2_); }

    void kill() {
        active_ = false; gate_ = false; sustained_ = false;
        stage_ = stage2_ = Stage::Idle; env_ = env2_ = 0; gateAmp_ = 0;
    }

    // Adds this voice's output to out[0..n).
    void render(const BlockCtx& c, float* out, int n) {
        updateDrift(c);

        // LFO delay (measured): no vibrato for a hold time, then a ~1 s linear fade-in.
        noteTime_ += c.blockSeconds;
        if (c.lfoDelaySec <= 0.001f && c.lfoRampSec <= 0.001f) lfoFade_ = 1.0f;
        else lfoFade_ = std::min(1.0f, std::max(0.0f, (noteTime_ - c.lfoDelaySec) / std::max(c.lfoRampSec, 1e-4f)));
        const float lfoV = c.lfo * lfoFade_;

        // ---- Extras, per block: LFO 2 and the mod matrix ----
        float lfo2V = 0.0f;
        lfo2KeySync_ = c.lfo2Mode == 2;
        if (c.lfo2Mode == 0) {
            lfo2V = c.lfo2Global;
        } else {
            lfo2V = lfoShape(c.lfo2Shape, lfo2Phase_, lfo2Held_, lfo2Next_);
        }
        lfo2Time_ += c.blockSeconds;
        if (c.lfo2FadeSec > 0.001f) lfo2V *= std::min(1.0f, lfo2Time_ / c.lfo2FadeSec);

        // Matrix: static (per block) contributions, and per-sample envelope terms for cutoff and amp.
        float mPitch = 0.0f, mOsc2Pitch = 0.0f, mPw = 0.0f, mRes = 0.0f, mOsc2Lvl = 0.0f, mLfo2Rate = 0.0f;
        float cutS = 0.0f, cutE1 = 0.0f, cutE2 = 0.0f;   // cutoff octaves = cutS + cutE1*env1 + cutE2*env2
        float ampS = 0.0f, ampE1 = 0.0f, ampE2 = 0.0f;   // amp gain = 1 + ampS + ampE1*env1 + ampE2*env2
        const bool mods = c.hasMods;
        if (mods) {
            for (const auto& s : c.slots) {
                if (s.src == SrcNone || s.amt == 0.0f) continue;
                const bool e1 = s.src == SrcEnv1, e2 = s.src == SrcEnv2;
                float v = 0.0f;
                switch (s.src) {
                    case SrcLfo1: v = c.lfo; break;
                    case SrcLfo2: v = lfo2V; break;
                    case SrcEnv1: v = env_; break;
                    case SrcEnv2: v = env2_; break;
                    case SrcVelocity: v = velocity_; break;
                    case SrcModWheel: v = c.modWheel; break;
                    case SrcAftertouch: v = c.aftertouch; break;
                    case SrcKey: v = static_cast<float>(note_ - 60) / 60.0f; break;
                    case SrcRandom: v = noteRandom_; break;
                    default: break;
                }
                switch (s.dst) {
                    case DstPitch: mPitch += 24.0f * s.amt * v; break;
                    case DstOsc2Pitch: mOsc2Pitch += 24.0f * s.amt * v; break;
                    case DstPwm: mPw += 0.5f * s.amt * v; break;
                    case DstCutoff:
                        if (e1) cutE1 += 10.0f * s.amt; else if (e2) cutE2 += 10.0f * s.amt; else cutS += 10.0f * s.amt * v;
                        break;
                    case DstRes: mRes += 4.0f * s.amt * v; break;
                    case DstAmp:
                        if (e1) ampE1 += s.amt; else if (e2) ampE2 += s.amt; else ampS += s.amt * v;
                        break;
                    case DstOsc2Level: mOsc2Lvl += s.amt * v; break;
                    case DstLfo2Rate: mLfo2Rate += 4.0f * s.amt * v; break;
                    default: break;
                }
            }
        }
        // Advance the per-voice LFO 2 for the next block.
        if (c.lfo2Mode != 0) {
            lfo2Phase_ += c.lfo2Hz * std::exp2(mLfo2Rate) * c.blockSeconds;
            if (lfo2Phase_ >= 1.0f) {
                lfo2Phase_ -= std::floor(lfo2Phase_);
                lfo2Held_ = lfo2Next_;
                lfo2Next_ = modRng_.bipolar();
            }
        }

        // Pitch is updated once per block (LFO and bend are slow).
        const float semis = static_cast<float>(note_ - 69) + c.pitchOffset + lfoV * c.lfoPitchDepth
                          + c.analog * (pitchTol_ * 1.5f + drift_ * 4.0f) * 0.01f + mPitch;
        float freq = 440.0f * std::exp2(semis / 12.0f);
        freq = std::min(freq, 0.45f * fs_);
        const float dt = freq / fs_;

        // Pulse width (measured): 50% at PWM 0, 20% at 5, gone (0%) from about 8.3 up.
        const float pwmMod = c.pwmFromLfo ? (c.lfo * 0.5f + 0.5f) : 1.0f;
        const float pw = std::max(0.0f, std::min(1.0f, 0.5f - c.pwScale * c.pw * pwmMod + mPw));

        // Osc 2 (extra): its own pitch, optional hard sync to osc 1.
        const int osc2Wave = c.osc2Wave;
        float dt2 = 0.0f, pw2 = 0.5f, osc2Lvl = 0.0f;
        if (osc2Wave != Osc2Off) {
            const float f2 = std::min(440.0f * std::exp2((semis + c.osc2Semis + mOsc2Pitch) / 12.0f), 0.45f * fs_);
            dt2 = f2 / fs_;
            pw2 = std::min(0.98f, std::max(0.02f, 0.02f + 0.96f * c.osc2Pw + mPw));
            osc2Lvl = std::min(1.5f, std::max(0.0f, c.osc2Level + mOsc2Lvl));
        }
        const bool sync = c.osc2Sync && osc2Wave != Osc2Off;

        // Envelope coefficients with a little per-voice tolerance.
        const float tol = 1.0f + 0.08f * c.analog * envTol_;
        // Coefficients only change while a slider moves, so cache them (saves three exp() per block).
        if (c.attackSec != cA_ || c.decayTau != cD_ || c.releaseTau != cR_ || tol != cTol_ || c.basic != cBasic_) {
            cA_ = c.attackSec; cD_ = c.decayTau; cR_ = c.releaseTau; cTol_ = tol; cBasic_ = c.basic;
            // Measured: linear attack. Basic: RC-style curve aiming at 1.3, cut off at 1.0.
            aInc_ = c.basic ? onePoleCoef(c.attackSec * tol / 1.466f, fs_)
                            : 1.0f / (std::max(c.attackSec * tol, 1e-4f) * fs_);
            dC_ = onePoleCoef(c.decayTau * tol, fs_);
            rC_ = onePoleCoef(c.releaseTau * tol, fs_);
        }
        const float aInc = aInc_, dC = dC_, rC = rC_;
        // ENV 2 (extra): same curve shapes as ENV 1, its own times.
        const bool env2On = c.env2Used;
        if (env2On && (c.attack2Sec != cA2_ || c.decay2Tau != cD2_ || c.release2Tau != cR2_ || tol != cTol2_ || c.basic != cBasic2_)) {
            cA2_ = c.attack2Sec; cD2_ = c.decay2Tau; cR2_ = c.release2Tau; cTol2_ = tol; cBasic2_ = c.basic;
            aInc2_ = c.basic ? onePoleCoef(c.attack2Sec * tol / 1.466f, fs_)
                             : 1.0f / (std::max(c.attack2Sec * tol, 1e-4f) * fs_);
            dC2_ = onePoleCoef(c.decay2Tau * tol, fs_);
            rC2_ = onePoleCoef(c.release2Tau * tol, fs_);
        }
        const float sus2 = c.sustain2;
        const bool vcfFromEnv2 = c.vcfEnvSrc == 1, vcaFromEnv2 = c.vcaEnvSrc == 1;
        const bool basic = c.basic;
        const float sus = c.sustain;

        // Per-voice spread. Basic: random tolerances. Measured models: this voice's filter chip as
        // measured on the reference unit (cutoff offset + slope, resonance), at full size when
        // Analog is at its default 0.4.
        const float spread = c.basic ? 0.0f : c.analog / 0.4f;
        const float tolOct = c.basic ? cutoffTol_ * c.cutoffTolScale : 0.0f;
        const float baseOct = c.cutoffOct + c.lfoOct * lfoV
                            + c.kybd * static_cast<float>(note_ - 60) / 12.0f
                            + c.analog * (tolOct + drift_ * c.cutoffDrift) + spread * trimOct_;
        const float slope = spread * trimSlope_;
        const float kRaw = mods ? std::max(0.0f, c.resK + mRes) : c.resK;
        // Resonance trim (measured at RES 8), faded out towards the top so every voice still
        // self-oscillates at RES 10; its level there is set by trimLevelDb_ instead.
        const float kFade = std::min(1.0f, std::max(0.0f, (c.kMax - kRaw) / 0.67f));
        const float k = kRaw * (1.0f + spread * trimK_ * kFade);
        const float kMax = c.kMax;
        // Self-oscillation level: set by where the loop saturates, so scale the saturation point.
        const float driveV = c.drive * std::exp(-0.115129f * spread * trimLevelDb_);  // 10^(-dB/20)
        const float driveInvV = 1.0f / driveV;
        // Measured: the hardware filter is already self-oscillating behind the closed VCA, so a
        // note at RES 10 sounds at once even at low cutoff (90% level in ~0.1 s at cutoff 2,
        // ~0.02 s at 3). A model voice starts from silence and would take ~1 s to build up there,
        // so measured models start an idle filter at a self-oscillation-sized level instead.
        if (jumpStart_) {
            jumpStart_ = false;
            if (!c.basic && k >= 4.0f && std::fabs(s_[0]) + std::fabs(s_[3]) < 1e-3f) {
                const float a = 0.5f * driveInvV;
                s_[0] = a; s_[1] = 0.0f; s_[2] = -a; s_[3] = 0.0f;
            }
        }
        const bool useSaw = c.sawLvl != 0.0f, usePulse = c.pulseLvl != 0.0f;
        const bool useSub = c.subLvl != 0.0f, useNoise = c.noiseLvl != 0.0f;
        const float gateTarget = gate_ ? 1.0f : 0.0f;

        for (int i = 0; i < n; ++i) {
            // ---- DCO ----
            const float t = phase_;
            float x = 0.0f;
            if (useSaw) x += (2.0f * t - 1.0f - polyblep(t, dt)) * c.sawLvl;

            // Pulse (measured phase): falls together with the saw's reset, low for the first `pw`
            // of the cycle, high for the rest. Phase-coherent with saw and sub, as on the reference hardware.
            if (usePulse) {
                float pulse = t < pw ? -1.0f : 1.0f;
                pulse -= polyblep(t, dt);
                float tf = t - pw; if (tf < 0.0f) tf += 1.0f;
                pulse += polyblep(tf, dt);
                x += (basic ? -pulse : pulse) * c.pulseLvl;  // Basic used the opposite phase
            }

            // Sub: square one octave down, derived from the main phase so edges line up.
            if (useSub) {
                const float st = (t + (subFlip_ ? 1.0f : 0.0f)) * 0.5f;
                const float sdt = dt * 0.5f;
                float sub = st < 0.5f ? 1.0f : -1.0f;
                sub += polyblep(st, sdt);
                float stf = st + 0.5f; if (stf >= 1.0f) stf -= 1.0f;
                sub -= polyblep(stf, sdt);
                x += sub * c.subLvl;
            }
            if (useNoise) x += (basic ? rng_.bipolar() : noiseLp_.lp(rng_.bipolar())) * c.noiseLvl;

            bool wrapped = false;
            if (osc2Wave != Osc2Off) x += osc2Sample(osc2Wave, dt2, pw2) * osc2Lvl;
            x *= 0.5f;

            phase_ += dt;
            if (phase_ >= 1.0f) { phase_ -= 1.0f; subFlip_ = !subFlip_; wrapped = true; }
            if (osc2Wave != Osc2Off) {
                if (sync && wrapped) hardSync(osc2Wave, dt, dt2, pw2);
                else { phase2_ += dt2; if (phase2_ >= 1.0f) phase2_ -= 1.0f; syncCorr_ = 0.0f; }
            }

            // ---- ENV ----
            switch (stage_) {
                case Stage::Attack:
                    if (basic) env_ += (1.3f - env_) * aInc; else env_ += aInc;
                    if (env_ >= 1.0f) { env_ = 1.0f; stage_ = Stage::Decay; }
                    break;
                case Stage::Decay:   env_ += (sus - env_) * dC; break;
                case Stage::Release:
                    env_ -= env_ * rC;
                    if (env_ < 1e-5f) { env_ = 0.0f; stage_ = Stage::Idle; }
                    break;
                case Stage::Idle: break;
            }
            gateAmp_ += (gateTarget - gateAmp_) * gateCoef_;
            if (env2On) {
                switch (stage2_) {
                    case Stage::Attack:
                        if (basic) env2_ += (1.3f - env2_) * aInc2_; else env2_ += aInc2_;
                        if (env2_ >= 1.0f) { env2_ = 1.0f; stage2_ = Stage::Decay; }
                        break;
                    case Stage::Decay:   env2_ += (sus2 - env2_) * dC2_; break;
                    case Stage::Release:
                        env2_ -= env2_ * rC2_;
                        if (env2_ < 1e-5f) { env2_ = 0.0f; stage2_ = Stage::Idle; }
                        break;
                    case Stage::Idle: break;
                }
            }
            const float envF = vcfFromEnv2 ? env2_ : env_;

            // ---- VCF: zero-delay-feedback 4-pole ladder, saturating input ----
            float octRaw = baseOct + c.envOct * envF;
            if (mods) octRaw += cutS + cutE1 * env_ + cutE2 * env2_;
            octRaw += slope * (octRaw - kTrimRefOct);  // this voice's cutoff scale error
            const float oct = std::min(std::max(octRaw, c.gMinOct), c.gMaxOct);
            // Measured: the reference hardware's resonance gets ~6% stronger per octave as the cutoff goes down.
            // Capped at the top setting so self-oscillation stays level across the range (also measured).
            const float kEff = std::min(kMax, k * std::min(1.35f, std::max(1.0f, 1.0f + c.resSlope * (10.9f - oct))));
            const float fi = (oct - c.gMinOct) * c.gStepsPerOct;
            const int ii = static_cast<int>(fi);
            const float G = c.gTable[ii] + (fi - static_cast<float>(ii)) * (c.gTable[ii + 1] - c.gTable[ii]);
            const float inv = 1.0f - G;                 // = 1/(1+g)
            const float G2 = G * G, G4 = G2 * G2;
            const float sigma = (((G * s_[0] + s_[1]) * G + s_[2]) * G + s_[3]) * inv;
            // Tiny thermal noise so the filter can self-oscillate with all oscillators off, like the circuit.
            float u = (x + c.thermal * thermalRng_.bipolar() - kEff * sigma) / (1.0f + kEff * G4);
            // Gentle saturation: the reference hardware compresses a full saw+pulse+sub mix by only ~0.6 dB.
            u = softClip(u * driveV) * driveInvV;
            float y = u;
            for (int p = 0; p < 4; ++p) {
                const float v = (y - s_[p]) * G;
                const float lp = v + s_[p];
                s_[p] = lp + v;
                y = lp;
            }

            // ---- VCA ----
            const float amp = c.vcaGate ? gateAmp_ : (vcaFromEnv2 ? env2_ : env_);
            float o = y * c.resComp * amp * c.vcaGain;
            if (mods) o *= std::max(0.0f, 1.0f + ampS + ampE1 * env_ + ampE2 * env2_);
            out[i] += o;
        }

        const bool ampDone = c.vcaGate ? (!gate_ && gateAmp_ < 1e-5f)
                                       : (vcaFromEnv2 ? stage2_ == Stage::Idle : stage_ == Stage::Idle);
        if (ampDone) { active_ = false; sustained_ = false; }
    }

private:
    enum class Stage { Idle, Attack, Decay, Release };

    // Osc 2 waveform at the current phase (band-limited saw/pulse, naive triangle).
    float osc2Sample(int wave, float dt2, float pw2) const {
        const float t = phase2_;
        switch (wave) {
            case Osc2Saw: return 2.0f * t - 1.0f - polyblep(t, dt2) + syncCorr_;
            case Osc2Pulse: {
                float p = t < pw2 ? -1.0f : 1.0f;
                p -= polyblep(t, dt2);
                float tf = t - pw2; if (tf < 0.0f) tf += 1.0f;
                p += polyblep(tf, dt2);
                return p + syncCorr_;
            }
            default: return 1.0f - 4.0f * std::fabs(t - 0.5f);  // triangle (gentle harmonics: aliasing is low)
        }
    }

    // Hard sync: osc 1 just wrapped, so restart osc 2 at the same fraction of a sample.
    // The jump is smoothed with a one-sided polyBLEP residual on the following sample.
    void hardSync(int wave, float dt, float dt2, float pw2) {
        const float frac = dt > 0.0f ? phase_ / dt : 0.0f;          // how far past the wrap osc 1 is
        auto naive = [&](float t) {
            if (wave == Osc2Saw) return 2.0f * t - 1.0f;
            if (wave == Osc2Pulse) return t < pw2 ? -1.0f : 1.0f;
            return 1.0f - 4.0f * std::fabs(t - 0.5f);
        };
        float cont = phase2_ + dt2 * (1.0f - frac); if (cont >= 1.0f) cont -= 1.0f;
        const float newPhase = std::min(0.999f, frac * dt2);
        const float jump = naive(newPhase) - naive(cont);
        phase2_ = newPhase;
        syncCorr_ = (wave == Osc2Triangle) ? 0.0f : -0.5f * jump * (1.0f - frac);
    }

    void updateDrift(const BlockCtx& c) {
        driftTimer_ -= c.blockSeconds;
        if (driftTimer_ <= 0.0f) {
            driftTarget_ = driftRng_.bipolar();
            driftTimer_ = 0.3f + 1.2f * driftRng_.unipolar();
        }
        drift_ += (driftTarget_ - drift_) * std::min(1.0f, c.blockSeconds / 0.6f);
    }

    float fs_ = 48000.0f;
    Rng rng_;         // noise source
    Rng thermalRng_;  // filter thermal noise
    Rng driftRng_;    // tolerances and drift
    int note_ = 60;
    bool gate_ = false, sustained_ = false, active_ = false;
    uint64_t order_ = 0;

    float phase_ = 0.0f;
    bool subFlip_ = false;

    Stage stage_ = Stage::Idle;
    float env_ = 0.0f, gateAmp_ = 0.0f, gateCoef_ = 0.0f;
    float lfoFade_ = 0.0f;
    float noteTime_ = 0.0f;
    float cA_ = -1, cD_ = -1, cR_ = -1, cTol_ = -1, aInc_ = 0, dC_ = 0, rC_ = 0;
    bool cBasic_ = false;

    // Extras state
    Rng modRng_;
    Stage stage2_ = Stage::Idle;
    float env2_ = 0.0f;
    float cA2_ = -1, cD2_ = -1, cR2_ = -1, cTol2_ = -1, aInc2_ = 0, dC2_ = 0, rC2_ = 0;
    bool cBasic2_ = false;
    float velocity_ = 0.0f, noteRandom_ = 0.0f;
    float lfo2Phase_ = 0.0f, lfo2Held_ = 0.0f, lfo2Next_ = 0.0f, lfo2Time_ = 0.0f;
    bool lfo2KeySync_ = false;
    float phase2_ = 0.0f, syncCorr_ = 0.0f;
    OnePole noiseLp_;
    float s_[4] = {0, 0, 0, 0};
    bool jumpStart_ = false;   // first block after note-on (self-oscillation start, measured models)

    float pitchTol_ = 0, cutoffTol_ = 0, envTol_ = 0;
    float trimOct_ = 0, trimSlope_ = 0, trimK_ = 0, trimLevelDb_ = 0;
    float drift_ = 0, driftTarget_ = 0, driftTimer_ = 0;
};

} // namespace dco
