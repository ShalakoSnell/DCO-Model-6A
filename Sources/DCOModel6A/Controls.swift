// SPDX-License-Identifier: GPL-3.0-or-later
import SwiftUI

/// Colours for the vintage panel (metal and plastic): warm charcoal, cream caps, an 80s orange / mustard / brick / steel-blue
/// palette for the section colour codes, and red LEDs.
enum Panel {
    static let chassis = Color(red: 0.115, green: 0.105, blue: 0.098)
    static let section = Color(red: 0.175, green: 0.163, blue: 0.150)
    static let recess = Color(red: 0.075, green: 0.068, blue: 0.062)
    static let cream = Color(red: 0.914, green: 0.878, blue: 0.788)
    static let capShade = Color(red: 0.735, green: 0.690, blue: 0.590)
    static let ink = Color(red: 0.17, green: 0.14, blue: 0.12)
    static let label = Color(red: 0.85, green: 0.81, blue: 0.72)

    static let orange = Color(red: 0.89, green: 0.45, blue: 0.17)
    static let mustard = Color(red: 0.85, green: 0.64, blue: 0.23)
    static let brick = Color(red: 0.72, green: 0.24, blue: 0.17)
    static let steel = Color(red: 0.26, green: 0.45, blue: 0.58)

    static let ledOn = Color(red: 1.0, green: 0.25, blue: 0.16)
    static let ledOff = Color(red: 0.28, green: 0.07, blue: 0.06)
    static let amber = Color(red: 1.0, green: 0.68, blue: 0.22)

    /// Kept for older call sites: the main accent colour.
    static let stripe = orange

    /// The panel face: charcoal with a faint top-to-bottom sheen.
    static let face = LinearGradient(
        colors: [Color(red: 0.165, green: 0.153, blue: 0.142), chassis],
        startPoint: .top, endPoint: .bottom)
}

// MARK: Section colour code, passed down to faders and buttons

private struct SectionAccentKey: EnvironmentKey {
    static let defaultValue: Color = Panel.orange
}

extension EnvironmentValues {
    var sectionAccent: Color {
        get { self[SectionAccentKey.self] }
        set { self[SectionAccentKey.self] = newValue }
    }
}

/// Small caption under a control.
struct Caption: View {
    let text: String
    init(_ text: String) { self.text = text }

    var body: some View {
        Text(text)
            .font(.system(size: 9, weight: .bold))
            .tracking(0.8)
            .foregroundColor(Panel.label)
            .fixedSize()
    }
}

/// A titled block of controls: colour-coded tab, cream title, accent rule.
struct PanelSection<Content: View>: View {
    let title: String
    let accent: Color
    let content: Content

    init(_ title: String, accent: Color = Panel.orange, @ViewBuilder content: () -> Content) {
        self.title = title
        self.accent = accent
        self.content = content()
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 7) {
            HStack(spacing: 6) {
                RoundedRectangle(cornerRadius: 1)
                    .fill(accent)
                    .frame(width: 9, height: 9)
                Text(title)
                    .font(.system(size: 11, weight: .heavy))
                    .tracking(2.2)
                    .foregroundColor(Panel.cream)
                    .fixedSize()
                Spacer(minLength: 0)
            }
            .padding(.horizontal, 9)
            .padding(.top, 7)
            Rectangle()
                .fill(accent)
                .frame(height: 2)
                .padding(.horizontal, 9)
            HStack(alignment: .top, spacing: 8) { content }
                .padding(.horizontal, 9)
                .padding(.bottom, 9)
        }
        .background(RoundedRectangle(cornerRadius: 3).fill(Panel.section))
        .overlay(RoundedRectangle(cornerRadius: 3).stroke(Color.black.opacity(0.65), lineWidth: 1))
        .overlay(
            // a thin highlight along the top edge, like a moulded panel lip
            RoundedRectangle(cornerRadius: 3)
                .stroke(Color.white.opacity(0.05), lineWidth: 1)
                .padding(1)
        )
        .environment(\.sectionAccent, accent)
    }
}

/// Vertical slider: recessed slot, cream cap with the section's colour line.
/// Drag anywhere on it; double-click resets.
struct Fader: View {
    @ObservedObject var model: SynthModel
    let param: String
    let label: String

