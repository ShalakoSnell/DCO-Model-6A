// SPDX-License-Identifier: GPL-3.0-or-later
// Factory patches (original sounds in the style of classic 80s DCO polysynths).
#pragma once
#include "Params.h"
#include <initializer_list>
#include <utility>

namespace dco {

struct Preset {
    const char* name;
    std::initializer_list<std::pair<P, float>> values; // anything not listed uses its default
};

inline const Preset kPresets[] = {
    {"Velvet Pad", {{P::DcoSaw, 1}, {P::DcoPulse, 1}, {P::DcoPwm, 0.55f}, {P::DcoPwmMode, 0}, {P::LfoRate, 0.35f},
                    {P::DcoSub, 0.3f}, {P::VcfFreq, 0.5f}, {P::VcfRes, 0.1f}, {P::VcfEnv, 0.2f}, {P::VcfKybd, 0.4f},
                    {P::EnvA, 0.55f}, {P::EnvD, 0.6f}, {P::EnvS, 0.8f}, {P::EnvR, 0.62f}, {P::Chorus, 2}}},
    {"Brass Stab", {{P::DcoSaw, 1}, {P::DcoSub, 0.2f}, {P::VcfFreq, 0.36f}, {P::VcfRes, 0.2f}, {P::VcfEnv, 0.55f},
                    {P::EnvA, 0.22f}, {P::EnvD, 0.45f}, {P::EnvS, 0.5f}, {P::EnvR, 0.35f}, {P::Chorus, 1}}},
    {"Deep Bass",  {{P::DcoRange, 0}, {P::DcoSaw, 1}, {P::DcoPulse, 1}, {P::DcoPwmMode, 1}, {P::DcoPwm, 0.3f},
                    {P::DcoSub, 0.7f}, {P::VcfFreq, 0.3f}, {P::VcfRes, 0.35f}, {P::VcfEnv, 0.5f}, {P::VcfKybd, 0.3f},
                    {P::EnvA, 0.0f}, {P::EnvD, 0.4f}, {P::EnvS, 0.2f}, {P::EnvR, 0.25f}, {P::VcaLevel, 0.8f},
                    {P::Chorus, 0}, {P::Hpf, 0}}},
    {"Strings",    {{P::DcoSaw, 1}, {P::DcoSub, 0.0f}, {P::Hpf, 2}, {P::VcfFreq, 0.62f}, {P::VcfRes, 0.05f},
                    {P::VcfEnv, 0.1f}, {P::EnvA, 0.5f}, {P::EnvD, 0.5f}, {P::EnvS, 0.9f}, {P::EnvR, 0.55f},
                    {P::DcoLfo, 0.12f}, {P::LfoRate, 0.5f}, {P::LfoDelay, 0.6f}, {P::Chorus, 2}}},
    {"PWM Lead",   {{P::DcoSaw, 0}, {P::DcoPulse, 1}, {P::DcoPwm, 0.7f}, {P::DcoPwmMode, 0}, {P::LfoRate, 0.55f},
                    {P::DcoLfo, 0.22f}, {P::LfoDelay, 0.55f}, {P::VcfFreq, 0.66f}, {P::VcfRes, 0.3f},
                    {P::VcfEnv, 0.15f}, {P::EnvA, 0.1f}, {P::EnvS, 0.85f}, {P::EnvR, 0.4f}, {P::Chorus, 1}}},
    {"Glass Pluck",{{P::DcoSaw, 1}, {P::DcoPulse, 1}, {P::DcoPwm, 0.2f}, {P::DcoPwmMode, 1}, {P::VcfFreq, 0.26f},
                    {P::VcfRes, 0.3f}, {P::VcfEnv, 0.6f}, {P::VcfKybd, 0.7f}, {P::EnvA, 0.0f}, {P::EnvD, 0.38f},
                    {P::EnvS, 0.0f}, {P::EnvR, 0.38f}, {P::Chorus, 2}}},
    {"Res Sweep",  {{P::DcoSaw, 1}, {P::DcoSub, 0.3f}, {P::VcfFreq, 0.45f}, {P::VcfRes, 0.85f}, {P::VcfLfo, 0.5f},
                    {P::LfoRate, 0.2f}, {P::LfoDelay, 0.0f}, {P::VcfEnv, 0.0f}, {P::EnvA, 0.2f}, {P::EnvS, 1.0f},
                    {P::EnvR, 0.5f}, {P::Chorus, 1}}},
    {"Combo Organ",{{P::DcoSaw, 0}, {P::DcoPulse, 1}, {P::DcoPwm, 0.0f}, {P::DcoPwmMode, 1}, {P::DcoSub, 0.5f},
                    {P::VcaMode, 1}, {P::VcfFreq, 0.72f}, {P::VcfEnv, 0.0f}, {P::VcfKybd, 0.6f}, {P::Hpf, 2},
                    {P::Chorus, 3}}},

    // ---- DCO Model 6A showcase patches (use the extras) ----
    {"Sync Lead A", {{P::DcoSaw, 1}, {P::VcfFreq, 0.72f}, {P::VcfRes, 0.15f}, {P::VcfEnv, 0.1f}, {P::EnvA, 0.05f},
                    {P::EnvS, 0.9f}, {P::EnvR, 0.35f}, {P::Chorus, 1},
                    {P::Osc2Wave, 1}, {P::Osc2Octave, 3}, {P::Osc2Sync, 1}, {P::Osc2Level, 0.9f},
                    {P::Env2A, 0.0f}, {P::Env2D, 0.45f}, {P::Env2S, 0.15f}, {P::Env2R, 0.3f},
                    {P::Mod1Src, SrcEnv2}, {P::Mod1Dst, DstOsc2Pitch}, {P::Mod1Amt, 0.5f + 0.5f * 14.0f / 24.0f},
                    {P::Mod2Src, SrcModWheel}, {P::Mod2Dst, DstOsc2Pitch}, {P::Mod2Amt, 0.5f + 0.5f * 12.0f / 24.0f}}},
    {"Wobble Bass A",{{P::DcoRange, 0}, {P::DcoSaw, 1}, {P::DcoSub, 0.8f}, {P::VcfFreq, 0.42f}, {P::VcfRes, 0.5f},
                    {P::VcfEnv, 0.15f}, {P::EnvA, 0.0f}, {P::EnvD, 0.4f}, {P::EnvS, 0.7f}, {P::EnvR, 0.2f},
                    {P::Chorus, 0}, {P::Hpf, 0},
                    {P::Lfo2Shape, 1}, {P::Lfo2Mode, 2}, {P::Lfo2Rate, 0.48f},
                    {P::Mod1Src, SrcLfo2}, {P::Mod1Dst, DstCutoff}, {P::Mod1Amt, 0.5f + 0.5f * 0.25f},
                    {P::Mod2Src, SrcModWheel}, {P::Mod2Dst, DstLfo2Rate}, {P::Mod2Amt, 0.5f + 0.5f * 0.5f}}},
    {"Wide Pad A",  {{P::DcoSaw, 1}, {P::DcoSub, 0.2f}, {P::VcfFreq, 0.55f}, {P::VcfRes, 0.1f}, {P::VcfEnv, 0.25f},
                    {P::EnvA, 0.0f}, {P::EnvD, 0.55f}, {P::EnvS, 0.3f}, {P::Chorus, 2},
                    {P::VcaEnvSrc, 1}, {P::Env2A, 0.6f}, {P::Env2D, 0.6f}, {P::Env2S, 0.9f}, {P::Env2R, 0.65f},
                    {P::Osc2Wave, 1}, {P::Osc2Fine, 0.62f}, {P::Osc2Level, 0.8f},
                    {P::Lfo2Shape, 6}, {P::Lfo2Mode, 1}, {P::Lfo2Rate, 0.3f},
                    {P::Mod1Src, SrcLfo2}, {P::Mod1Dst, DstOsc2Pitch}, {P::Mod1Amt, 0.5f + 0.5f * 0.15f / 24.0f},
                    {P::Mod2Src, SrcRandom}, {P::Mod2Dst, DstCutoff}, {P::Mod2Amt, 0.5f + 0.5f * 0.03f}}},
    {"Touch Keys A",{{P::VcaLevel, 0.55f}, {P::DcoSaw, 1}, {P::DcoPulse, 1}, {P::DcoPwm, 0.3f}, {P::DcoPwmMode, 1}, {P::VcfFreq, 0.42f},
                    {P::VcfRes, 0.2f}, {P::VcfEnv, 0.3f}, {P::VcfKybd, 0.6f}, {P::EnvA, 0.0f}, {P::EnvD, 0.5f},
                    {P::EnvS, 0.3f}, {P::EnvR, 0.4f}, {P::Chorus, 1},
                    {P::Mod1Src, SrcVelocity}, {P::Mod1Dst, DstCutoff}, {P::Mod1Amt, 0.5f + 0.5f * 0.25f},
                    {P::Mod2Src, SrcVelocity}, {P::Mod2Dst, DstAmp}, {P::Mod2Amt, 0.5f + 0.5f * 0.6f},
                    {P::Mod3Src, SrcAftertouch}, {P::Mod3Dst, DstPitch}, {P::Mod3Amt, 0.5f + 0.5f * 0.3f / 24.0f}}},
};

inline constexpr int kNumPresets = static_cast<int>(sizeof(kPresets) / sizeof(kPresets[0]));

} // namespace dco
