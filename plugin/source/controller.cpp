// DCO Model 6A VST3 plugin: edit controller. Publishes the parameters, opens the
// editor (the vintage panel), maps MIDI controllers to parameters, and mirrors the processor state.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "editor.h"
#include "ids.h"
#include "state.h"
#include "engine/Params.h"

#include "public.sdk/source/vst/vsteditcontroller.h"
#include "public.sdk/source/vst/utility/stringconvert.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

using namespace Steinberg;

namespace dco6a {

namespace {

std::u16string u16(const std::string& s) { return Vst::StringConvert::convert(s); }

// "VcfFreq" -> "VCF Freq", "Mod3Amt" -> "Mod 3 Amt", "Osc2Pw" -> "Osc 2 PW".
std::string displayName(const std::string& name) {
    std::vector<std::string> words;
    std::string word;
    for (size_t i = 0; i < name.size(); ++i) {
        const char c = name[i];
        const bool boundary = i > 0 && (std::isupper(static_cast<unsigned char>(c)) ||
                                        (std::isdigit(static_cast<unsigned char>(c)) &&
                                         !std::isdigit(static_cast<unsigned char>(name[i - 1]))));
        if (boundary && !word.empty()) { words.push_back(word); word.clear(); }
        word += c;
    }
    if (!word.empty()) words.push_back(word);
    static const char* acronyms[] = {"Lfo", "Dco", "Vcf", "Vca", "Env", "Hpf", "Pwm", "Pw", "Res"};
    std::string out;
    for (auto w : words) {
        for (const char* a : acronyms)
            if (w == a) { std::transform(w.begin(), w.end(), w.begin(), ::toupper); break; }
        if (w == "Kybd") w = "Key Track";
        if (w == "Src") w = "Source";
        if (w == "Dst") w = "Dest";
        if (w == "Amt") w = "Amount";
        if (!out.empty()) out += ' ';
        out += w;
    }
    return out;
}

// Labels for switch parameters. Empty = show the plain index.
std::vector<std::string> switchLabels(const std::string& name, int steps) {
    auto range = [](int from, int count) {
        std::vector<std::string> v;
        for (int i = 0; i < count; ++i) {
            const int n = from + i;
            v.push_back(n > 0 ? "+" + std::to_string(n) : std::to_string(n));
        }
        return v;
    };
    std::vector<std::string> labels;
    if (name == "DcoRange") labels = {"16'", "8'", "4'"};
    else if (name == "DcoPwmMode") labels = {"LFO", "Manual"};
    else if (name == "DcoPulse" || name == "DcoSaw" || name == "Osc2Sync") labels = {"Off", "On"};
    else if (name == "Hpf") labels = {"0", "1", "2", "3"};
    else if (name == "VcfEnvPol") labels = {"+", "-"};
    else if (name == "VcaMode") labels = {"ENV", "Gate"};
    else if (name == "Chorus") labels = {"Off", "I", "II", "I+II"};
    else if (name == "VcfEnvSrc" || name == "VcaEnvSrc") labels = {"ENV 1", "ENV 2"};
    else if (name == "Lfo2Mode") labels = {"Global", "Per voice", "Per voice + key"};
    else if (name == "Lfo2Shape") labels.assign(std::begin(dco::kLfo2ShapeNames), std::end(dco::kLfo2ShapeNames));
    else if (name == "Osc2Wave") labels = {"Off", "Saw", "Pulse", "Triangle"};
    else if (name == "Osc2Octave") labels = range(-2, 5);
    else if (name == "Osc2Semi") labels = range(-12, 25);
    else if (name.rfind("Mod", 0) == 0 && name.size() > 3 && name.compare(name.size() - 3, 3, "Src") == 0)
        labels.assign(std::begin(dco::kModSrcNames), std::end(dco::kModSrcNames));
    else if (name.rfind("Mod", 0) == 0 && name.size() > 3 && name.compare(name.size() - 3, 3, "Dst") == 0)
        labels.assign(std::begin(dco::kModDstNames), std::end(dco::kModDstNames));
    if (static_cast<int>(labels.size()) != steps) labels.clear(); // safety: never mislabel
    return labels;
}

} // namespace

class Controller : public Vst::EditController, public Vst::IMidiMapping {
public:
    static FUnknown* createInstance(void*) { return static_cast<Vst::IEditController*>(new Controller); }

