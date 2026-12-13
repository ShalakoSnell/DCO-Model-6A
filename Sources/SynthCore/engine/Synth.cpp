// SPDX-License-Identifier: GPL-3.0-or-later
#include "Synth.h"
#include "VoiceTrims.h"
#include <algorithm>
#include <cmath>

namespace dco {

static int oversampleFor(Quality q) { return q == Quality::Basic ? 1 : (q == Quality::Eco ? 2 : 4); }

Synth::Synth(float sampleRate, int numVoices, Quality quality)
    : fs_(sampleRate), numVoices_(std::clamp(numVoices, 1, kMaxVoices)), quality_(quality),
      os_(oversampleFor(quality)), fsInt_(sampleRate * static_cast<float>(os_)) {
    for (int i = 0; i < kMaxVoices; ++i) voices_[i].init(fsInt_, 0xC0FFEEu + 7919u * static_cast<uint32_t>(i));
    for (int i = 0; i < kNumParams; ++i) target_[i] = cur_[i] = kParams[i].def;
    smoothCoef_ = 1.0f - std::exp(-static_cast<float>(kBlock) / (0.02f * fs_)); // ~20 ms
    chorus_.init(fs_);
    chorus2x_.init(2.0f * fs_);
    dcBlock2x_.setCutoff(8.0f, 2.0f * fs_);
    bassLp2x_.setCutoff(120.0f, 2.0f * fs_);
    applyQuality();
    dcBlock_.setCutoff(8.0f, fs_);
    bassLp_.setCutoff(120.0f, fs_);
    outLpL_.setCutoff(16000.0f, fs_);
    outLpR_.setCutoff(16000.0f, fs_);
}

// Table of the ladder's one-pole gain G = g/(1+g), g = tan(pi*fc/fs), every 1/128 octave from 10 Hz up
// to 0.42*fs. Linear interpolation between entries is accurate to ~1e-5.
void Synth::buildFilterTable() {
    const float minOct = std::log2(10.0f), maxOct = std::log2(0.42f * fsInt_), steps = 128.0f;
    const int n = static_cast<int>((maxOct - minOct) * steps) + 3;
    gTable_.resize(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        const double fc = std::min(std::exp2(static_cast<double>(minOct) + i / static_cast<double>(steps)), 0.42 * static_cast<double>(fsInt_));
        const double g = std::tan(3.14159265358979 * fc / fsInt_);
        gTable_[static_cast<size_t>(i)] = static_cast<float>(g / (1.0 + g));
    }
    ctx_.gTable = gTable_.data();
    ctx_.gMinOct = minOct;
    ctx_.gMaxOct = maxOct;
    ctx_.gStepsPerOct = steps;
}

void Synth::setQuality(Quality q) {
    if (q == quality_) return;
    quality_ = q;
    os_ = oversampleFor(q);
    fsInt_ = fs_ * static_cast<float>(os_);
    for (auto& v : voices_) v.setSampleRate(fsInt_);
    decim2to1_ = Decimator2();
    decim4to2_ = Decimator2();
    decimL_ = Decimator2();
    decimR_ = Decimator2();
    applyQuality();
}

// Model switches for the current quality, plus everything that depends on the internal rate.
void Synth::applyQuality() {
    const bool basic = quality_ == Quality::Basic;
    BlockCtx& c = ctx_;
    c.basic = basic;
    c.pwScale = basic ? 0.45f : 0.6f;
    c.cutoffTolScale = basic ? 0.2f : 0.1f;
    // Measured: one voice's cutoff wandered under 3 cents over two minutes, so the slow random
    // drift is much smaller in the measured models than in the original.
    c.cutoffDrift = basic ? 0.05f : 0.004f;
    c.drive = basic ? 1.0f : 0.35f;
    c.kMax = basic ? 99.0f : 4.07f;
    c.resSlope = basic ? 0.0f : 0.06f;
    rateNoiseScale_ = std::sqrt(static_cast<float>(os_) / 2.0f);
    c.thermal = basic ? 0.0f : 1e-3f * rateNoiseScale_;
    chorus_.setModel(basic ? ChorusModel::basic() : ChorusModel::measured());
    chorus2x_.setModel(ChorusModel::measured());
    for (auto& m : memo_) m = Memo();   // curves differ between models
    hpfMode_ = -1;                      // HPF corner differs too
    // Measured models: each voice gets one of the reference unit's measured filter chips.
    for (int i = 0; i < kMaxVoices; ++i) {
        const VoiceTrim& t = kMeasuredVoiceTrims[i % kNumMeasuredVoices];
        if (basic) voices_[i].setTrims(0.0f, 0.0f, 0.0f, 0.0f);
        else voices_[i].setTrims(t.octOffset, t.slope, t.kScale, t.selfOscDb);
    }
    buildFilterTable();
}

void Synth::setParam(P p, float value) {
    const ParamInfo& pi = info(p);
    if (pi.steps > 0) value = std::clamp(std::round(value), 0.0f, static_cast<float>(pi.steps - 1));
    else value = std::clamp(value, 0.0f, 1.0f);
    target_[static_cast<int>(p)] = value;
    if (pi.steps > 0) cur_[static_cast<int>(p)] = value;
}

void Synth::setParamFromCc(P p, int value7) {
    value7 = std::clamp(value7, 0, 127);
    const ParamInfo& pi = info(p);
    if (pi.steps > 0) setParam(p, static_cast<float>(std::min(pi.steps - 1, value7 * pi.steps / 128)));
    else setParam(p, static_cast<float>(value7) / 127.0f);
}

void Synth::noteOn(int note, int velocity) {
    if (velocity <= 0) { noteOff(note); return; }  // the reference hardware has no velocity; it's only a gate here.
    ++noteCounter_;

    // Same note already sounding: retrigger that voice.
    for (int i = 0; i < numVoices_; ++i) {
        Voice& v = voices_[i];
        if (v.active() && v.note() == note) { v.noteOn(note, noteCounter_, velocity); return; }
    }
    int chosen = -1;
    // Measured models: a key goes back to the free voice that last played it (measured: the
    // reference hardware gives a repeated key the same voice, even in Poly 1). Voices sound
    // different, so this keeps a repeated note's colour the same.
    if (quality_ != Quality::Basic)
        for (int i = 0; i < numVoices_; ++i)
            if (!voices_[i].active() && voices_[i].note() == note && voices_[i].order() > 0) { chosen = i; break; }
    // Otherwise the next free voice in round-robin order.
    for (int j = 0; j < numVoices_ && chosen < 0; ++j) {
        const int i = (nextVoice_ + j) % numVoices_;
        if (!voices_[i].active()) { chosen = i; break; }
    }
    // Otherwise steal: the quietest released voice, else the oldest held one.
    if (chosen < 0) {
        float best = 1e9f;
        for (int i = 0; i < numVoices_; ++i) {
            const Voice& v = voices_[i];
            if (!v.gate() && !v.sustained() && v.level() < best) { best = v.level(); chosen = i; }
        }
    }
    if (chosen < 0) {
        uint64_t oldest = UINT64_MAX;
        for (int i = 0; i < numVoices_; ++i)
            if (voices_[i].order() < oldest) { oldest = voices_[i].order(); chosen = i; }
    }
    voices_[chosen].noteOn(note, noteCounter_, velocity);
    nextVoice_ = (chosen + 1) % numVoices_;
}

void Synth::noteOff(int note) {
    for (int i = 0; i < numVoices_; ++i) {
        Voice& v = voices_[i];
        if (v.active() && v.gate() && v.note() == note) {
            if (sustain_) v.setSustained();
            else v.release();
        }
    }
}

void Synth::sustainPedal(bool down) {
    sustain_ = down;
    if (!down)
        for (int i = 0; i < numVoices_; ++i)
            if (voices_[i].sustained()) voices_[i].release();
}

void Synth::pitchBend(int value14) {
    bendSemis_ = 2.0f * static_cast<float>(std::clamp(value14, -8192, 8191)) / 8192.0f;
}

void Synth::modWheel(float amount) { mod_ = std::clamp(amount, 0.0f, 1.0f); }
void Synth::aftertouch(float amount) { aftertouch_ = std::clamp(amount, 0.0f, 1.0f); }

void Synth::allNotesOff(bool immediate) {
    sustain_ = false;
    for (int i = 0; i < kMaxVoices; ++i) {
        if (immediate) voices_[i].kill();
        else if (voices_[i].active()) voices_[i].release();
    }
}

int Synth::activeVoices() const {
    int n = 0;
    for (int i = 0; i < numVoices_; ++i) n += voices_[i].active() ? 1 : 0;
    return n;
}

void Synth::prepareBlock(int n) {
    for (int i = 0; i < kNumParams; ++i)
        if (kParams[i].steps == 0) cur_[i] += (target_[i] - cur_[i]) * smoothCoef_;

    BlockCtx& c = ctx_;
    c.fs = fsInt_;
    c.blockSeconds = static_cast<float>(n) / fs_;

    if (quality_ == Quality::Basic) prepareBasic(c); else prepareMeasured(c);
    c.vcaGate = discrete(P::VcaMode) == 1;
    c.vcaGain = 1.4f * smooth(P::VcaLevel);
    if (quality_ == Quality::Basic) {
        c.sustain = smooth(P::EnvS);
    } else {
        // Measured (leftovers 2026-12-13): sustain level at each SUSTAIN step, VCA in ENV mode.
        // Nearly linear in amplitude, slightly lower at the bottom (S1 = -21.2 dB, not -20).
        static const float susX[] = {0.0f, 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f, 0.7f, 0.8f, 0.9f, 1.0f};
        static const float susY[] = {0.0f, 0.0871f, 0.1841f, 0.2884f, 0.3936f, 0.4955f,
                                     0.5957f, 0.6998f, 0.8035f, 0.9016f, 1.0f};
        c.sustain = linInterp(smooth(P::EnvS), susX, susY);
    }
    c.analog = smooth(P::Analog);
    c.pitchOffset = 12.0f * static_cast<float>(discrete(P::DcoRange) - 1) + bendSemis_;
    c.pw = smooth(P::DcoPwm);
    c.pwmFromLfo = discrete(P::DcoPwmMode) == 0;
    // VCF LFO depth: measured (leftovers 2026-12-13) as 0.68 octaves peak to peak per step,
    // linear in the slider, the same at cutoff 4 and 6: +/-3.4 octaves at 10.
    c.lfoOct = (quality_ == Quality::Basic ? 3.0f : 3.4f) * smooth(P::VcfLfo);
    c.kybd = smooth(P::VcfKybd);  // measured: ~1 octave per octave at 10, pivot near C4

    prepareExtras(c);

    lfoPhase_ += lfoHz_ * c.blockSeconds;
    lfoPhase_ -= std::floor(lfoPhase_);
    c.lfo = 4.0f * std::fabs(lfoPhase_ - 0.5f) - 1.0f;

    const int hpf = discrete(P::Hpf);
    if (hpf != hpfMode_) {
        hpfMode_ = hpf;
        const float hz = hpf == 2 ? (quality_ == Quality::Basic ? 240.0f : 225.0f) : 720.0f;  // measured ~225 / ~720 Hz
        if (hpf >= 2) { hpf_.setCutoff(hz, fs_); hpf2x_.setCutoff(hz, 2.0f * fs_); }
    }
}

// The measured curves (measurement rig, 2026-11-16).
void Synth::prepareMeasured(BlockCtx& c) {
    // LFO: triangle; 2.78 Hz at 3, 5.83 Hz at 6, 29.1 Hz at 10 (0 is approximate).
    static const float lfoX[] = {0.0f, 0.3f, 0.6f, 1.0f};
    static const float lfoY[] = {0.17f, 2.78f, 5.83f, 29.1f};
    lfoHz_ = memo_[0].get(smooth(P::LfoRate), [](float k) { return logInterp(k, lfoX, lfoY); });
    // LFO delay: hold 0.46 s at 5, 3.3 s at 10, then ~1 s ramp.
    static const float dlyX[] = {0.0f, 0.05f, 0.5f, 1.0f};
    static const float dlyY[] = {0.001f, 0.05f, 0.46f, 3.3f};
    const float d = smooth(P::LfoDelay);
    c.lfoDelaySec = d < 0.01f ? 0.0f : memo_[1].get(d, [](float k) { return logInterp(k, dlyX, dlyY); });
    c.lfoRampSec = d < 0.01f ? 0.0f : 1.0f;
    // Vibrato depth: ±0.92 semitones at DCO LFO 5; square-law shape assumed.
    const float dl = smooth(P::DcoLfo);
    c.lfoPitchDepth = 3.85f * dl * dl + 0.6f * mod_;

    // Oscillator levels relative to the saw: pulse -2.1 dB vs an ideal square, sub +1.8 dB at full.
    c.sawLvl = discrete(P::DcoSaw) ? 1.0f : 0.0f;
    c.pulseLvl = discrete(P::DcoPulse) ? 0.785f : 0.0f;
    c.subLvl = 1.26f * smooth(P::DcoSub);
    // White noise spreads over a wider band at higher internal rates; keep the audible level constant
    // (calibrated at 2x).
    c.noiseLvl = kNoiseGain * rateNoiseScale_ * smooth(P::DcoNoise);

    // VCF cutoff: 5.4 Hz at 0, 1.412 octaves per slider step.
    c.cutoffOct = 2.433f + 14.12f * smooth(P::VcfFreq);
    // Resonance -> ladder feedback k (at ~1.9 kHz), self-oscillating at the top.
    static const float resX[] = {0.0f, 0.3f, 0.6f, 0.8f, 1.0f};
    static const float resY[] = {0.0f, 1.15f, 2.43f, 3.40f, 4.07f};
    c.resK = linInterp(smooth(P::VcfRes), resX, resY);
    c.resComp = 1.0f + 0.30f * c.resK;    // the reference hardware loses less bass than a textbook ladder
    c.envOct = (discrete(P::VcfEnvPol) ? -1.0f : 1.0f) * 15.0f * smooth(P::VcfEnv);

    // Envelope: linear attack 2 ms .. 3.1 s; exponential decay/release, tau 2.7 ms .. 10.9 s.
    static const float envX[] = {0.0f, 0.2f, 0.5f, 0.8f, 1.0f};
    static const float atkY[] = {0.0022f, 0.195f, 0.52f, 1.57f, 3.1f};
    static const float tauY[] = {0.0027f, 0.085f, 0.838f, 2.0f, 10.9f};
    c.attackSec = memo_[2].get(smooth(P::EnvA), [](float k) { return logInterp(k, envX, atkY); });
    c.decayTau = memo_[3].get(smooth(P::EnvD), [](float k) { return logInterp(k, envX, tauY); });
    c.releaseTau = memo_[4].get(smooth(P::EnvR), [](float k) { return logInterp(k, envX, tauY); });
}

// The original model, kept as the Basic quality setting.
void Synth::prepareBasic(BlockCtx& c) {
    auto expMap = [](float knob, float lo, float hi) { return lo * std::pow(hi / lo, knob); };
    lfoHz_ = memo_[0].get(smooth(P::LfoRate), [&](float k) { return expMap(k, 0.1f, 20.0f); });
    const float d = smooth(P::LfoDelay);
    c.lfoDelaySec = 0.0f;                 // original: plain linear fade-in, no hold
    c.lfoRampSec = 3.0f * d * d;
    const float dl = smooth(P::DcoLfo);
    c.lfoPitchDepth = 7.0f * dl * dl + 0.6f * mod_;

    c.sawLvl = discrete(P::DcoSaw) ? 1.0f : 0.0f;
    c.pulseLvl = discrete(P::DcoPulse) ? 1.0f : 0.0f;
    c.subLvl = smooth(P::DcoSub);
    c.noiseLvl = smooth(P::DcoNoise);

    c.cutoffOct = 4.3219f + 10.0f * smooth(P::VcfFreq);   // 20 Hz .. 20 kHz
    const float res = smooth(P::VcfRes);
    c.resK = 4.4f * res;
    c.resComp = 1.0f + 0.35f * res;
    c.envOct = (discrete(P::VcfEnvPol) ? -1.0f : 1.0f) * 9.0f * smooth(P::VcfEnv);

    c.attackSec = memo_[2].get(smooth(P::EnvA), [&](float k) { return expMap(k, 0.0015f, 3.0f); });
    c.decayTau = memo_[3].get(smooth(P::EnvD), [&](float k) { return expMap(k, 0.0015f, 12.0f) / 4.6f; });
    c.releaseTau = memo_[4].get(smooth(P::EnvR), [&](float k) { return expMap(k, 0.0015f, 12.0f) / 4.6f; });
}

// DCO Model 6A extras. Everything here is inert at the default settings.
void Synth::prepareExtras(BlockCtx& c) {
    // ENV 2 uses the same curve family as ENV 1 for the current model.
    if (quality_ == Quality::Basic) {
        auto expMap = [](float knob, float lo, float hi) { return lo * std::pow(hi / lo, knob); };
        c.attack2Sec = memo_[5].get(smooth(P::Env2A), [&](float k) { return expMap(k, 0.0015f, 3.0f); });
        c.decay2Tau = memo_[6].get(smooth(P::Env2D), [&](float k) { return expMap(k, 0.0015f, 12.0f) / 4.6f; });
        c.release2Tau = memo_[7].get(smooth(P::Env2R), [&](float k) { return expMap(k, 0.0015f, 12.0f) / 4.6f; });
    } else {
        static const float envX[] = {0.0f, 0.2f, 0.5f, 0.8f, 1.0f};
        static const float atkY[] = {0.0022f, 0.195f, 0.52f, 1.57f, 3.1f};
        static const float tauY[] = {0.0027f, 0.085f, 0.838f, 2.0f, 10.9f};
        c.attack2Sec = memo_[5].get(smooth(P::Env2A), [](float k) { return logInterp(k, envX, atkY); });
        c.decay2Tau = memo_[6].get(smooth(P::Env2D), [](float k) { return logInterp(k, envX, tauY); });
        c.release2Tau = memo_[7].get(smooth(P::Env2R), [](float k) { return logInterp(k, envX, tauY); });
    }
    c.sustain2 = smooth(P::Env2S);
    c.vcfEnvSrc = discrete(P::VcfEnvSrc);
    c.vcaEnvSrc = discrete(P::VcaEnvSrc);

    // LFO 2: 0.05–50 Hz, seven shapes, global or per voice.
    c.lfo2Shape = discrete(P::Lfo2Shape);
    c.lfo2Mode = discrete(P::Lfo2Mode);
    c.lfo2Hz = 0.05f * std::pow(1000.0f, smooth(P::Lfo2Rate));
    const float fade = smooth(P::Lfo2Delay);
    c.lfo2FadeSec = 5.0f * fade * fade;
    if (c.lfo2Mode == 0) {
        c.lfo2Global = lfoShape(c.lfo2Shape, lfo2Phase_, lfo2Held_, lfo2Next_);
        lfo2Phase_ += c.lfo2Hz * c.blockSeconds;
        if (lfo2Phase_ >= 1.0f) {
            lfo2Phase_ -= std::floor(lfo2Phase_);
            lfo2Held_ = lfo2Next_;
            lfo2Next_ = lfo2Rng_.bipolar();
        }
    }

    // Osc 2
    c.osc2Wave = discrete(P::Osc2Wave);
    c.osc2Semis = 12.0f * static_cast<float>(discrete(P::Osc2Octave) - 2)
                + static_cast<float>(discrete(P::Osc2Semi) - 12)
                + (smooth(P::Osc2Fine) - 0.5f);                      // ±50 cents
    c.osc2Level = smooth(P::Osc2Level);
    c.osc2Pw = smooth(P::Osc2Pw);
    c.osc2Sync = discrete(P::Osc2Sync) == 1;

    // Mod matrix
    c.modWheel = mod_;
    c.aftertouch = aftertouch_;
    c.hasMods = false;
    bool env2Mod = false;
    for (int i = 0; i < kModSlots; ++i) {
        const int base = static_cast<int>(P::Mod1Src) + 3 * i;
        auto& slot = c.slots[i];
        slot.src = static_cast<int>(target_[base] + 0.5f);
        slot.dst = static_cast<int>(target_[base + 1] + 0.5f);
        slot.amt = 2.0f * (cur_[base + 2] - 0.5f);
        if (std::fabs(slot.amt) < 0.004f) slot.amt = 0.0f;   // dead zone around the centre
        if (slot.src != SrcNone && slot.amt != 0.0f) {
            c.hasMods = true;
            if (slot.src == SrcEnv2) env2Mod = true;
        }
    }
    const bool vcaGate = discrete(P::VcaMode) == 1;
    c.env2Used = c.vcfEnvSrc == 1 || (c.vcaEnvSrc == 1 && !vcaGate) || env2Mod;
}

void Synth::render(float* L, float* R, int n) {
    int done = 0;
    while (done < n) {
        const int m = std::min(kBlock, n - done);
        prepareBlock(m);

        const int mi = m * os_;
        float* vbuf = os_ == 4 ? mono4_ : (os_ == 2 ? mono2_ : mono_);
        std::fill(vbuf, vbuf + mi, 0.0f);
        for (int i = 0; i < numVoices_; ++i)
            if (voices_[i].active()) voices_[i].render(ctx_, vbuf, mi);
        const bool basic = quality_ == Quality::Basic;
        const float mixGain = basic ? 0.5f : 0.35f;  // headroom for 6 coherent voices through the chorus
        const float boost = basic ? 1.0f : 1.19f;     // HPF 0 bass boost (measured +5 dB below 100 Hz)
        float* l = L + done;
        float* r = R + done;

        if (os_ == 4) {
            // Real: 4x voices -> 2x, then HPF and chorus at 2x, then each channel down to 1x.
            decim4to2_.process(mono4_, mono2_, 2 * m);
            for (int i = 0; i < 2 * m; ++i) {
                float x = mono2_[i] * mixGain;
                switch (hpfMode_) {
                    case 0: x = boost * (x + bassLp2x_.lp(x)); break;
                    case 2: case 3: x = hpf2x_.hp(x); break;
                    default: break;
                }
                mono2_[i] = dcBlock2x_.hp(x);
            }
            chorus2x_.process(mono2_, l2x_, r2x_, 2 * m, discrete(P::Chorus), ctx_.analog, rng_);
            decimL_.process(l2x_, l, m);
            decimR_.process(r2x_, r, m);
        } else {
            if (os_ == 2) decim2to1_.process(mono2_, mono_, m);
            // Voice mix -> HPF (global here, for CPU) -> DC blocker -> chorus
            for (int i = 0; i < m; ++i) {
                float x = mono_[i] * mixGain;
                switch (hpfMode_) {
                    case 0: x = boost * (x + bassLp_.lp(x)); break;
                    case 2: case 3: x = hpf_.hp(x); break;
                    default: break;
                }
                mono_[i] = dcBlock_.hp(x);
            }
            chorus_.process(mono_, l, r, m, discrete(P::Chorus), ctx_.analog, rng_);
        }

        const float vol = smooth(P::Volume);
        if (basic) {
            // Original output stage: no roll-off, no noise floor (level-matched to the measured model).
            const float gain = vol * vol * kBasicGain;
            for (int i = 0; i < m; ++i) { l[i] = softClip(l[i] * gain); r[i] = softClip(r[i] * gain); }
        } else {
            const float gain = vol * vol * 0.65f;
            // Output stage roll-off: about -3 dB at 16 kHz (measured on the saw's top harmonics).
            // Output noise floor: about 70 dB below a saw note at VCA 5 (measured), scaled by Analog.
            const float nf = kNoiseFloor * ctx_.analog / 0.4f;
            for (int i = 0; i < m; ++i) {
                l[i] = softClip(outLpL_.lp(l[i] + nf * rng_.bipolar()) * gain);
                r[i] = softClip(outLpR_.lp(r[i] + nf * rng_.bipolar()) * gain);
            }
        }
        done += m;
    }
}

} // namespace dco
