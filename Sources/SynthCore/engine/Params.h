// SPDX-License-Identifier: GPL-3.0-or-later
// Parameter definitions for the DCO Model 6A engine.
#pragma once
#include <array>
#include <cstring>

namespace dco {

enum class P : int {
    LfoRate, LfoDelay,
    DcoRange, DcoLfo, DcoPwm, DcoPwmMode, DcoPulse, DcoSaw, DcoSub, DcoNoise,
    Hpf,
    VcfFreq, VcfRes, VcfEnvPol, VcfEnv, VcfLfo, VcfKybd,
    VcaMode, VcaLevel,
    EnvA, EnvD, EnvS, EnvR,
    Chorus,
    Analog,
    Volume,

    // ---- DCO Model 6A extras (all default to "off": the core sounds exactly as measured) ----
    Env2A, Env2D, Env2S, Env2R,
    VcfEnvSrc, VcaEnvSrc,
    Lfo2Shape, Lfo2Rate, Lfo2Delay, Lfo2Mode,
    Osc2Wave, Osc2Octave, Osc2Semi, Osc2Fine, Osc2Level, Osc2Pw, Osc2Sync,
    Mod1Src, Mod1Dst, Mod1Amt,
    Mod2Src, Mod2Dst, Mod2Amt,
    Mod3Src, Mod3Dst, Mod3Amt,
    Mod4Src, Mod4Dst, Mod4Amt,
    Mod5Src, Mod5Dst, Mod5Amt,
    Mod6Src, Mod6Dst, Mod6Amt,
    Mod7Src, Mod7Dst, Mod7Amt,
    Mod8Src, Mod8Dst, Mod8Amt,
    Count
};

constexpr int kModSlots = 8;
enum ModSrc : int { SrcNone, SrcLfo1, SrcLfo2, SrcEnv1, SrcEnv2, SrcVelocity, SrcModWheel, SrcAftertouch, SrcKey, SrcRandom, kNumModSrc };
enum ModDst : int { DstPitch, DstOsc2Pitch, DstPwm, DstCutoff, DstRes, DstAmp, DstOsc2Level, DstLfo2Rate, kNumModDst };
enum Lfo2Shapes : int { ShapeTriangle, ShapeSine, ShapeSawUp, ShapeSawDown, ShapeSquare, ShapeSampleHold, ShapeSmoothRandom, kNumLfo2Shapes };
enum Osc2Waves : int { Osc2Off, Osc2Saw, Osc2Pulse, Osc2Triangle };

inline constexpr const char* kModSrcNames[kNumModSrc] = {"Off", "LFO 1", "LFO 2", "ENV 1", "ENV 2", "Velocity", "Mod wheel", "Aftertouch", "Key", "Random"};
inline constexpr const char* kModDstNames[kNumModDst] = {"Pitch", "Osc 2 pitch", "PWM", "Cutoff", "Resonance", "Amp", "Osc 2 level", "LFO 2 rate"};
inline constexpr const char* kLfo2ShapeNames[kNumLfo2Shapes] = {"Triangle", "Sine", "Saw up", "Saw down", "Square", "S&H", "Smooth rnd"};

constexpr int kNumParams = static_cast<int>(P::Count);

struct ParamInfo {
    const char* name;
    int steps;       // 0 = continuous 0..1, otherwise number of discrete positions
    float def;       // default (0..1 for continuous, index for discrete)
    int defaultCc;   // default MIDI CC number, -1 = none
    const char* help;
};

// Default CCs use the MIDI "sound controller" numbers where one fits
// (74 cutoff, 71 resonance, 73 attack, 72 release ...) and the undefined
// 14-31 range for the rest. Override them in cc_map.txt.
inline constexpr std::array<ParamInfo, kNumParams> kParams = {{
    {"LfoRate",    0, 0.45f, 76, "LFO rate 0.1-20 Hz"},
    {"LfoDelay",   0, 0.30f, 78, "LFO fade-in after note on, 0-3 s"},
    {"DcoRange",   3, 1.0f,  14, "Octave: 0=16' 1=8' 2=4'"},
    {"DcoLfo",     0, 0.0f,  77, "LFO to pitch (vibrato)"},
    {"DcoPwm",     0, 0.40f, 15, "Pulse width / PWM depth"},
    {"DcoPwmMode", 2, 0.0f,  16, "PWM source: 0=LFO 1=manual"},
    {"DcoPulse",   2, 0.0f,  17, "Pulse wave off/on"},
    {"DcoSaw",     2, 1.0f,  18, "Saw wave off/on"},
    {"DcoSub",     0, 0.40f, 19, "Sub oscillator level"},
    {"DcoNoise",   0, 0.0f,  20, "Noise level"},
    {"Hpf",        4, 1.0f,  21, "HPF: 0=bass boost 1=flat 2,3=thinner"},
    {"VcfFreq",    0, 0.55f, 74, "Filter cutoff"},
    {"VcfRes",     0, 0.15f, 71, "Filter resonance (self-oscillates at top)"},
    {"VcfEnvPol",  2, 0.0f,  22, "Envelope polarity: 0=normal 1=inverted"},
    {"VcfEnv",     0, 0.35f, 23, "Envelope to filter"},
    {"VcfLfo",     0, 0.0f,  24, "LFO to filter"},
    {"VcfKybd",    0, 0.50f, 25, "Keyboard tracking of filter"},
    {"VcaMode",    2, 0.0f,  26, "Amp: 0=envelope 1=gate"},
    {"VcaLevel",   0, 0.70f, 27, "Amp level"},
    {"EnvA",       0, 0.25f, 73, "Attack 1.5 ms-3 s"},
    {"EnvD",       0, 0.50f, 75, "Decay 1.5 ms-12 s"},
    {"EnvS",       0, 0.60f, 79, "Sustain level"},
    {"EnvR",       0, 0.45f, 72, "Release 1.5 ms-12 s"},
    {"Chorus",     4, 2.0f,  28, "Chorus: 0=off 1=I 2=II 3=I+II"},
    {"Analog",     0, 0.40f, 29, "Analog character: drift and voice spread (0.4 = the measured unit)"},
    {"Volume",     0, 0.80f,  7, "Master volume"},
    {"Env2A",      0, 0.10f, -1, "ENV 2 attack"},
    {"Env2D",      0, 0.50f, -1, "ENV 2 decay"},
    {"Env2S",      0, 0.50f, -1, "ENV 2 sustain"},
    {"Env2R",      0, 0.40f, -1, "ENV 2 release"},
    {"VcfEnvSrc",  2, 0.0f,  -1, "Filter envelope: 0=ENV 1 1=ENV 2"},
    {"VcaEnvSrc",  2, 0.0f,  -1, "Amp envelope (VCA in ENV mode): 0=ENV 1 1=ENV 2"},
    {"Lfo2Shape",  7, 0.0f,  -1, "LFO 2 shape"},
    {"Lfo2Rate",   0, 0.50f, -1, "LFO 2 rate 0.05-50 Hz"},
    {"Lfo2Delay",  0, 0.0f,  -1, "LFO 2 fade-in after note on"},
    {"Lfo2Mode",   3, 0.0f,  -1, "LFO 2: 0=global 1=per voice 2=per voice, restarts on each note"},
    {"Osc2Wave",   4, 0.0f,  -1, "Osc 2: 0=off 1=saw 2=pulse 3=triangle"},
    {"Osc2Octave", 5, 2.0f,  -1, "Osc 2 octave -2..+2"},
    {"Osc2Semi",  25, 12.0f, -1, "Osc 2 semitones -12..+12"},
    {"Osc2Fine",   0, 0.50f, -1, "Osc 2 fine tune ±50 cents"},
    {"Osc2Level",  0, 0.70f, -1, "Osc 2 level"},
    {"Osc2Pw",     0, 0.50f, -1, "Osc 2 pulse width"},
    {"Osc2Sync",   2, 0.0f,  -1, "Osc 2 hard sync to osc 1"},
    {"Mod1Src",  10, 0.0f, -1, "Mod slot 1: source"},
    {"Mod1Dst",   8, 3.0f, -1, "Mod slot 1: destination"},
    {"Mod1Amt",   0, 0.5f, -1, "Mod slot 1: amount (centre = none)"},
    {"Mod2Src",  10, 0.0f, -1, "Mod slot 2: source"},
    {"Mod2Dst",   8, 3.0f, -1, "Mod slot 2: destination"},
    {"Mod2Amt",   0, 0.5f, -1, "Mod slot 2: amount (centre = none)"},
    {"Mod3Src",  10, 0.0f, -1, "Mod slot 3: source"},
    {"Mod3Dst",   8, 3.0f, -1, "Mod slot 3: destination"},
    {"Mod3Amt",   0, 0.5f, -1, "Mod slot 3: amount (centre = none)"},
    {"Mod4Src",  10, 0.0f, -1, "Mod slot 4: source"},
    {"Mod4Dst",   8, 3.0f, -1, "Mod slot 4: destination"},
    {"Mod4Amt",   0, 0.5f, -1, "Mod slot 4: amount (centre = none)"},
    {"Mod5Src",  10, 0.0f, -1, "Mod slot 5: source"},
    {"Mod5Dst",   8, 3.0f, -1, "Mod slot 5: destination"},
    {"Mod5Amt",   0, 0.5f, -1, "Mod slot 5: amount (centre = none)"},
    {"Mod6Src",  10, 0.0f, -1, "Mod slot 6: source"},
    {"Mod6Dst",   8, 3.0f, -1, "Mod slot 6: destination"},
    {"Mod6Amt",   0, 0.5f, -1, "Mod slot 6: amount (centre = none)"},
    {"Mod7Src",  10, 0.0f, -1, "Mod slot 7: source"},
    {"Mod7Dst",   8, 3.0f, -1, "Mod slot 7: destination"},
    {"Mod7Amt",   0, 0.5f, -1, "Mod slot 7: amount (centre = none)"},
    {"Mod8Src",  10, 0.0f, -1, "Mod slot 8: source"},
    {"Mod8Dst",   8, 3.0f, -1, "Mod slot 8: destination"},
    {"Mod8Amt",   0, 0.5f, -1, "Mod slot 8: amount (centre = none)"},
}};

static_assert(kParams[kNumParams - 1].name != nullptr, "every parameter needs a table entry");

inline const ParamInfo& info(P p) { return kParams[static_cast<int>(p)]; }

inline int paramFromName(const char* name) {
    for (int i = 0; i < kNumParams; ++i)
        if (std::strcmp(kParams[i].name, name) == 0) return i;
    return -1;
}

} // namespace dco
