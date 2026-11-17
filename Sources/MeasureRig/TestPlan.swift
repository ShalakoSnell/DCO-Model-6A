// SPDX-License-Identifier: GPL-3.0-or-later
import Foundation

/// One recording: a panel setting, some timed events, and a fixed length.
struct RigTest {
    enum Event {
        case noteOn(Int)
        case noteOff(Int)
        case slider(Juno106.Slider, Double) // move a slider (0-10 scale) during the recording
    }

    let name: String
    let group: String
    let panel: Juno106.Panel
    let events: [(Double, Event)] // (seconds after recording start + preroll, event)
    let length: Double
    let notes: String
}

enum TestPlan {
    typealias Panel = Juno106.Panel
    typealias S = Juno106.Slider

    static let C1 = 24, C2 = 36, C3 = 48, C4 = 60, C5 = 72, C6 = 84

    /// Recording starts `preroll` seconds before the first event.
    static let preroll = 0.3

    private static func hold(_ note: Int, for seconds: Double, at start: Double = 0) -> [(Double, RigTest.Event)] {
        [(start, .noteOn(note)), (start + seconds, .noteOff(note))]
    }

    private static func noteName(_ n: Int) -> String {
        let names = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
        return "\(names[n % 12])\(n / 12 - 1)"
    }

    private static func fmt(_ x: Double) -> String { x == x.rounded() ? String(Int(x)) : String(format: "%.1f", x) }