    @Environment(\.sectionAccent) private var accent
    private let height: CGFloat = 166 // 5 grid rows
    private let capHeight: CGFloat = 15
    @State private var dragStartValue: Float? = nil

    var body: some View {
        let id = model.id(param)
        let value = CGFloat(model.values[id])
        let travel = height - capHeight

        VStack(spacing: 5) {
            ZStack(alignment: .bottom) {
                // Scale marks
                VStack(spacing: 0) {
                    ForEach(0..<11, id: \.self) { i in
                        Rectangle()
                            .fill(Panel.cream.opacity(i % 5 == 0 ? 0.45 : 0.22))
                            .frame(width: i % 5 == 0 ? 16 : 9, height: 1)
                        if i < 10 { Spacer(minLength: 0) }
                    }
                }
                .padding(.vertical, capHeight / 2)
                .frame(height: height)

                // Slot
                RoundedRectangle(cornerRadius: 2)
                    .fill(Color.black)
                    .overlay(RoundedRectangle(cornerRadius: 2).stroke(Color.white.opacity(0.07), lineWidth: 1))
                    .frame(width: 5, height: height)

                // Cap
                ZStack {
                    RoundedRectangle(cornerRadius: 2)
                        .fill(LinearGradient(colors: [Panel.cream, Panel.capShade],
                                             startPoint: .top, endPoint: .bottom))
                    Rectangle().fill(accent).frame(height: 2)
                    RoundedRectangle(cornerRadius: 2)
                        .stroke(Color.black.opacity(0.35), lineWidth: 0.5)
                }
                .frame(width: 24, height: capHeight)
                .offset(y: -value * travel)
                .shadow(color: .black.opacity(0.6), radius: 1.5, y: 1.5)
            }
            .frame(width: 30, height: height)
            .contentShape(Rectangle())
            .gesture(
                DragGesture(minimumDistance: 0)
                    .onChanged { g in
                        // Relative drag, so grabbing the fader doesn't make it jump.
                        let start = dragStartValue ?? model.values[id]
                        if dragStartValue == nil { dragStartValue = start }
                        let delta = Float(-g.translation.height / travel)
                        model.set(id, min(1, max(0, start + delta)))
                    }
                    .onEnded { _ in dragStartValue = nil }
            )
            .simultaneousGesture(TapGesture(count: 2).onEnded { model.set(id, model.defaultValue(id)) })

            Caption(label)
        }
        .help(helpText(id))
    }

    private func helpText(_ id: Int) -> String {
        let cc = model.ccNumber(id)
        return model.help(id) + (cc >= 0 ? "  (MIDI CC \(cc))" : "")
    }
}

/// Press feedback for the square cap buttons: the cap sinks a pixel and darkens a little.
struct CapPressStyle: ButtonStyle {
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .offset(y: configuration.isPressed ? 1 : 0)
            .brightness(configuration.isPressed ? -0.08 : 0)
    }
}

/// The square cap itself, shared by LED buttons and plain cap buttons.
struct ButtonCap: View {
    let label: String
    let color: Color
    var minWidth: CGFloat = 28

    var body: some View {
        Text(label)
            .font(.system(size: 9, weight: .heavy))
            .tracking(0.5)
            .foregroundColor(Panel.ink)
            .lineLimit(1)
            .fixedSize()
            .frame(minWidth: minWidth, minHeight: 17)
            .padding(.horizontal, 4)
            .background(
                RoundedRectangle(cornerRadius: 2)
                    .fill(LinearGradient(colors: [color, color.opacity(0.78)], startPoint: .top, endPoint: .bottom))
            )
            .overlay(
                // shadow line along the bottom of the cap
                VStack {
                    Spacer()
                    Rectangle().fill(Color.black.opacity(0.28)).frame(height: 2)
                }
                .clipShape(RoundedRectangle(cornerRadius: 2))
            )
            .shadow(color: .black.opacity(0.55), radius: 1, y: 1)
    }
}

/// A square cap button with a red LED above it, as used for every switch on the panel.
struct LedButton: View {
    let label: String
    let lit: Bool
    let cap: Color?
    let action: () -> Void

    init(label: String, lit: Bool, cap: Color? = nil, action: @escaping () -> Void) {
        self.label = label
        self.lit = lit
        self.cap = cap
        self.action = action
    }

