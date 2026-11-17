// DCO Model 6A VST3 plugin: audio processor. Wraps dco::Synth directly (no queues needed:
// the host hands us notes and parameter changes on the audio thread).
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ids.h"
#include "state.h"
#include "engine/Synth.h"

#include "public.sdk/source/vst/vstaudioeffect.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <memory>

using namespace Steinberg;

namespace dco6a {

class Processor : public Vst::AudioEffect {
public:
    Processor() {
        setControllerClass(kControllerUID);
        for (int i = 0; i < dco::kNumParams; ++i) norm_[i] = defaultNormalized(i);
    }

    static FUnknown* createInstance(void*) { return static_cast<Vst::IAudioProcessor*>(new Processor); }

    tresult PLUGIN_API initialize(FUnknown* context) override {
        const tresult r = AudioEffect::initialize(context);
        if (r != kResultOk) return r;
        addAudioOutput(STR16("Stereo Out"), Vst::SpeakerArr::kStereo);
        addEventInput(STR16("MIDI In"), 1);
        return kResultOk;
    }

    tresult PLUGIN_API setBusArrangements(Vst::SpeakerArrangement* inputs, int32 numIns,
                                          Vst::SpeakerArrangement* outputs, int32 numOuts) override {
        if (numIns == 0 && numOuts == 1 && outputs[0] == Vst::SpeakerArr::kStereo)
            return AudioEffect::setBusArrangements(inputs, numIns, outputs, numOuts);
        return kResultFalse;
    }

    tresult PLUGIN_API canProcessSampleSize(int32 size) override {
        return size == Vst::kSample32 ? kResultTrue : kResultFalse;
    }

    tresult PLUGIN_API setActive(TBool state) override {
        if (state) {
            // Allocation happens here, never on the audio thread.
            synth_ = std::make_unique<dco::Synth>(static_cast<float>(processSetup.sampleRate), kVoices,
                                                  static_cast<dco::Quality>(qualityIndex()));
            for (int i = 0; i < dco::kNumParams; ++i) applyEngineParam(i);
        } else {
            synth_.reset();
        }
        return AudioEffect::setActive(state);
    }

    tresult PLUGIN_API process(Vst::ProcessData& data) override {
        // 1. Parameter changes: the last value in each queue (block-accurate; the engine smooths).
        if (Vst::IParameterChanges* changes = data.inputParameterChanges) {
            const int32 n = changes->getParameterCount();
            for (int32 i = 0; i < n; ++i) {
                Vst::IParamValueQueue* q = changes->getParameterData(i);
                if (!q || q->getPointCount() <= 0) continue;
                int32 offset = 0;
                Vst::ParamValue value = 0;
                if (q->getPoint(q->getPointCount() - 1, offset, value) == kResultTrue)
                    setNormalized(q->getParameterId(), value);
            }
        }

        if (!synth_ || data.numOutputs < 1 || data.numSamples <= 0) return kResultOk;
        float* L = data.outputs[0].channelBuffers32[0];
        float* R = data.outputs[0].channelBuffers32[1];
        data.outputs[0].silenceFlags = 0;

        // 2. Notes, sample-accurate: render up to each event, then apply it.
        Vst::IEventList* events = data.inputEvents;
        const int32 numEvents = events ? events->getEventCount() : 0;
        int32 pos = 0;
        for (int32 i = 0; i < numEvents; ++i) {
            Vst::Event e{};
            if (events->getEvent(i, e) != kResultOk) continue;
            const int32 at = std::clamp<int32>(e.sampleOffset, pos, data.numSamples);
            if (at > pos) {
                synth_->render(L + pos, R + pos, at - pos);
                pos = at;
            }
            handleEvent(e);
        }
        if (pos < data.numSamples) synth_->render(L + pos, R + pos, data.numSamples - pos);
        return kResultOk;
    }

    tresult PLUGIN_API setState(IBStream* state) override {
        const bool ok = readState(state, [this](const std::string& name, double value) {
            if (name == "Quality") {
                qualityNorm_ = value;
                return;
            }
            const int i = dco::paramFromName(name.c_str());
            if (i >= 0) {
                norm_[i] = std::clamp(value, 0.0, 1.0);
                if (synth_) applyEngineParam(i);
            }
        });
        return ok ? kResultOk : kResultFalse;
    }

    tresult PLUGIN_API getState(IBStream* state) override {
        const int32 count = dco::kNumParams + 1;
        const bool ok = writeState(
            state, count,
            [](int32 i) { return i < dco::kNumParams ? dco::kParams[i].name : "Quality"; },
            [this](int32 i) { return i < dco::kNumParams ? norm_[i] : qualityNorm_; });
        return ok ? kResultOk : kResultFalse;
    }

private:
    static double defaultNormalized(int i) {
        const auto& p = dco::kParams[i];
        return p.steps > 1 ? p.def / double(p.steps - 1) : p.def;
    }

    int qualityIndex() const { return static_cast<int>(std::lround(qualityNorm_ * 2.0)); }

    void applyEngineParam(int i) {
        const auto& p = dco::kParams[i];
        const float value = p.steps > 1 ? float(std::lround(norm_[i] * (p.steps - 1))) : float(norm_[i]);
        synth_->setParam(static_cast<dco::P>(i), value);
    }

    void setNormalized(Vst::ParamID id, double value) {
        if (id < static_cast<Vst::ParamID>(dco::kNumParams)) {
            norm_[id] = value;
            if (synth_) applyEngineParam(static_cast<int>(id));
            return;
        }
        switch (id) {
            case kParamQuality: {
                const int before = qualityIndex();
                qualityNorm_ = value;
                // Rare (a user choice, not a modulation). Switching silences sounding notes.
                if (synth_ && qualityIndex() != before)
                    synth_->setQuality(static_cast<dco::Quality>(qualityIndex()));
                break;
            }
            case kParamModWheel: if (synth_) synth_->modWheel(float(value)); break;
            case kParamAftertouch: if (synth_) synth_->aftertouch(float(value)); break;
            case kParamSustain: if (synth_) synth_->sustainPedal(value >= 0.5); break;
            case kParamPitchBend:
                if (synth_) synth_->pitchBend(std::clamp(int(std::lround(value * 16383.0)) - 8192, -8192, 8191));
                break;
            default: break;
        }
    }

    void handleEvent(const Vst::Event& e) {
        switch (e.type) {
            case Vst::Event::kNoteOnEvent: {
                const int velocity = std::clamp(int(std::lround(e.noteOn.velocity * 127.0f)), 1, 127);
                synth_->noteOn(e.noteOn.pitch, velocity);
                break;
            }
            case Vst::Event::kNoteOffEvent:
                synth_->noteOff(e.noteOff.pitch);
                break;
            default:
                break;
        }
    }

    std::unique_ptr<dco::Synth> synth_;
    std::array<double, dco::kNumParams> norm_{};
    double qualityNorm_ = 1.0; // Real
};

FUnknown* createProcessor(void*) { return Processor::createInstance(nullptr); }

} // namespace dco6a
