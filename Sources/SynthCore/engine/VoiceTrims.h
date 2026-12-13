// SPDX-License-Identifier: GPL-3.0-or-later
// Per-voice filter trims measured on the reference unit (measure-rig spread, 2026-12-13,
// session spread_2026-12-13_150726, analysed with tools/analyze_spread.py).
//
// Each voice of the reference hardware has its own filter chip, and they differ: cutoff by
// about 2.5 semitones between the brightest and darkest voice, with the gap changing across the
// range, and resonance by about 3 dB. VCA level, envelopes and pulse width matched to within
// 0.3 dB / 2% / 0.4%, so only the filter is trimmed.
//
// octOffset: cutoff offset in octaves at ~1.9 kHz (Voice::kTrimRefOct)
// slope:     extra octaves per octave of cutoff away from that point (scale error)
// kScale:    fractional change to resonance feedback below self-oscillation
// selfOscDb: self-oscillation level in dB (moves where the filter loop saturates)
#pragma once

namespace dco {

// Rows: octOffset, slope, kScale, selfOscDb. Trims were checked by re-rendering the same
// session through the engine and running the same analyser.
struct VoiceTrim { float octOffset, slope, kScale, selfOscDb; };

inline constexpr int kNumMeasuredVoices = 6;
inline constexpr VoiceTrim kMeasuredVoiceTrims[kNumMeasuredVoices] = {
    {+0.1198f, +0.0037f, +0.0307f, +1.33f},
    {-0.0918f, -0.0080f, +0.0114f, +1.34f},
    {+0.0559f, -0.0072f, -0.0017f, +0.68f},
    {-0.0541f, -0.0026f, -0.0028f, +0.74f},
    {-0.0080f, +0.0118f, -0.0199f, -1.04f},
    {-0.0218f, +0.0023f, -0.0177f, -3.05f},
};

} // namespace dco
