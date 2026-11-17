// SPDX-License-Identifier: GPL-3.0-or-later
import AppKit
import SwiftUI

struct ContentView: View {
    @ObservedObject var model: SynthModel

    var body: some View {
        HStack(spacing: 0) {
            EndCap()
            VStack(alignment: .leading, spacing: 12) {
                header
                patchBar
                if model.page == 0 { panel } else { ExtrasView(model: model) }
                keyboardBar
                KeyboardView(model: model)
            }
            .padding(16)
            .background(Panel.face)
            EndCap()
        }
        .background(Panel.chassis)
        .preferredColorScheme(.dark)
    }

    // MARK: Name plate, page and engine switches, meters

    private var header: some View {
        HStack(alignment: .center, spacing: 18) {
            VStack(alignment: .leading, spacing: 4) {
                HStack(alignment: .lastTextBaseline, spacing: 8) {
                    Text("DCO")
                        .font(.system(size: 28, weight: .black))
                        .italic()
                        .tracking(3)
                        .foregroundColor(Panel.cream)
                    Text("MODEL 6A")
                        .font(.system(size: 14, weight: .semibold))
                        .tracking(5)
                        .foregroundColor(Panel.orange)
                }
                StripeBand()
                Text("6-VOICE ANALOG-MODELLED POLYSYNTH")
                    .font(.system(size: 8, weight: .bold))
                    .tracking(2.5)
                    .foregroundColor(Panel.label.opacity(0.6))
            }
            .fixedSize()

            SwitchGroup(caption: "PAGE") {
                LedButton(label: "CORE", lit: model.page == 0) { model.page = 0 }
                LedButton(label: "EXTRAS", lit: model.page == 1) { model.page = 1 }
            }
            .help("CORE: the measured panel. EXTRAS: osc 2, ENV 2, LFO 2 and the mod matrix (all off until you use them).")

            Spacer()
            Meter(label: "VOICES", value: "\(model.activeVoices)/\(model.voiceCount)")
            Meter(label: "CPU", value: String(format: "%.1f%%", model.cpu * 100))
                .help("Share of each audio buffer's time spent making sound, on this Mac")
            Meter(label: "MIDI", value: model.midiSources.isEmpty ? "none" : model.midiSources.joined(separator: ", "))

            SwitchGroup(caption: "ENGINE") {
                LedButton(label: "BASIC", lit: model.quality == 0) { model.quality = 0 }
                LedButton(label: "ECO", lit: model.quality == 1) { model.quality = 1 }
                LedButton(label: "REAL", lit: model.quality == 2) { model.quality = 2 }
            }
            .help("Basic = the original model, lightest on CPU. Eco = the model measured from the reference hardware. Real = the measured model with the least aliasing (default).")
        }
    }

    // MARK: Patches

    private var displayText: String {
        let number = model.presetIndex.map { String(format: "P%02d ", $0 + 1) } ?? "USR "
        let name = model.patchName.isEmpty ? "UNTITLED" : model.patchName
        return number + name + (model.edited ? "*" : "")
    }

    private var patchBar: some View {
        HStack(spacing: 10) {
            Text("PATCH")
                .font(.system(size: 10, weight: .heavy))
                .tracking(1.5)
                .foregroundColor(Panel.label)
            LedDisplay(text: displayText, characters: 22)
            CapButton(title: "Save…") { model.savePatchDialog() }
                .help("Save the current sound as a patch file")
            Menu {
                Section("Factory presets") {
                    ForEach(Array(model.presetNames.indices), id: \.self) { i in
                        Button(String(format: "P%02d  ", i + 1) + model.presetNames[i]) { model.loadPreset(i) }
                    }
                }
                Section("My patches") {
                    if model.userPatches.isEmpty {
                        Text("No saved patches yet")
                    } else {
                        ForEach(model.userPatches, id: \.self) { url in
                            Button(url.deletingPathExtension().lastPathComponent) { model.loadPatch(url) }
                        }
                    }
                }
                Divider()
                Button("Open patch file…") { model.loadPatchDialog() }
                Button("Show patches folder") { _ = NSWorkspace.shared.open(PatchStore.folder) }
            } label: {
                Text("LOAD")
                    .font(.system(size: 10, weight: .bold, design: .monospaced))
                    .foregroundColor(Panel.amber)
            }
            .menuStyle(.borderlessButton)
            .frame(width: 80)
            .padding(.horizontal, 6)
            .padding(.vertical, 3)
            .background(RoundedRectangle(cornerRadius: 3).fill(Panel.recess))
            .overlay(RoundedRectangle(cornerRadius: 3).stroke(Color.black, lineWidth: 1))
            .onAppear { model.refreshPatchList() }
            Spacer()
        }
    }