    var body: some View {
        Button(action: action) {
            VStack(spacing: 3) {
                Circle()
                    .fill(lit ? Panel.ledOn : Panel.ledOff)
                    .overlay(Circle().stroke(Color.black.opacity(0.6), lineWidth: 0.5))
                    .frame(width: 6, height: 6)
                    .shadow(color: lit ? Panel.ledOn : .clear, radius: 3)
                ButtonCap(label: label, color: cap ?? Panel.cream)
            }
        }
        .buttonStyle(CapPressStyle())
    }
}

/// A cap button without an LED, for one-shot actions (Save, Load, Panic).
struct CapButton: View {
    let title: String
    var color: Color = Panel.cream
    let action: () -> Void

    var body: some View {
        Button(action: action) { ButtonCap(label: title.uppercased(), color: color, minWidth: 44) }
            .buttonStyle(CapPressStyle())
    }
}

/// Red LED read-out with faint unlit segments behind the characters.
struct LedDisplay: View {
    let text: String
    var characters: Int = 16
    var size: CGFloat = 16
    var color: Color = Panel.ledOn

    var body: some View {
        let shown = String(text.uppercased().prefix(characters))
        let padded = shown + String(repeating: " ", count: max(0, characters - shown.count))
        ZStack(alignment: .leading) {
            Text(String(repeating: "8", count: characters))
                .foregroundColor(color.opacity(0.07))
            Text(padded)
                .foregroundColor(color)
                .shadow(color: color.opacity(0.7), radius: 3)
        }
        .font(.system(size: size, weight: .bold, design: .monospaced))
        .lineLimit(1)
        .fixedSize()
        .padding(.horizontal, 9)
        .padding(.vertical, 4)
        .background(RoundedRectangle(cornerRadius: 3).fill(Color(red: 0.07, green: 0.015, blue: 0.012)))
        .overlay(RoundedRectangle(cornerRadius: 3).stroke(Color.black, lineWidth: 2))
        .overlay(RoundedRectangle(cornerRadius: 3).stroke(Color.white.opacity(0.06), lineWidth: 1).padding(-1))
    }
}

/// A column of LED buttons choosing one position of a switch parameter.
struct StepSwitch: View {
    @ObservedObject var model: SynthModel
    let param: String
    let labels: [String]
    let caption: String

    var body: some View {
        let id = model.id(param)
        let current = Int(model.values[id].rounded())
        VStack(spacing: 5) {
            VStack(spacing: 8) {
                ForEach(Array(labels.indices), id: \.self) { i in
                    LedButton(label: labels[i], lit: current == i) { model.set(id, Float(i)) }
                }
            }
            .frame(height: 166, alignment: .top)
            if !caption.isEmpty { Caption(caption) }
        }
        .help(model.help(id) + (model.ccNumber(id) >= 0 ? "  (MIDI CC \(model.ccNumber(id)))" : ""))
    }
}

/// On/off switch parameter as a single LED button.
struct OnOffSwitch: View {
    @ObservedObject var model: SynthModel
    let param: String
    let label: String

    var body: some View {
        let id = model.id(param)
        let on = model.values[id] >= 0.5
        LedButton(label: label, lit: on) { model.set(id, on ? 0 : 1) }
            .help(model.help(id) + "  (MIDI CC \(model.ccNumber(id)))")
    }
}

/// The two chorus buttons, I and II. Both together = I+II.
struct ChorusButtons: View {
    @ObservedObject var model: SynthModel
    @Environment(\.sectionAccent) private var accent

    var body: some View {
        let id = model.id("Chorus")
        let mode = Int(model.values[id].rounded()) // 0 off, 1 I, 2 II, 3 I+II
        let one = mode == 1 || mode == 3
        let two = mode == 2 || mode == 3
        VStack(spacing: 5) {
            VStack(spacing: 8) {
                LedButton(label: "I", lit: one, cap: Panel.orange) {
                    model.set(id, Float(chorusMode(one: !one, two: two)))
                }
                LedButton(label: "II", lit: two, cap: Panel.orange) {
                    model.set(id, Float(chorusMode(one: one, two: !two)))
                }
            }
            .frame(height: 166, alignment: .top)
            Caption("CHORUS")
        }
        .help("Chorus: I, II, or both for the fast I+II mode  (MIDI CC \(model.ccNumber(id)))")
    }

    private func chorusMode(one: Bool, two: Bool) -> Int {
        switch (one, two) {
        case (false, false): return 0
        case (true, false): return 1
        case (false, true): return 2
        case (true, true): return 3
        }
    }
}

