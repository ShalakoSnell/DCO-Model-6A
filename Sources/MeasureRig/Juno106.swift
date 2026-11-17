// SPDX-License-Identifier: GPL-3.0-or-later
import Foundation

/// Everything the rig knows about the Juno-106's SysEx.
///   Parameter change:  F0 41 32 0n pp vv F7   (n = MIDI channel 0-15, pp = parameter, vv = 0-127)
///   Patch dump:        F0 41 30 0n pp <16 sliders> <switch 1> <switch 2> F7   (pp = patch number)
///   Manual dump:       F0 41 31 0n 00 <16 sliders> <switch 1> <switch 2> F7
/// The back-panel Function switch must be on III.
enum Juno106 {
    /// Slider parameter numbers 0x00-0x0F, in SysEx order.
    enum Slider: Int, CaseIterable {
        case lfoRate = 0, lfoDelay, dcoLfo, dcoPwm, dcoNoise, vcfFreq, vcfRes, vcfEnv, vcfLfo, vcfKybd,
             vcaLevel, envA, envD, envS, envR, dcoSub

        var label: String {
            switch self {
            case .lfoRate: return "LFO RATE"
            case .lfoDelay: return "LFO DELAY"
            case .dcoLfo: return "DCO LFO"
            case .dcoPwm: return "DCO PWM"
            case .dcoNoise: return "DCO NOISE"
            case .vcfFreq: return "VCF FREQ"
            case .vcfRes: return "VCF RES"
            case .vcfEnv: return "VCF ENV"
            case .vcfLfo: return "VCF LFO"
            case .vcfKybd: return "VCF KYBD"
            case .vcaLevel: return "VCA LEVEL"
            case .envA: return "ENV A"
            case .envD: return "ENV D"
            case .envS: return "ENV S"
            case .envR: return "ENV R"
            case .dcoSub: return "DCO SUB"
            }
        }

        var key: String { label.lowercased().replacingOccurrences(of: " ", with: "_") }

        /// Left-to-right order on the front panel (for the guided check).
        static let panelOrder: [Slider] = [.lfoRate, .lfoDelay, .dcoLfo, .dcoPwm, .dcoSub, .dcoNoise,
                                           .vcfFreq, .vcfRes, .vcfEnv, .vcfLfo, .vcfKybd, .vcaLevel,
                                           .envA, .envD, .envS, .envR]
    }

    static let switch1Param: UInt8 = 0x10
    static let switch2Param: UInt8 = 0x11

    enum Range: Int { case r16 = 0, r8, r4
        var label: String { ["16'", "8'", "4'"][rawValue] }
    }
    enum Chorus: Int { case off = 0, one, two
        var label: String { ["off", "I", "II"][rawValue] }
    }

    /// Bit layout of the two switch bytes. This is the documented layout as I understand it;
    /// `measure-rig verify` checks it against your 106 before anything relies on it.
    struct Layout {
        // Switch byte 1 (parameter 0x10)
        var range16: UInt8 = 0x01
        var range8: UInt8 = 0x02
        var range4: UInt8 = 0x04
        var pulse: UInt8 = 0x08
        var saw: UInt8 = 0x10
        var chorusOff: UInt8 = 0x20      // set = chorus off
        var chorusLevelI: UInt8 = 0x40   // set = chorus I, clear = chorus II
        // Switch byte 2 (parameter 0x11)
        var pwmManual: UInt8 = 0x01      // set = MAN, clear = LFO
        // Measured on the reference 106 (verify, 2026-11-16): VCA is bit 2, VCF ENV polarity is bit 1.
        var vcaGate: UInt8 = 0x04        // set = GATE, clear = ENV
        var envPolarity: UInt8 = 0x02    // the polarity bit
        var envInvertedWhenSet = false   // measured: switching to inverted cleared the bit (recheck confirms)
        var hpfShift: UInt8 = 3          // HPF in bits 3-4
        var hpfInverted = true           // stored as 3 - position

        func encode(_ p: Panel) -> (UInt8, UInt8) {
            var s1: UInt8 = 0
            switch p.range {
            case .r16: s1 |= range16
            case .r8: s1 |= range8
            case .r4: s1 |= range4
            }
            if p.pulse { s1 |= pulse }
            if p.saw { s1 |= saw }
            switch p.chorus {
            case .off: s1 |= chorusOff
            case .one: s1 |= chorusLevelI
            case .two: break
            }
            var s2: UInt8 = 0
            if p.pwmManual { s2 |= pwmManual }
            if p.vcaGate { s2 |= vcaGate }
            if p.envInverted == envInvertedWhenSet { s2 |= envPolarity }
            let hpfValue = UInt8(hpfInverted ? 3 - p.hpf : p.hpf) & 0x03
            s2 |= hpfValue << hpfShift
            return (s1 & 0x7F, s2 & 0x7F)
        }

