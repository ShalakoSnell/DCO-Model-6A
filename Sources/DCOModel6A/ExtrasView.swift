// SPDX-License-Identifier: GPL-3.0-or-later
import SwiftUI

/// The EXTRAS page: osc 2, ENV 2, LFO 2 and the mod matrix. Everything here starts switched off,
/// so the CORE page on its own is the measured model.
struct ExtrasView: View {
    @ObservedObject var model: SynthModel

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            HStack(alignment: .top, spacing: 8) {
                PanelSection("OSC 2", accent: Panel.orange) {
                    StepSwitch(model: model, param: "Osc2Wave", labels: ["OFF", "SAW", "⊓", "TRI"], caption: "WAVE")
                    StepSwitch(model: model, param: "Osc2Octave", labels: ["-2", "-1", "0", "+1", "+2"], caption: "OCTAVE")
                    StepperControl(model: model, param: "Osc2Semi", caption: "SEMI", offset: 12)
                    Fader(model: model, param: "Osc2Fine", label: "FINE")
                    Fader(model: model, param: "Osc2Pw", label: "PW")
                    Fader(model: model, param: "Osc2Level", label: "LEVEL")
                    VStack(spacing: 5) {
                        VStack { OnOffSwitch(model: model, param: "Osc2Sync", label: "SYNC") }.frame(height: 166, alignment: .top)
                        Caption("SYNC")
                    }
                }
                PanelSection("ENV 2", accent: Panel.brick) {
                    Fader(model: model, param: "Env2A", label: "A")
                    Fader(model: model, param: "Env2D", label: "D")
                    Fader(model: model, param: "Env2S", label: "S")
                    Fader(model: model, param: "Env2R", label: "R")
                    StepSwitch(model: model, param: "VcfEnvSrc", labels: ["ENV1", "ENV2"], caption: "VCF ENV")
                    StepSwitch(model: model, param: "VcaEnvSrc", labels: ["ENV1", "ENV2"], caption: "VCA ENV")
                }
                PanelSection("LFO 2", accent: Panel.mustard) {
                    VStack(spacing: 5) {
                        VStack(spacing: 8) {
                            MenuParam(model: model, param: "Lfo2Shape", names: model.lfo2ShapeNames, width: 110)
                            StepSwitch(model: model, param: "Lfo2Mode", labels: ["GLOBAL", "VOICE", "V+KEY"], caption: "")
                        }
                        .frame(height: 166, alignment: .top)
                        Caption("SHAPE / MODE")
                    }
                    Fader(model: model, param: "Lfo2Rate", label: "RATE")
                    Fader(model: model, param: "Lfo2Delay", label: "DELAY")
                }
            }
            .fixedSize()

            PanelSection("MOD MATRIX", accent: Panel.steel) {
                VStack(alignment: .leading, spacing: 6) {
                    ForEach(1...8, id: \.self) { slot in
                        HStack(spacing: 10) {
                            Text("\(slot)")
                                .font(.system(size: 11, weight: .heavy, design: .monospaced))
                                .foregroundColor(Panel.label)
                                .frame(width: 14)
                            MenuParam(model: model, param: "Mod\(slot)Src", names: model.modSourceNames, width: 120)
                            Image(systemName: "arrow.right").foregroundColor(Panel.label)
                            MenuParam(model: model, param: "Mod\(slot)Dst", names: model.modDestNames, width: 130)
                            AmountSlider(model: model, param: "Mod\(slot)Amt")
                        }
                    }
                }
                .padding(.top, 2)
                Spacer(minLength: 0)
                VStack(alignment: .leading, spacing: 6) {
                    Text("How it works")
                        .font(.system(size: 11, weight: .bold)).foregroundColor(Panel.cream)
                    Text("""
                    Each slot sends a source to a destination. Amount sets how much and which way.
                    Velocity, key and LFOs swing both ways; envelopes, mod wheel and aftertouch go 0 → 1.
                    Full amount: pitch ±24 semitones, cutoff ±10 octaves, resonance ±4, PWM ±50%.
                    Random gives each note its own fixed value.
                    """)
                    .font(.system(size: 11))
                    .foregroundColor(Panel.label)
                    .fixedSize(horizontal: false, vertical: true)
                }
                .frame(width: 330)
            }
        }
    }
}
