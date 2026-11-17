// SPDX-License-Identifier: GPL-3.0-or-later
#include "dcoc.h"
#include "engine/CcMap.h"
#include "engine/EventQueue.h"
#include "engine/Presets.h"
#include "engine/Synth.h"
#include <algorithm>
#include <atomic>
#include <chrono>

using namespace dco;

struct DcoEngine {
    DcoEngine(double sr, int voices, int q) : synth(static_cast<float>(sr), voices, static_cast<Quality>(std::clamp(q, 0, 2))), sampleRate(sr) {
        for (int i = 0; i < kNumParams; ++i) values[i].store(synth.param(static_cast<P>(i)));
    }
    Synth synth;
    double sampleRate;
    CcMap ccMap;
    SpscQueue<1024> uiQueue;
    SpscQueue<1024> midiQueue;
    std::atomic<float> values[kNumParams];
    std::atomic<int> activeVoices{0};
    std::atomic<float> cpu{0.0f};
    std::atomic<int> ccSeen{0};
    float cpuSmoothed = 0.0f;
};

static void applyParam(DcoEngine* e, int id, float v) {
    if (id < 0 || id >= kNumParams) return;
    e->synth.setParam(static_cast<P>(id), v);
    e->values[id].store(e->synth.param(static_cast<P>(id)), std::memory_order_relaxed);
}

static void handle(DcoEngine* e, const Event& ev) {
    Synth& s = e->synth;
    switch (ev.type) {
        case Event::NoteOn: s.noteOn(ev.a, ev.b); break;
        case Event::NoteOff: s.noteOff(ev.a); break;
        case Event::Sustain: s.sustainPedal(ev.a != 0); break;
        case Event::PitchBend: s.pitchBend(ev.a); break;
        case Event::ModWheel: s.modWheel(ev.f); break;
        case Event::Aftertouch: s.aftertouch(ev.f); break;
        case Event::Param: applyParam(e, ev.a, ev.f); break;
        case Event::ParamCc: {
            if (ev.a < 0 || ev.a >= kNumParams) break;
            s.setParamFromCc(static_cast<P>(ev.a), ev.b);
            e->values[ev.a].store(s.param(static_cast<P>(ev.a)), std::memory_order_relaxed);
            e->ccSeen.fetch_add(1, std::memory_order_relaxed);
            break;
        }
        case Event::AllNotesOff: s.allNotesOff(false); break;
        case Event::Panic: s.allNotesOff(true); break;
        case Event::Quality: s.setQuality(static_cast<Quality>(std::clamp(ev.a, 0, 2))); break;
    }
}

