// SPDX-License-Identifier: GPL-3.0-or-later
// Engine tests: run with ./engine_tests  (exit code 0 = all passed)
#include "../Sources/SynthCore/include/dcoc.h"
#include "../Sources/SynthCore/engine/Synth.h"
#include <cmath>
#include <cstdio>
#include <vector>

using namespace dco;

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } else { std::printf("ok   "); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static constexpr float FS = 48000.0f;

static void render(Synth& s, std::vector<float>& L, std::vector<float>& R, float seconds) {
    const int n = static_cast<int>(seconds * FS);
    L.assign(n, 0); R.assign(n, 0);
    for (int i = 0; i < n; i += 256) s.render(&L[i], &R[i], std::min(256, n - i));
}

static void cleanPatch(Synth& s) {
    s.setParam(P::Chorus, 0); s.setParam(P::Analog, 0); s.setParam(P::Hpf, 1);
    s.setParam(P::VcfFreq, 1.0f); s.setParam(P::VcfRes, 0); s.setParam(P::VcfEnv, 0);
    s.setParam(P::EnvA, 0); s.setParam(P::EnvS, 1); s.setParam(P::DcoSub, 0);
    s.setParam(P::LfoDelay, 0); s.setParam(P::DcoLfo, 0);
}

static double measureFreq(const std::vector<float>& x, size_t start) {
    // Count rising zero crossings with linear interpolation.
    double first = -1, last = -1; int count = 0;
    for (size_t i = start + 1; i < x.size(); ++i) {
        if (x[i - 1] < 0 && x[i] >= 0) {
            const double t = (i - 1) + (-x[i - 1]) / (x[i] - x[i - 1]);
            if (first < 0) first = t; else ++count;
            last = t;
        }
    }
    return count > 0 ? count * FS / (last - first) : 0.0;
}

int main() {
    std::vector<float> L, R;

    for (int q = 0; q <= 2; ++q) {
        const char* qn[] = {"Basic", "Eco", "Real"};
        // 1. Pitch accuracy: A4 square wave = 440 Hz
        Synth s(FS, 6, static_cast<Quality>(q));
        cleanPatch(s);
        s.setParam(P::DcoSaw, 0); s.setParam(P::DcoPulse, 1); s.setParam(P::DcoPwm, 0);
        s.noteOn(69, 100);
        render(s, L, R, 1.0f);
        const double f = measureFreq(L, 4800);
        const double cents = 1200.0 * std::log2(f / 440.0);
        CHECK(std::fabs(cents) < 1.0, "[%s] A4 pitch %.3f Hz (%.2f cents)", qn[q], f, cents);

        // 2. Range switch: 16' is one octave down
        s.setParam(P::DcoRange, 0);
        render(s, L, R, 1.0f);
        const double f16 = measureFreq(L, 4800);
        CHECK(std::fabs(f16 - 220.0) < 0.5, "[%s] 16' range %.3f Hz", qn[q], f16);
    }

    {
        // 3. Voice allocation: 10 notes on a 6-voice synth -> 6 active, all off -> all idle
        Synth s(FS, 6, Quality::Real);
        s.setParam(P::EnvR, 0.2f);
        for (int n = 48; n < 58; ++n) s.noteOn(n, 100);
        render(s, L, R, 0.1f);
        CHECK(s.activeVoices() == 6, "10 notes on 6 voices -> %d active", s.activeVoices());
        for (int n = 48; n < 58; ++n) s.noteOff(n);
        render(s, L, R, 2.0f);
        CHECK(s.activeVoices() == 0, "all notes released -> %d active after 2 s", s.activeVoices());
    }

    {
        // 4. Sustain pedal holds notes, release frees them
        Synth s(FS, 6, Quality::Real);
        s.setParam(P::EnvR, 0.1f);
        s.sustainPedal(true);
        s.noteOn(60, 100); s.noteOff(60);
        render(s, L, R, 1.0f);
        CHECK(s.activeVoices() == 1, "sustain pedal holds note (%d active)", s.activeVoices());
        s.sustainPedal(false);
        render(s, L, R, 1.0f);
        CHECK(s.activeVoices() == 0, "pedal up releases note (%d active)", s.activeVoices());
    }

    {
        // 5. Retriggering the same note reuses its voice (no stacking)
        Synth s(FS, 6, Quality::Real);
        for (int i = 0; i < 5; ++i) { s.noteOn(60, 100); render(s, L, R, 0.02f); }
        CHECK(s.activeVoices() == 1, "same note x5 -> %d voice", s.activeVoices());
    }

    {
        // 6. Self-oscillation: resonance at max with no oscillators still rings
        Synth s(FS, 6, Quality::Real);
        cleanPatch(s);
        s.setParam(P::DcoSaw, 0); s.setParam(P::DcoPulse, 0);
        s.setParam(P::DcoNoise, 0.02f);
        s.setParam(P::VcfRes, 1.0f); s.setParam(P::VcfFreq, 0.6f); s.setParam(P::VcfKybd, 0);
        s.noteOn(60, 100);
        render(s, L, R, 2.0f);
        double rms = 0; for (size_t i = 48000; i < L.size(); ++i) rms += L[i] * L[i];
        rms = std::sqrt(rms / (L.size() - 48000));
        const double fc = std::pow(2.0, 2.433 + 14.12 * 0.6); // measured cutoff curve
        const double f = measureFreq(L, 48000);
        CHECK(rms > 0.02, "filter self-oscillates (rms %.3f)", rms);
        CHECK(std::fabs(1200.0 * std::log2(f / fc)) < 100.0, "self-osc pitch %.1f Hz vs cutoff %.1f Hz", f, fc);
    }

    {
        // 7. Robustness: every parameter at 0 and at max, many notes, no NaN/Inf, output bounded
        for (int extreme = 0; extreme < 2; ++extreme) {
            Synth s(FS, 6, Quality::Real);
            for (int i = 0; i < kNumParams; ++i) {
                const int steps = kParams[i].steps;
                s.setParam(static_cast<P>(i), extreme ? (steps ? steps - 1 : 1.0f) : 0.0f);
            }
            s.setParam(P::Volume, 1.0f); s.setParam(P::VcaLevel, 1.0f);
            for (int n = 0; n < 128; n += 11) s.noteOn(n, 127);
            render(s, L, R, 1.0f);
            bool finite = true; float peak = 0;
            for (size_t i = 0; i < L.size(); ++i) {
                if (!std::isfinite(L[i]) || !std::isfinite(R[i])) finite = false;
                peak = std::max(peak, std::max(std::fabs(L[i]), std::fabs(R[i])));
            }
            CHECK(finite && peak <= 1.0f, "all params %s: finite=%d peak=%.3f", extreme ? "max" : "min", finite, peak);
        }
    }

    {
        // 8. Silence after release is true silence (no DC, no denormal junk)
        Synth s(FS, 6, Quality::Real);
        s.setParam(P::Chorus, 0);
        s.noteOn(60, 100); render(s, L, R, 0.5f);
        s.noteOff(60); render(s, L, R, 6.0f);
        float tail = 0; for (size_t i = L.size() - 4800; i < L.size(); ++i) tail = std::max(tail, std::fabs(L[i]));
        CHECK(tail < 1e-4f, "tail after release %.2e", tail);
    }

    {
        // 9. C API: CC mapping and MIDI path
        DcoEngine* e = dco_create(FS, 6, 2);
        std::vector<float> l(512), r(512);
        dco_midi(e, 0xB0, 74, 0);    // cutoff to 0
        dco_midi(e, 0xB0, 28, 127);  // chorus to I+II
        dco_midi(e, 0x90, 60, 100);
        dco_render(e, l.data(), r.data(), 512);
        CHECK(dco_param_value(e, (int)P::VcfFreq) == 0.0f, "CC74 -> VcfFreq = %.2f", dco_param_value(e, (int)P::VcfFreq));
        CHECK(dco_param_value(e, (int)P::Chorus) == 3.0f, "CC28 127 -> Chorus = %.0f", dco_param_value(e, (int)P::Chorus));
        CHECK(dco_active_voices(e) == 1, "MIDI note on -> %d voice", dco_active_voices(e));
        dco_midi(e, 0x80, 60, 0);
        dco_destroy(e);
    }

    {
        // 10. Quality switch while playing keeps pitch correct
        Synth s(FS, 6, Quality::Real);
        cleanPatch(s);
        s.setParam(P::DcoSaw, 0); s.setParam(P::DcoPulse, 1); s.setParam(P::DcoPwm, 0);
        s.noteOn(69, 100); render(s, L, R, 0.2f);
        s.setQuality(Quality::Eco); s.noteOn(69, 100); render(s, L, R, 1.0f);
        const double f1 = measureFreq(L, 4800);
        s.setQuality(Quality::Basic); s.noteOn(69, 100); render(s, L, R, 1.0f);
        const double f0b = measureFreq(L, 4800);
        s.setQuality(Quality::Real); s.noteOn(69, 100); render(s, L, R, 1.0f);
        const double f2 = measureFreq(L, 4800);
        CHECK(std::fabs(f1 - 440) < 0.5 && std::fabs(f2 - 440) < 0.5 && std::fabs(f0b - 440) < 0.5,
              "quality switch pitch: Basic %.2f, Eco %.2f, Real %.2f Hz", f0b, f1, f2);
    }


    // ---------------- DCO Model 6A extras ----------------
    {
        // 11. Osc 2 alone, +7 semitones: a fifth above A4
        Synth s(FS, 6, Quality::Real);
        cleanPatch(s);
        s.setParam(P::DcoSaw, 0); s.setParam(P::Osc2Wave, 2); s.setParam(P::Osc2Pw, 0.5f);
        s.setParam(P::Osc2Semi, 19);
        s.noteOn(69, 100); render(s, L, R, 1.0f);
        const double f = measureFreq(L, 4800), want = 440.0 * std::pow(2.0, 7.0 / 12.0);
        CHECK(std::fabs(1200.0 * std::log2(f / want)) < 2.0, "osc 2 +7 semitones: %.2f Hz (want %.2f)", f, want);

        // 12. Hard sync: osc 2 tuned up but synced -> output repeats at osc 1's pitch
        s.setParam(P::Osc2Sync, 1); s.setParam(P::Osc2Wave, 1);
        s.noteOn(69, 100); render(s, L, R, 1.0f);
        // The synced wave repeats every osc 1 period (48000/440 samples), not at osc 2's own pitch.
        auto corr = [&](double lag) {
            double num = 0, a = 0, b = 0;
            for (size_t i = 4800; i + 200 < L.size(); ++i) {
                const double p = i + lag; const size_t k = static_cast<size_t>(p); const double fr = p - k;
                const double y = L[k] * (1 - fr) + L[k + 1] * fr;
                num += L[i] * y; a += L[i] * L[i]; b += y * y;
            }
            return num / std::sqrt(a * b);
        };
        const double c1 = corr(FS / 440.0), c2 = corr(FS / 659.26);
        CHECK(c1 > 0.97 && c1 > c2, "hard sync repeats at osc 1's period (corr %.3f vs %.3f at osc 2's)", c1, c2);
    }
    {
        // 13. ENV 2 drives the amp: a short ENV 2 release ends the note even though ENV 1's release is long
        Synth s(FS, 6, Quality::Eco);
        s.setParam(P::VcaMode, 0); s.setParam(P::VcaEnvSrc, 1);
        s.setParam(P::EnvR, 1.0f); s.setParam(P::Env2R, 0.1f); s.setParam(P::Env2S, 1.0f);
        s.noteOn(60, 100); render(s, L, R, 0.5f); s.noteOff(60); render(s, L, R, 1.0f);
        CHECK(s.activeVoices() == 0, "ENV 2 on the amp releases the voice (%d active)", s.activeVoices());
    }
    {
        // 14. Mod matrix: velocity -> amp makes loud and soft notes differ
        auto level = [&](int vel) {
            Synth s(FS, 6, Quality::Eco);
            s.setParam(P::Chorus, 0);
            s.setParam(P::Mod1Src, SrcVelocity); s.setParam(P::Mod1Dst, DstAmp); s.setParam(P::Mod1Amt, 1.0f);
            s.noteOn(60, vel); render(s, L, R, 0.5f);
            double r = 0; for (size_t i = 12000; i < L.size(); ++i) r += L[i] * L[i];
            return 10.0 * std::log10(r / (L.size() - 12000) + 1e-30);
        };
        const double loud = level(127), soft = level(20);
        CHECK(loud - soft > 6.0, "velocity -> amp: loud %.1f dB, soft %.1f dB", loud, soft);
    }
    {
        // 15. LFO 2 -> pitch: the pitch actually moves
        Synth s(FS, 6, Quality::Eco);
        cleanPatch(s);
        s.setParam(P::DcoSaw, 0); s.setParam(P::DcoPulse, 1); s.setParam(P::DcoPwm, 0);
        s.setParam(P::Lfo2Shape, 4); s.setParam(P::Lfo2Rate, 0.4f);   // 0.8 Hz square
        s.setParam(P::Mod1Src, SrcLfo2); s.setParam(P::Mod1Dst, DstPitch); s.setParam(P::Mod1Amt, 0.5f + 0.5f / 24.0f);  // ±1 semitone
        s.noteOn(69, 100);
        double lo = 1e9, hi = 0;
        for (int k = 0; k < 8; ++k) { render(s, L, R, 0.3f); const double f = measureFreq(L, 1000); lo = std::min(lo, f); hi = std::max(hi, f); }
        CHECK(1200.0 * std::log2(hi / lo) > 150.0, "LFO 2 square -> pitch: %.1f to %.1f Hz", lo, hi);
    }
    {
        // 16. Extras at their defaults change nothing (render twice: default vs explicitly 'off')
        Synth a(FS, 6, Quality::Real), b(FS, 6, Quality::Real);
        b.setParam(P::Osc2Wave, 0); b.setParam(P::VcfEnvSrc, 0); b.setParam(P::VcaEnvSrc, 0);
        for (int i = 0; i < kModSlots; ++i) b.setParam(static_cast<P>(static_cast<int>(P::Mod1Src) + 3 * i), 0);
        a.noteOn(60, 100); b.noteOn(60, 100);
        std::vector<float> L2, R2;
        render(a, L, R, 0.5f); render(b, L2, R2, 0.5f);
        CHECK(L == L2, "extras at default are bit-identical to extras off");
    }

    {
        // 17. Measured voice spread: each voice's self-oscillation sits at its own measured cutoff,
        // and a repeated key comes back on the same voice (like the reference hardware).
        auto selfOsc = [&](Synth& s, int note) {
            s.noteOn(note, 100); render(s, L, R, 0.8f); const double f = measureFreq(L, 20000);
            s.noteOff(note); render(s, L, R, 0.3f); return f;
        };
        Synth s(FS, 6, Quality::Real);
        cleanPatch(s);
        s.setParam(P::DcoSaw, 0); s.setParam(P::VcfKybd, 0); s.setParam(P::VcfRes, 1.0f); s.setParam(P::VcfFreq, 0.6f);
        s.setParam(P::VcaMode, 1); s.setParam(P::Analog, 0.4f);  // default: the measured unit's spread
        const double first = selfOsc(s, 48), again = selfOsc(s, 48);
        CHECK(std::fabs(1200.0 * std::log2(again / first)) < 5.0, "repeated key, same voice: %.1f then %.1f Hz", first, again);
        // Stack two keys so the second must take another voice, then hear it alone.
        s.noteOn(48, 100); render(s, L, R, 0.05f); s.noteOn(50, 100); render(s, L, R, 0.05f); s.noteOff(48);
        render(s, L, R, 0.8f); const double other = measureFreq(L, 20000);
        s.noteOff(50); render(s, L, R, 0.3f);
        const double gap = 1200.0 * std::log2(first / other);
        CHECK(std::fabs(gap) > 50.0, "two voices differ like the measured unit: %.0f cents apart", gap);

        Synth b(FS, 6, Quality::Basic);
        cleanPatch(b);
        b.setParam(P::Analog, 0.0f);
        b.noteOn(60, 100); render(b, L, R, 0.2f);
        CHECK(b.activeVoices() == 1, "Basic keeps its original voice handling");
    }

    std::printf("\n%s (%d failure%s)\n", failures ? "FAILED" : "ALL PASSED", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