    static func all() -> [RigTest] {
        var t: [RigTest] = []
        let home = Panel.home

        // 1. Filter: cutoff x resonance on a saw at C2
        for cut in [2.0, 4, 6, 8] {
            for res in [0.0, 3, 6, 8, 10] {
                var p = home
                p[.vcfFreq] = cut
                p[.vcfRes] = res
                t.append(RigTest(name: "filter_cut\(fmt(cut))_res\(fmt(res))_C2", group: "filter", panel: p,
                                 events: hold(C2, for: 3), length: 3.6, notes: "Saw C2"))
            }
        }

        // 1b. Self-oscillation pitch tracking: no oscillators, resonance 10, kybd 10
        for note in [C1, C2, C3, C4, C5, C6] {
            var p = home
            p.saw = false
            p[.vcfRes] = 10
            p[.vcfKybd] = 10
            p[.vcfFreq] = 5
            t.append(RigTest(name: "selfosc_kybd10_\(noteName(note))", group: "filter", panel: p,
                             events: hold(note, for: 2), length: 2.6, notes: "Self-oscillation, keyboard tracking"))
        }

        // 1c. Self-oscillation vs cutoff slider, no tracking
        for cut in stride(from: 0.0, through: 10, by: 1) {
            var p = home
            p.saw = false
            p[.vcfRes] = 10
            p[.vcfFreq] = cut
            t.append(RigTest(name: "selfosc_cut\(fmt(cut))", group: "filter", panel: p,
                             events: hold(C3, for: 2), length: 2.6, notes: "Self-oscillation vs cutoff"))
        }

        // 1d. Slow cutoff sweep with resonance 7
        do {
            var p = home
            p[.vcfRes] = 7
            p[.vcfFreq] = 0
            var events = hold(C2, for: 11)
            for i in 0...200 { events.append((0.5 + Double(i) * 0.05, .slider(.vcfFreq, Double(i) / 20.0))) }
            t.append(RigTest(name: "filter_sweep_res7_C2", group: "filter", panel: p,
                             events: events, length: 11.6, notes: "Cutoff 0 to 10 over 10 s"))
        }

        // 2. Chorus: sub oscillator only at C3, then the chorus noise floor
        for chorus in [Juno106.Chorus.off, .one, .two] {
            var p = home
            p.saw = false
            p[.dcoSub] = 10
            p.chorus = chorus
            t.append(RigTest(name: "chorus_\(chorus.label)_sub_C3", group: "chorus", panel: p,
                             events: hold(C3, for: 10), length: 10.5, notes: "Stereo"))
        }
        for chorus in [Juno106.Chorus.off, .one, .two] {
            var p = home
            p.chorus = chorus
            t.append(RigTest(name: "noisefloor_chorus_\(chorus.label)", group: "chorus", panel: p,
                             events: [], length: 10, notes: "No note: hiss and noise floor"))
        }

        // 3. Oscillators with the filter open
        for note in [C1, C3, C5] {
            let n = noteName(note)
            let saw = home
            t.append(RigTest(name: "osc_saw_\(n)", group: "osc", panel: saw, events: hold(note, for: 2), length: 2.6, notes: ""))
            for pwm in [0.0, 5, 10] {
                var p = home
                p.saw = false
                p.pulse = true
                p[.dcoPwm] = pwm
                t.append(RigTest(name: "osc_pulse_pwm\(fmt(pwm))_\(n)", group: "osc", panel: p,
                                 events: hold(note, for: 2), length: 2.6, notes: "PWM source MAN"))
            }
            var sub = home
            sub.saw = false
            sub[.dcoSub] = 10
            t.append(RigTest(name: "osc_sub_\(n)", group: "osc", panel: sub, events: hold(note, for: 2), length: 2.6, notes: ""))
            var noise = home
            noise.saw = false
            noise[.dcoNoise] = 10
            t.append(RigTest(name: "osc_noise_\(n)", group: "osc", panel: noise, events: hold(note, for: 2), length: 2.6, notes: ""))
        }
        do {
            var p = home
            p.pulse = true
            p[.dcoSub] = 10
            t.append(RigTest(name: "osc_mix_saw_pulse_sub_C3", group: "osc", panel: p,
                             events: hold(C3, for: 2), length: 2.6, notes: "Relative levels"))
        }
        for range in [Juno106.Range.r16, .r8, .r4] {
            var p = home
            p.range = range
            let label = range.label.replacingOccurrences(of: "'", with: "ft")
            t.append(RigTest(name: "osc_range_\(label)_C3", group: "osc", panel: p,
                             events: hold(C3, for: 2), length: 2.6, notes: ""))
        }

        // 4. Envelope through the VCA (VCA in ENV mode)
        var envHome = home
        envHome.vcaGate = false
        let attackHold: [Double] = [0.5, 1, 2.5, 4, 5]
        for (i, a) in [0.0, 2, 5, 8, 10].enumerated() {
            var p = envHome
            p[.envA] = a
            t.append(RigTest(name: "env_attack\(fmt(a))", group: "env", panel: p,
                             events: hold(C3, for: attackHold[i]), length: attackHold[i] + 0.5, notes: "D0 S10 R0"))
        }
        let decayHold: [Double] = [0.5, 1, 3, 8, 14]
        for (i, d) in [0.0, 2, 5, 8, 10].enumerated() {
            var p = envHome
            p[.envD] = d
            p[.envS] = 0
            t.append(RigTest(name: "env_decay\(fmt(d))", group: "env", panel: p,
                             events: hold(C3, for: decayHold[i]), length: decayHold[i] + 0.5, notes: "A0 S0 R0"))
        }
        let releaseTail: [Double] = [0.5, 1, 3, 8, 14]
        for (i, r) in [0.0, 2, 5, 8, 10].enumerated() {
            var p = envHome
            p[.envR] = r
            t.append(RigTest(name: "env_release\(fmt(r))", group: "env", panel: p,
                             events: hold(C3, for: 1), length: 1 + releaseTail[i], notes: "A0 S10, released after 1 s"))
        }
        do {
            var p = home // VCA gate, envelope to the filter only
            p[.vcfEnv] = 10
            p[.vcfFreq] = 2
            p[.envD] = 5
            p[.envS] = 0
            t.append(RigTest(name: "envfilter_decay5", group: "env", panel: p,
                             events: hold(C2, for: 3), length: 3.5, notes: "VCF env 10, cutoff 2"))
            var q = home
            q[.vcfEnv] = 10
            q[.vcfFreq] = 2
            q[.envA] = 5
            t.append(RigTest(name: "envfilter_attack5", group: "env", panel: q,
                             events: hold(C2, for: 3), length: 3.5, notes: "VCF env 10, cutoff 2"))
        }

        // 5. HPF positions on noise
        for hpf in 0...3 {
            var p = home
            p.saw = false
            p[.dcoNoise] = 10
            p.hpf = hpf
            t.append(RigTest(name: "hpf\(hpf)_noise", group: "hpf", panel: p, events: hold(C3, for: 5), length: 5.5, notes: ""))
        }

        // 6. Voice-to-voice differences: the 106 cycles voices, so six repeats hit all six
        do {
            var events: [(Double, RigTest.Event)] = []
            for i in 0..<6 { events += hold(C3, for: 0.9, at: Double(i) * 1.3) }
            t.append(RigTest(name: "voices_saw_C3", group: "voices", panel: home, events: events, length: 8.2,
                             notes: "Six repeats of C3, one per voice"))
            var p = home
            p[.vcfFreq] = 4
            p[.vcfRes] = 8
            t.append(RigTest(name: "voices_filter_cut4_res8_C3", group: "voices", panel: p, events: events, length: 8.2,
                             notes: "Per-voice filter differences"))
        }

        // 7. LFO
        for rate in [0.0, 3, 6, 10] {
            var p = home
            p[.dcoLfo] = 5
            p[.lfoRate] = rate
            t.append(RigTest(name: "lfo_rate\(fmt(rate))_vibrato", group: "lfo", panel: p,
                             events: hold(C4, for: 6), length: 6.5, notes: "DCO LFO 5"))
        }
        for delay in [5.0, 10] {
            var p = home
            p[.dcoLfo] = 5
            p[.lfoRate] = 6
            p[.lfoDelay] = delay
            t.append(RigTest(name: "lfo_delay\(fmt(delay))", group: "lfo", panel: p,
                             events: hold(C4, for: 6), length: 6.5, notes: "Fade-in after note on"))
        }

        return t
    }

    /// Loudest thing in the plan, used for setting the input gain.
    static var loudest: Panel {
        var p = Panel.home
        p.pulse = true
        p[.dcoSub] = 10
        p.chorus = .two
        return p
    }
}