/// − value + control for a switch parameter with many positions (e.g. osc 2 semitones).
struct StepperControl: View {
    @ObservedObject var model: SynthModel
    let param: String
    let caption: String
    let offset: Int          // displayed value = index - offset

    var body: some View {
        let id = model.id(param)
        let steps = model.steps(id)
        let index = Int(model.values[id].rounded())
        VStack(spacing: 5) {
            VStack(spacing: 8) {
                LedButton(label: "+", lit: false) { model.set(id, Float(min(steps - 1, index + 1))) }
                LedDisplay(text: String(format: "%+d", index - offset), characters: 3, size: 13)
                    .onTapGesture(count: 2) { model.set(id, model.defaultValue(id)) }
                LedButton(label: "−", lit: false) { model.set(id, Float(max(0, index - 1))) }
            }
            .frame(height: 166, alignment: .top)
            Caption(caption)
        }
        .help(model.help(id) + "  (double-click the number to reset)")
    }
}

/// Drop-down menu for a switch parameter, labelled from a list of names.
struct MenuParam: View {
    @ObservedObject var model: SynthModel
    let param: String
    let names: [String]
    var width: CGFloat = 120

    var body: some View {
        let id = model.id(param)
        let index = Int(model.values[id].rounded())
        Menu {
            ForEach(Array(names.indices), id: \.self) { i in
                Button(names[i]) { model.set(id, Float(i)) }
            }
        } label: {
            Text(index < names.count ? names[index].uppercased() : "?")
                .font(.system(size: 10, weight: .bold, design: .monospaced))
                .foregroundColor(Panel.amber)
                .frame(width: width - 24, alignment: .leading)
        }
        .menuStyle(.borderlessButton)
        .frame(width: width)
        .padding(.horizontal, 6)
        .padding(.vertical, 3)
        .background(RoundedRectangle(cornerRadius: 3).fill(Panel.recess))
        .overlay(RoundedRectangle(cornerRadius: 3).stroke(Color.black, lineWidth: 1))
        .help(model.help(id))
    }
}

/// Horizontal bipolar amount slider (centre = 0), for the mod matrix.
struct AmountSlider: View {
    @ObservedObject var model: SynthModel
    let param: String
    @Environment(\.sectionAccent) private var accent

    var body: some View {
        let id = model.id(param)
        let binding = Binding<Double>(
            get: { Double(model.values[id]) * 2 - 1 },
            set: { model.set(id, Float(($0 + 1) / 2)) })
        HStack(spacing: 6) {
            Slider(value: binding, in: -1...1)
                .tint(accent)
                .frame(width: 200)
            Text(String(format: "%+4.0f%%", (Double(model.values[id]) * 2 - 1) * 100))
                .font(.system(size: 11, weight: .semibold, design: .monospaced))
                .foregroundColor(Panel.amber)
                .frame(width: 50, alignment: .trailing)
            CapButton(title: "0") { model.set(id, 0.5) }
                .help("Set the amount to zero")
        }
    }
}

// MARK: Cabinet pieces

/// Moulded black plastic end cap, with a soft highlight on the rounded outer edge.
struct EndCap: View {
    var body: some View {
        ZStack {
            LinearGradient(
                colors: [Color(white: 0.05), Color(white: 0.16), Color(white: 0.10), Color(white: 0.04)],
                startPoint: .leading, endPoint: .trailing)
            // fine moulding texture: a few faint vertical ridges
            HStack(spacing: 3) {
                ForEach(0..<5, id: \.self) { _ in
                    Rectangle().fill(Color.white.opacity(0.025)).frame(width: 1)
                }
            }
        }
        .frame(width: 20)
        .overlay(Rectangle().fill(Color.black).frame(width: 1), alignment: .trailing)
        .overlay(Rectangle().fill(Color.black).frame(width: 1), alignment: .leading)
    }
}

/// Three thin racing stripes under the name.
struct StripeBand: View {
    var width: CGFloat = 170

    var body: some View {
        VStack(spacing: 2) {
            Rectangle().fill(Panel.orange).frame(height: 3)
            Rectangle().fill(Panel.mustard).frame(height: 3)
            Rectangle().fill(Panel.brick).frame(height: 3)
        }
        .frame(width: width)
    }
}
