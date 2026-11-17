// DCO Model 6A VST3 plugin: class factory.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ids.h"

#include "public.sdk/source/main/pluginfactory.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"

#define DCO6A_VERSION_STR "0.1.0"

namespace dco6a {
Steinberg::FUnknown* createProcessor(void*);
Steinberg::FUnknown* createController(void*);
}

using namespace Steinberg;

BEGIN_FACTORY_DEF("DCO Model 6A", "", "")

    DEF_CLASS2(INLINE_UID_FROM_FUID(dco6a::kProcessorUID),
               PClassInfo::kManyInstances,
               kVstAudioEffectClass,
               "DCO Model 6A",
               Vst::kDistributable,
               Vst::PlugType::kInstrumentSynth,
               DCO6A_VERSION_STR,
               kVstVersionString,
               dco6a::createProcessor)

    DEF_CLASS2(INLINE_UID_FROM_FUID(dco6a::kControllerUID),
               PClassInfo::kManyInstances,
               kVstComponentControllerClass,
               "DCO Model 6A Controller",
               0,
               "",
               DCO6A_VERSION_STR,
               kVstVersionString,
               dco6a::createController)

END_FACTORY
