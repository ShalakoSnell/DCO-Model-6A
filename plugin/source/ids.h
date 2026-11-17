// DCO Model 6A VST3 plugin: class IDs and parameter IDs.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace dco6a {

// Unique IDs for this plugin. Never change them once released, or hosts lose saved projects.
static const Steinberg::FUID kProcessorUID(0x6A0D3C01, 0x4D6F6465, 0x6C364100, 0x5052434F);
static const Steinberg::FUID kControllerUID(0x6A0D3C02, 0x4D6F6465, 0x6C364100, 0x4354524C);

// Parameter IDs. 0 .. dco_param_count()-1 are the engine parameters, in engine order.
enum : Steinberg::Vst::ParamID {
    kParamQuality = 1000,   // Basic / Eco / Real
    // Hidden parameters that carry MIDI performance controllers (VST3 has no raw CC input).
    kParamModWheel = 2000,
    kParamPitchBend = 2001,
    kParamAftertouch = 2002,
    kParamSustain = 2003,
};

constexpr int kVoices = 6;

} // namespace dco6a