extern "C" {

DcoEngine* dco_create(double sampleRate, int voices, int quality) {
    return new DcoEngine(sampleRate, voices, quality);
}

void dco_destroy(DcoEngine* e) { delete e; }

void dco_render(DcoEngine* e, float* left, float* right, int n) {
    static thread_local bool denormalsOff = false;
    if (!denormalsOff) { disableDenormals(); denormalsOff = true; }

    const auto t0 = std::chrono::steady_clock::now();
    Event ev;
    while (e->uiQueue.pop(ev)) handle(e, ev);
    while (e->midiQueue.pop(ev)) handle(e, ev);

    e->synth.render(left, right, n);

    const auto t1 = std::chrono::steady_clock::now();
    const double used = std::chrono::duration<double>(t1 - t0).count();
    const double avail = static_cast<double>(n) / e->sampleRate;
    const float load = avail > 0 ? static_cast<float>(used / avail) : 0.0f;
    e->cpuSmoothed += (load - e->cpuSmoothed) * 0.05f;
    e->cpu.store(e->cpuSmoothed, std::memory_order_relaxed);
    e->activeVoices.store(e->synth.activeVoices(), std::memory_order_relaxed);
}

void dco_note_on_ui(DcoEngine* e, int note, int velocity) { e->uiQueue.push({Event::NoteOn, note, velocity}); }
void dco_note_off_ui(DcoEngine* e, int note) { e->uiQueue.push({Event::NoteOff, note, 0}); }
void dco_set_param_ui(DcoEngine* e, int param, float value) {
    Event ev{Event::Param, param, 0};
    ev.f = value;
    e->uiQueue.push(ev);
}
void dco_set_quality_ui(DcoEngine* e, int quality) { e->uiQueue.push({Event::Quality, quality, 0}); }
void dco_all_notes_off_ui(DcoEngine* e) { e->uiQueue.push({Event::Panic, 0, 0}); }

void dco_midi(DcoEngine* e, int status, int d1, int d2) {
    const int type = status & 0xF0;
    switch (type) {
        case 0x90: e->midiQueue.push({d2 > 0 ? Event::NoteOn : Event::NoteOff, d1, d2}); break;
        case 0x80: e->midiQueue.push({Event::NoteOff, d1, 0}); break;
        case 0xE0: e->midiQueue.push({Event::PitchBend, ((d2 << 7) | d1) - 8192, 0}); break;
        case 0xD0: { Event ev{Event::Aftertouch, 0, 0}; ev.f = d1 / 127.0f; e->midiQueue.push(ev); break; }
        case 0xB0:
            if (d1 == 1) { Event ev{Event::ModWheel, 0, 0}; ev.f = d2 / 127.0f; e->midiQueue.push(ev); }
            else if (d1 == 64) e->midiQueue.push({Event::Sustain, d2 >= 64 ? 1 : 0, 0});
            else if (d1 == 120) e->midiQueue.push({Event::Panic, 0, 0});
            else if (d1 == 123) e->midiQueue.push({Event::AllNotesOff, 0, 0});
            else {
                const int p = e->ccMap.paramForCc(d1);
                if (p >= 0) e->midiQueue.push({Event::ParamCc, p, d2});
            }
            break;
        default: break;
    }
}

int dco_param_count(void) { return kNumParams; }
const char* dco_param_name(int p) { return (p >= 0 && p < kNumParams) ? kParams[p].name : ""; }
const char* dco_param_help(int p) { return (p >= 0 && p < kNumParams) ? kParams[p].help : ""; }
int dco_param_steps(int p) { return (p >= 0 && p < kNumParams) ? kParams[p].steps : 0; }
float dco_param_default(int p) { return (p >= 0 && p < kNumParams) ? kParams[p].def : 0.0f; }
int dco_param_default_cc(int p) { return (p >= 0 && p < kNumParams) ? kParams[p].defaultCc : -1; }

int dco_mod_source_count(void) { return kNumModSrc; }
const char* dco_mod_source_name(int i) { return (i >= 0 && i < kNumModSrc) ? kModSrcNames[i] : ""; }
int dco_mod_dest_count(void) { return kNumModDst; }
const char* dco_mod_dest_name(int i) { return (i >= 0 && i < kNumModDst) ? kModDstNames[i] : ""; }
const char* dco_lfo2_shape_name(int i) { return (i >= 0 && i < kNumLfo2Shapes) ? kLfo2ShapeNames[i] : ""; }

int dco_preset_count(void) { return kNumPresets; }
const char* dco_preset_name(int i) { return (i >= 0 && i < kNumPresets) ? kPresets[i].name : ""; }
float dco_preset_value(int i, int p) {
    if (i < 0 || i >= kNumPresets || p < 0 || p >= kNumParams) return 0.0f;
    float v = kParams[p].def;
    for (const auto& kv : kPresets[i].values)
        if (static_cast<int>(kv.first) == p) v = kv.second;
    return v;
}

float dco_param_value(DcoEngine* e, int p) {
    return (p >= 0 && p < kNumParams) ? e->values[p].load(std::memory_order_relaxed) : 0.0f;
}
int dco_active_voices(DcoEngine* e) { return e->activeVoices.load(std::memory_order_relaxed); }
float dco_cpu_load(DcoEngine* e) { return e->cpu.load(std::memory_order_relaxed); }
int dco_midi_ccs_seen(DcoEngine* e) { return e->ccSeen.load(std::memory_order_relaxed); }

} // extern "C"