        func decodeRange(_ s1: UInt8) -> Range? {
            if s1 & range16 != 0 { return .r16 }
            if s1 & range8 != 0 { return .r8 }
            if s1 & range4 != 0 { return .r4 }
            return nil
        }
        func decodePulse(_ s1: UInt8) -> Bool { s1 & pulse != 0 }
        func decodeSaw(_ s1: UInt8) -> Bool { s1 & saw != 0 }
        func decodeChorus(_ s1: UInt8) -> Chorus {
            if s1 & chorusOff != 0 { return .off }
            return s1 & chorusLevelI != 0 ? .one : .two
        }
        func decodePwmManual(_ s2: UInt8) -> Bool { s2 & pwmManual != 0 }
        func decodeVcaGate(_ s2: UInt8) -> Bool { s2 & vcaGate != 0 }
        func decodeEnvInverted(_ s2: UInt8) -> Bool { (s2 & envPolarity != 0) == envInvertedWhenSet }
        func decodeHpf(_ s2: UInt8) -> Int {
            let v = Int((s2 >> hpfShift) & 0x03)
            return hpfInverted ? 3 - v : v
        }
    }

    /// A full panel setting. Sliders use the hardware's printed 0-10 scale.
    struct Panel {
        var sliders: [Slider: Double]
        var range: Range = .r8
        var pulse = false
        var saw = true
        var chorus: Chorus = .off
        var pwmManual = true
        var vcaGate = true
        var envInverted = false
        var hpf = 1

        /// The "home" position from the recording checklist.
        static var home: Panel {
            var s: [Slider: Double] = [:]
            for slider in Slider.allCases { s[slider] = 0 }
            s[.lfoRate] = 5
            s[.vcfFreq] = 10
            s[.vcaLevel] = 5
            s[.envS] = 10
            return Panel(sliders: s)
        }

        subscript(_ s: Slider) -> Double {
            get { sliders[s] ?? 0 }
            set { sliders[s] = newValue }
        }

        static func value7(_ x: Double) -> UInt8 { UInt8(max(0, min(127, (x / 10.0 * 127.0).rounded()))) }

        /// Human-readable description, stored in the manifest next to every recording.
        func describe() -> [String: Any] {
            var d: [String: Any] = [:]
            for s in Slider.allCases { d[s.key] = self[s] }
            d["range"] = range.label
            d["pulse"] = pulse
            d["saw"] = saw
            d["chorus"] = chorus.label
            d["pwm_source"] = pwmManual ? "MAN" : "LFO"
            d["vca_mode"] = vcaGate ? "GATE" : "ENV"
            d["vcf_env_polarity"] = envInverted ? "-" : "+"
            d["hpf"] = hpf
            return d
        }
    }

    // MARK: Messages

    static func paramChange(channel: Int, param: UInt8, value: UInt8) -> [UInt8] {
        [0xF0, 0x41, 0x32, UInt8(channel & 0x0F), param & 0x7F, value & 0x7F, 0xF7]
    }

    /// All 18 messages needed to put the 106 into `panel`.
    static func messages(for panel: Panel, channel: Int, layout: Layout) -> [[UInt8]] {
        var out: [[UInt8]] = []
        for s in Slider.allCases {
            out.append(paramChange(channel: channel, param: UInt8(s.rawValue), value: Panel.value7(panel[s])))
        }
        let (s1, s2) = layout.encode(panel)
        out.append(paramChange(channel: channel, param: switch1Param, value: s1))
        out.append(paramChange(channel: channel, param: switch2Param, value: s2))
        return out
    }

    struct ParamMessage { let channel: Int; let param: UInt8; let value: UInt8 }

    static func parseParam(_ m: [UInt8]) -> ParamMessage? {
        guard m.count == 7, m[0] == 0xF0, m[1] == 0x41, m[2] == 0x32, m[6] == 0xF7 else { return nil }
        return ParamMessage(channel: Int(m[3] & 0x0F), param: m[4], value: m[5])
    }

    struct Dump { let kind: UInt8; let patch: Int; let data: [UInt8] } // data = 16 sliders + 2 switch bytes

    static func parseDump(_ m: [UInt8]) -> Dump? {
        guard m.count >= 24, m[0] == 0xF0, m[1] == 0x41, m[2] == 0x30 || m[2] == 0x31, m.last == 0xF7 else { return nil }
        return Dump(kind: m[2], patch: Int(m[4]), data: Array(m[5..<(5 + 18)]))
    }

    /// 106 patch numbering: groups A/B, banks 1-8, patches 1-8.
    static func patchLabel(_ n: Int) -> String {
        let group = n < 64 ? "A" : "B"
        return "\(group)\((n % 64) / 8 + 1)\(n % 8 + 1)"
    }

    static func hex(_ bytes: [UInt8]) -> String { bytes.map { String(format: "%02X", $0) }.joined(separator: " ") }
}