    tresult PLUGIN_API initialize(FUnknown* context) override {
        const tresult r = EditController::initialize(context);
        if (r != kResultOk) return r;

        for (int i = 0; i < dco::kNumParams; ++i) {
            const auto& p = dco::kParams[i];
            const std::u16string title = u16(displayName(p.name));
            const auto id = static_cast<Vst::ParamID>(i);
            const int32 flags = Vst::ParameterInfo::kCanAutomate;

            if (p.steps > 1) {
                const auto labels = switchLabels(p.name, p.steps);
                if (!labels.empty()) {
                    auto* list = new Vst::StringListParameter(title.c_str(), id, nullptr,
                                                              flags | Vst::ParameterInfo::kIsList);
                    for (const auto& l : labels) list->appendString(u16(l).c_str());
                    list->setNormalized(list->toNormalized(p.def));
                    list->getInfo().defaultNormalizedValue = list->getNormalized();
                    parameters.addParameter(list);
                } else {
                    auto* range = new Vst::RangeParameter(title.c_str(), id, nullptr, 0, p.steps - 1, p.def,
                                                          p.steps - 1, flags);
                    parameters.addParameter(range);
                }
            } else {
                parameters.addParameter(title.c_str(), nullptr, 0, p.def, flags, id);
            }
        }

        auto* quality = new Vst::StringListParameter(STR16("Engine"), kParamQuality, nullptr,
                                                     Vst::ParameterInfo::kIsList);
        quality->appendString(STR16("Basic"));
        quality->appendString(STR16("Eco"));
        quality->appendString(STR16("Real"));
        quality->setNormalized(1.0);
        quality->getInfo().defaultNormalizedValue = 1.0;
        parameters.addParameter(quality);

        // Hidden performance controllers, reached through MIDI mapping only.
        const int32 hidden = Vst::ParameterInfo::kCanAutomate | Vst::ParameterInfo::kIsHidden;
        parameters.addParameter(STR16("Mod Wheel"), nullptr, 0, 0.0, hidden, kParamModWheel);
        parameters.addParameter(STR16("Pitch Bend"), nullptr, 0, 0.5, hidden, kParamPitchBend);
        parameters.addParameter(STR16("Aftertouch"), nullptr, 0, 0.0, hidden, kParamAftertouch);
        parameters.addParameter(STR16("Sustain"), nullptr, 1, 0.0, hidden, kParamSustain);
        return kResultOk;
    }

    // Keep the host's view of the parameters in step with the processor's saved state.
    tresult PLUGIN_API setComponentState(IBStream* state) override {
        if (!state) return kResultFalse;
        const bool ok = readState(state, [this](const std::string& name, double value) {
            if (name == "Quality") {
                setParamNormalized(kParamQuality, value);
                return;
            }
            const int i = dco::paramFromName(name.c_str());
            if (i >= 0) setParamNormalized(static_cast<Vst::ParamID>(i), value);
        });
        return ok ? kResultOk : kResultFalse;
    }

    // The vintage panel.
    IPlugView* PLUGIN_API createView(FIDString name) override {
        if (FIDStringsEqual(name, Vst::ViewType::kEditor)) return new Editor(this, &uiZoom_);
        return nullptr;
    }

    // IMidiMapping: which parameter each incoming MIDI controller drives.
    tresult PLUGIN_API getMidiControllerAssignment(int32 busIndex, int16 /*channel*/,
                                                   Vst::CtrlNumber cc, Vst::ParamID& id) override {
        if (busIndex != 0) return kResultFalse;
        switch (cc) {
            case Vst::kCtrlModWheel: id = kParamModWheel; return kResultTrue;
            case Vst::kPitchBend: id = kParamPitchBend; return kResultTrue;
            case Vst::kAfterTouch: id = kParamAftertouch; return kResultTrue;
            case Vst::kCtrlSustainOnOff: id = kParamSustain; return kResultTrue;
            default: break;
        }
        for (int i = 0; i < dco::kNumParams; ++i) {
            if (dco::kParams[i].defaultCc == cc) {
                id = static_cast<Vst::ParamID>(i);
                return kResultTrue;
            }
        }
        return kResultFalse;
    }

    // Controller-only state: the panel size, saved with the project.
    tresult PLUGIN_API setState(IBStream* state) override {
        IBStreamer s(state);
        double zoom = 1.0;
        if (s.readDouble(zoom) && zoom >= 1.0 && zoom <= 2.0) uiZoom_ = zoom;
        return kResultOk;
    }
    tresult PLUGIN_API getState(IBStream* state) override {
        IBStreamer s(state);
        return s.writeDouble(uiZoom_) ? kResultOk : kResultFalse;
    }

    OBJ_METHODS(Controller, EditController)
    DEFINE_INTERFACES
        DEF_INTERFACE(Vst::IMidiMapping)
    END_DEFINE_INTERFACES(EditController)
    REFCOUNT_METHODS(EditController)

private:
    double uiZoom_ = 1.0;
};

FUnknown* createController(void*) { return Controller::createInstance(nullptr); }

} // namespace dco6a
