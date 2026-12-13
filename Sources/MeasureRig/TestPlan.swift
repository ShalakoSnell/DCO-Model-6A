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

    // MARK: Voice spread (`measure-rig spread`, needs Poly 1)

    /// Shalako's method: for step n, hold keys 1…n one after another (each new key has to take a
    /// voice the held keys aren't using), then let go of keys 1…n-1 and record key n on its own.
    /// Steps 1…6 so each step's last key lands on the next free voice. Repeated `spreadLaps` times
    /// so the analyser can check each step got the same voice every lap.
    /// (Repeating one key doesn't work: the 106 gives a repeated key the same voice, 2026-12-13.)
    static let spreadKeys = [48, 50, 52, 54, 56, 58] // C3 D3 E3 F#3 G#3 A#3
    static let spreadLaps = 3
    /// Gap between adding each held key, and settle time before letting the others go.
    static let stackGap = 0.15
    static let stackSettle = 0.25

    /// The stacked steps; returns the events and the total length.
    static func stackLaps(on seconds: Double, gap: Double) -> (events: [(Double, RigTest.Event)], length: Double) {
        var e: [(Double, RigTest.Event)] = []
        var t = 0.0
        for i in 0..<(spreadKeys.count * spreadLaps) {
            let n = i % spreadKeys.count
            for k in 0...n { e.append((t + Double(k) * stackGap, .noteOn(spreadKeys[k]))) }
            let solo = t + Double(n) * stackGap + stackSettle
            for k in 0..<n { e.append((solo, .noteOff(spreadKeys[k]))) }
            e.append((solo + seconds, .noteOff(spreadKeys[n])))
            t = solo + seconds + gap
        }
        return (e, t)
    }

    static func spread() -> [RigTest] {
        var t: [RigTest] = []
        let home = Panel.home
        let keyNames = spreadKeys.map(noteName).joined(separator: " ")
        func add(_ name: String, _ panel: Panel, hold on: Double, gap: Double = 0.5, _ notes: String) {
            let (events, length) = stackLaps(on: on, gap: gap)
            t.append(RigTest(name: name, group: "spread", panel: panel, events: events, length: length,
                             notes: notes + " · keys \(keyNames) stacked 1, 1+2 … 1–6, last key held alone \(fmt(on)) s, ×\(spreadLaps) laps"))
        }

        // Self-oscillation (VCF KYBD 0, so the key doesn't move it): a pure sine at each voice's cutoff.
        for cut in [4.0, 6, 8] {
            var p = home
            p.saw = false
            p[.vcfFreq] = cut
            p[.vcfRes] = 10
            add("spread_selfosc_cut\(fmt(cut))", p, hold: 1.5, "Oscillators off, RES 10: cutoff per voice")
        }

        // Noise into a resonant filter: resonance peak height per voice.
        do {
            var p = home
            p.saw = false
            p[.dcoNoise] = 10
            p[.vcfFreq] = 5
            p[.vcfRes] = 8
            add("spread_noise_cut5_res8", p, hold: 2.0, "Noise, RES 8: resonance per voice")
        }

        // Open filter: output level and wave shape per voice.
        add("spread_saw_open", home, hold: 1.0, "Saw, filter open: level per voice")
        do {
            var p = home
            p.saw = false
            p.pulse = true
            p.pwmManual = true
            p[.dcoPwm] = 5
            add("spread_pulse_pwm5", p, hold: 1.0, "Pulse, PWM MAN 5: pulse width per voice")
        }

        // VCA in ENV mode: the stacked keys' attacks overlap, so this measures sustain level and release
        // per voice. The other keys' release tails (R4) die away before the measured part.
        do {
            var p = home
            p.vcaGate = false
            p[.envA] = 3
            p[.envD] = 5
            p[.envS] = 4
            p[.envR] = 4
            add("spread_env", p, hold: 3.0, gap: 2.5, "VCA ENV, A3 D5 S4 R4: sustain and release per voice")
        }
        return t
    }

    // MARK: Leftovers (`measure-rig leftovers`): the last measurements, in one session

    /// One held note with a slider stepped through `values`, `every` seconds apart.
    private static func sweep(_ s: S, _ values: [Double], every step: Double, note: Int = C3)
        -> (events: [(Double, RigTest.Event)], length: Double) {
        var e: [(Double, RigTest.Event)] = [(0, .slider(s, values[0])), (0.2, .noteOn(note))]
        for (i, v) in values.enumerated().dropFirst() { e.append((0.2 + Double(i) * step, .slider(s, v))) }
        let off = 0.2 + Double(values.count) * step
        e.append((off, .noteOff(note)))
        return (e, off + 0.6)
    }

    static func leftovers() -> [RigTest] {
        var t: [RigTest] = []
        let home = Panel.home
        let depths: [Double] = [0, 2, 4, 6, 8, 10]

        // 1. Sustain curve: VCA in ENV mode, sustain stepped 10 -> 0 on one held note.
        //    Why: the level at each SUSTAIN setting hasn't been measured; the engine guesses the curve.
        do {
            var p = home
            p.vcaGate = false
            p[.envA] = 0; p[.envD] = 0; p[.envR] = 2
            let (e, len) = sweep(.envS, [10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0], every: 1.0)
            t.append(RigTest(name: "left_sustain_curve", group: "left", panel: p, events: e, length: len,
                             notes: "Saw, VCA ENV, A0 D0, SUSTAIN 10 down to 0, 1 s each"))
        }

        // 2. VCF LFO depth: the filter self-oscillates (oscillators off, RES 10), so its pitch shows
        //    the cutoff directly; VCF LFO stepped 0 -> 10 with a slow LFO.
        //    Why: how far the LFO moves the cutoff at each VCF LFO setting is unmeasured.
        for cut in [4.0, 6] {
            var p = home
            p.saw = false
            p[.vcfFreq] = cut; p[.vcfRes] = 10
            p[.lfoRate] = 3; p[.lfoDelay] = 0
            let (e, len) = sweep(.vcfLfo, depths, every: 4.0)
            t.append(RigTest(name: "left_vcf_lfo_cut\(fmt(cut))", group: "left", panel: p, events: e, length: len,
                             notes: "Self-osc at cutoff \(fmt(cut)), LFO RATE 3, VCF LFO 0-10, 4 s each"))
        }

        // 3. LFO PWM depth: pulse with PWM source LFO, DCO PWM stepped 0 -> 10.
        //    Why: how wide the LFO swings the pulse at each PWM setting is unmeasured.
        do {
            var p = home
            p.saw = false; p.pulse = true; p.pwmManual = false
            p[.lfoRate] = 3; p[.lfoDelay] = 0
            let (e, len) = sweep(.dcoPwm, depths, every: 4.0)
            t.append(RigTest(name: "left_pwm_lfo", group: "left", panel: p, events: e, length: len,
                             notes: "Pulse, PWM from LFO, LFO RATE 3, DCO PWM 0-10, 4 s each"))
        }

        // 4. Known gaps: self-oscillation start-up at low cutoff, and resonance at low cutoff.
        //    Why: the engine takes 2-4 s to start self-oscillating at cutoff <= 3 (the 106 is
        //    instant), and its RES 8 at low cutoff is weaker than measured (k 3.7 vs 4.2).
        for cut in [2.0, 3] {
            var p = home
            p.saw = false
            p[.vcfFreq] = cut; p[.vcfRes] = 10
            let e = (0..<4).flatMap { hold(C3, for: 1.5, at: Double($0) * 2.0) }
            t.append(RigTest(name: "left_selfosc_start_cut\(fmt(cut))", group: "left", panel: p, events: e, length: 8.2,
                             notes: "Oscillators off, RES 10, cutoff \(fmt(cut)): how fast oscillation starts, 4 notes"))
        }
        for cut in [2.0, 3] {
            var p = home
            p.saw = false
            p[.dcoNoise] = 10
            p[.vcfFreq] = cut; p[.vcfRes] = 8
            t.append(RigTest(name: "left_noise_cut\(fmt(cut))_res8", group: "left", panel: p,
                             events: hold(C3, for: 4), length: 4.6, notes: "Noise, RES 8 at low cutoff: resonance peak"))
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
