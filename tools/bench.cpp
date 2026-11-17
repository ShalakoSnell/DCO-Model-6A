// SPDX-License-Identifier: GPL-3.0-or-later
// CPU benchmark for the engine: typical, worst-case and idle scenarios for Basic, Eco and Real.
//   bench [seconds]
#include "../Sources/SynthCore/engine/Synth.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace dco;

struct Scenario { const char* name; void (*setup)(Synth&); int notes; };

static void typical(Synth& s) {  // like the "Velvet Pad" preset
    s.setParam(P::DcoSaw, 1); s.setParam(P::DcoPulse, 1); s.setParam(P::DcoPwm, 0.55f); s.setParam(P::DcoPwmMode, 0);
    s.setParam(P::DcoSub, 0.3f); s.setParam(P::VcfFreq, 0.5f); s.setParam(P::VcfRes, 0.1f); s.setParam(P::VcfEnv, 0.2f);
    s.setParam(P::EnvA, 0.3f); s.setParam(P::EnvS, 0.8f); s.setParam(P::Chorus, 2);
}
static void worst(Synth& s) {    // everything on at once
    typical(s);
    s.setParam(P::DcoNoise, 0.5f); s.setParam(P::DcoSub, 1.0f); s.setParam(P::VcfRes, 0.8f); s.setParam(P::VcfEnv, 0.6f);
    s.setParam(P::VcfLfo, 0.4f); s.setParam(P::DcoLfo, 0.3f); s.setParam(P::EnvA, 0.0f); s.setParam(P::EnvD, 0.5f);
    s.setParam(P::EnvS, 0.5f); s.setParam(P::Hpf, 2); s.setParam(P::Analog, 1.0f);
}
static void extras(Synth& s) {  // worst case plus every extra: osc 2 synced, ENV 2, per-voice LFO 2, 4 mod slots
    worst(s);
    s.setParam(P::Osc2Wave, 1); s.setParam(P::Osc2Semi, 19); s.setParam(P::Osc2Sync, 1);
    s.setParam(P::VcfEnvSrc, 1); s.setParam(P::Lfo2Mode, 2); s.setParam(P::Lfo2Shape, 6); s.setParam(P::Lfo2Rate, 0.5f);
    const int src[] = {SrcLfo2, SrcEnv2, SrcVelocity, SrcRandom}, dst[] = {DstOsc2Pitch, DstCutoff, DstAmp, DstPwm};
    for (int i = 0; i < 4; ++i) {
        const int base = static_cast<int>(P::Mod1Src) + 3 * i;
        s.setParam(static_cast<P>(base), src[i]); s.setParam(static_cast<P>(base + 1), dst[i]); s.setParam(static_cast<P>(base + 2), 0.7f);
    }
}
static void idle(Synth& s) { s.setParam(P::Chorus, 2); }

int main(int argc, char** argv) {
    const double seconds = argc > 1 ? std::atof(argv[1]) : 20.0;
    const float fs = 48000.0f;
    const int block = 128;
    Scenario scenarios[] = {{"typical 6-voice pad", typical, 6}, {"worst case, everything on", worst, 6},
                             {"worst case + all extras", extras, 6}, {"idle (no notes)", idle, 0}};
    std::vector<float> L(block), R(block);
    const char* qn[] = {"Basic", "Eco", "Real"};
    for (int q = 0; q <= 2; ++q) {
        for (auto& sc : scenarios) {
            Synth s(fs, 6, static_cast<Quality>(q));
            sc.setup(s);
            const int notes[] = {48, 55, 60, 64, 67, 71};
            for (int i = 0; i < sc.notes; ++i) s.noteOn(notes[i], 100);
            for (int i = 0; i < 400; ++i) s.render(L.data(), R.data(), block); // settle
            const int blocks = static_cast<int>(seconds * fs / block);
            const auto t0 = std::chrono::steady_clock::now();
            for (int b = 0; b < blocks; ++b) s.render(L.data(), R.data(), block);
            const double used = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            const double audio = blocks * block / fs;
            std::printf("%-5s %-28s %6.2f%% of one core   %6.2f us per 128-frame block\n",
                        qn[q], sc.name, 100.0 * used / audio, 1e6 * used / blocks);
        }
    }
    return 0;
}