    // MARK: The synth panel, laid out like the hardware

    private var panel: some View {
        HStack(alignment: .top, spacing: 8) {
            PanelSection("LFO", accent: Panel.orange) {
                Fader(model: model, param: "LfoRate", label: "RATE")
                Fader(model: model, param: "LfoDelay", label: "DELAY")
            }
            PanelSection("DCO", accent: Panel.orange) {
                StepSwitch(model: model, param: "DcoRange", labels: ["16'", "8'", "4'"], caption: "RANGE")
                Fader(model: model, param: "DcoLfo", label: "LFO")
                Fader(model: model, param: "DcoPwm", label: "PWM")
                StepSwitch(model: model, param: "DcoPwmMode", labels: ["LFO", "MAN"], caption: "PWM SRC")
                VStack(spacing: 5) {
                    VStack(spacing: 8) {
                        OnOffSwitch(model: model, param: "DcoPulse", label: "⊓")
                        OnOffSwitch(model: model, param: "DcoSaw", label: "◿")
                    }
                    .frame(height: 166, alignment: .top)
                    Caption("WAVE")
                }
                Fader(model: model, param: "DcoSub", label: "SUB")
                Fader(model: model, param: "DcoNoise", label: "NOISE")
            }
            PanelSection("HPF", accent: Panel.mustard) {
                StepSwitch(model: model, param: "Hpf", labels: ["0", "1", "2", "3"], caption: "FREQ")
            }
            PanelSection("VCF", accent: Panel.mustard) {
                Fader(model: model, param: "VcfFreq", label: "FREQ")
                Fader(model: model, param: "VcfRes", label: "RES")
                StepSwitch(model: model, param: "VcfEnvPol", labels: ["+", "−"], caption: "ENV")
                Fader(model: model, param: "VcfEnv", label: "ENV")
                Fader(model: model, param: "VcfLfo", label: "LFO")
                Fader(model: model, param: "VcfKybd", label: "KYBD")
            }
            PanelSection("VCA", accent: Panel.brick) {
                StepSwitch(model: model, param: "VcaMode", labels: ["ENV", "GATE"], caption: "MODE")
                Fader(model: model, param: "VcaLevel", label: "LEVEL")
            }
            PanelSection("ENV", accent: Panel.brick) {
                Fader(model: model, param: "EnvA", label: "A")
                Fader(model: model, param: "EnvD", label: "D")
                Fader(model: model, param: "EnvS", label: "S")
                Fader(model: model, param: "EnvR", label: "R")
            }
            PanelSection("CHORUS", accent: Panel.steel) {
                ChorusButtons(model: model)
            }
            PanelSection("MASTER", accent: Panel.steel) {
                Fader(model: model, param: "Analog", label: "ANALOG")
                Fader(model: model, param: "Volume", label: "VOLUME")
            }
        }
        .fixedSize()
    }

    private var keyboardBar: some View {
        HStack(spacing: 12) {
            Text("Computer keys: A W S E D F T G Y H U J K…  play  ·  Z / X  octave (now C\(model.octave))")
                .font(.system(size: 11))
                .foregroundColor(Panel.label)
            Spacer()
            CapButton(title: "Panic", color: Panel.orange) { model.panic() }
                .help("Stop all notes")
        }
    }
}

private struct Meter: View {
    let label: String
    let value: String

    var body: some View {
        HStack(spacing: 6) {
            Text(label)
                .font(.system(size: 9, weight: .heavy))
                .tracking(1)
                .foregroundColor(Panel.label.opacity(0.75))
            Text(value)
                .font(.system(size: 11, weight: .semibold, design: .monospaced))
                .foregroundColor(Panel.amber)
                .lineLimit(1)
                .truncationMode(.tail)
                .frame(maxWidth: 200, alignment: .leading)
                .padding(.horizontal, 6)
                .padding(.vertical, 2)
                .background(RoundedRectangle(cornerRadius: 2).fill(Panel.recess))
        }
    }
}

/// A row of LED buttons with a caption underneath, for the header switches.
private struct SwitchGroup<Content: View>: View {
    let caption: String
    let content: Content

    init(caption: String, @ViewBuilder content: () -> Content) {
        self.caption = caption
        self.content = content()
    }

    var body: some View {
        VStack(spacing: 4) {
            HStack(spacing: 5) { content }
            Caption(caption)
        }
    }
}
