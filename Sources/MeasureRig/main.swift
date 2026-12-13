// SPDX-License-Identifier: GPL-3.0-or-later
import Foundation

// measure-rig: measures a real Roland Juno-106 for DCO Model 6A.
//   swift run -c release measure-rig <command> [options]
// Commands: devices, verify, recheck, voices, level, run, spread, patches. See README.md.

struct RigError: Error, CustomStringConvertible {
    let description: String
    init(_ s: String) { description = s }
}

enum Console {
    static func ask(_ prompt: String) -> String {
        print(prompt, terminator: " ")
        fflush(stdout)
        return readLine()?.trimmingCharacters(in: .whitespaces) ?? ""
    }

    static func pause(_ text: String) {
        print(text)
        print("Press Enter to continue…", terminator: "")
        fflush(stdout)
        _ = readLine()
    }

    static func yes(_ question: String) -> Bool {
        ask(question + " [y/n]").lowercased().hasPrefix("y")
    }
}

struct Options {
    var command = "help"
    var midiName: String? = nil
    var channel = 0         // 0-based
    var inputs = [1, 2]     // 1-based audio inputs
    var only: String? = nil
    var outDir = "Recordings"

    static func parse(_ args: [String]) throws -> Options {
        var o = Options()
        var rest = args[...]
        if let first = rest.first, !first.hasPrefix("-") { o.command = first; rest = rest.dropFirst() }
        while let flag = rest.first {
            rest = rest.dropFirst()
            func value() throws -> String {
                guard let v = rest.first else { throw RigError("\(flag) needs a value") }
                rest = rest.dropFirst()
                return v
            }
            switch flag {
            case "--midi": o.midiName = try value()
            case "--channel":
                let v = try value()
                guard let c = Int(v), (1...16).contains(c) else { throw RigError("--channel takes 1-16") }
                o.channel = c - 1
            case "--inputs":
                let v = try value()
                o.inputs = v.split(separator: ",").compactMap { Int($0.trimmingCharacters(in: .whitespaces)) }
                if o.inputs.isEmpty { throw RigError("--inputs takes e.g. 1,2") }
            case "--only": o.only = try value()
            case "--out": o.outDir = try value()
            case "-h", "--help": o.command = "help"
            default: throw RigError("Unknown option \(flag)")
            }
        }
        return o
    }
}

// MARK: Helpers

var layout = Juno106.Layout() // corrected by layout.json from `recheck`, if present
var activeMidi: MidiIO?

func timestamp() -> String {
    let f = DateFormatter()
    f.dateFormat = "yyyy-MM-dd_HHmmss"
    return f.string(from: Date())
}

func makeDir(_ path: String) throws -> URL {
    let url = URL(fileURLWithPath: path, isDirectory: true)
    try FileManager.default.createDirectory(at: url, withIntermediateDirectories: true)
    return url
}

func writeJSON(_ object: Any, to url: URL) throws {
    let data = try JSONSerialization.data(withJSONObject: object, options: [.prettyPrinted, .sortedKeys])
    try data.write(to: url)
}

func openMidi(_ o: Options) throws -> MidiIO {
    let midi = try MidiIO(channel: o.channel)
    try midi.choosePorts(nameFilter: o.midiName)
    activeMidi = midi
    return midi
}

func play(_ midi: MidiIO, notes: [Int], seconds: Double) {
    for n in notes { midi.noteOn(n) }
    Thread.sleep(forTimeInterval: seconds)
    for n in notes { midi.noteOff(n) }
}

func physicalSetupReminder(_ o: Options) {
    Console.pause("""

    Before we start, on the 106 itself:
      • Back-panel Function switch on III, MIDI channel \(o.channel + 1)
      • Powered on for 20–30 minutes (warm)
      • Bender section: DCO and VCF bend amounts and LFO MOD at 0, lever centred
      • Poly mode, key transpose and hold off
      • Master volume at your chosen fixed position (about 7) — don't touch it again
      • Audio: 106 outputs into the interface inputs \(o.inputs.map { String($0) }.joined(separator: "+"))
    """)
}

/// One guided "move this control" step, checked against the decoded switch byte.
struct Step {
    let instruction: String
    let param: UInt8
    let check: (UInt8) -> Bool
    /// Optional known starting position, confirmed with "y" before the change is captured.
    var setup: String? = nil
}

func bits7(_ v: UInt8) -> String {
    let b = String(v, radix: 2)
    return String(repeating: "0", count: max(0, 7 - b.count)) + b
}

func runSwitchSteps(_ midi: MidiIO, _ steps: [Step]) -> ([[String: Any]], Int) {
    var results: [[String: Any]] = []
    var failures = 0
    for step in steps {
        var before: [UInt8]? = nil
        if let setup = step.setup {
            midi.clearInbox()
            while !Console.ask("\n  First: \(setup). Type y when it's set:").lowercased().hasPrefix("y") {}
            // Whatever the 106 sent while you set it up is the "before" state (if it moved).
            before = midi.takeAll().last(where: { Juno106.parseParam($0)?.param == step.param })
            print("  Now: ", terminator: "")
        } else {
            print("  ", terminator: "")
        }
        print("\(step.instruction)… ", terminator: "")
        fflush(stdout)
        midi.clearInbox()
        let m = midi.waitForSettled(timeout: 45, quiet: 1.0) { Juno106.parseParam($0)?.param == step.param }
        guard let msg = m, let p = Juno106.parseParam(msg) else {
            print("nothing received ✗")
            failures += 1
            results.append(["step": step.instruction, "ok": false, "received": "none"])
            continue
        }
        let ok = step.check(p.value)
        if !ok { failures += 1 }
        print(ok ? "✓ (\(bits7(p.value)))" : "✗ byte was \(bits7(p.value)) — not what I expected")
        var entry: [String: Any] = ["step": step.instruction, "ok": ok, "received": Juno106.hex(msg), "bits": bits7(p.value)]
        if let setup = step.setup { entry["setup"] = setup }
        if let b = before, let bp = Juno106.parseParam(b) { entry["before_bits"] = bits7(bp.value) }
        results.append(entry)
    }
    return (results, failures)
}

// MARK: Commands

func devices() {
    print("MIDI outputs:")
    for d in MidiIO.destinations() { print("  \(d.name)") }
    print("MIDI inputs:")
    for s in MidiIO.sources() { print("  \(s.name)") }
    print("Default audio input: \(Recorder.defaultInputName())")
    print("(Change the audio input in System Settings → Sound → Input, or Audio MIDI Setup.)")
}

func verify(_ o: Options) throws {
    let midi = try openMidi(o)
    let out = try makeDir(o.outDir)
    Console.pause("""

    VERIFY: checks that I read and write the 106's SysEx correctly.
    Set the back-panel Function switch to III and the 106 to MIDI channel \(o.channel + 1).
    I'll name one control at a time. Move it, then leave it — I move on automatically.
    Where it matters, I'll first ask you to put a control in a starting position; type y when it's there.
    """)

    var results: [[String: Any]] = []
    var failures = 0

    // Part 1: sliders send the right parameter numbers.
    print("\nPart 1 of 3 — sliders")
    for s in Juno106.Slider.panelOrder {
        print("  Move \(s.label)… ", terminator: "")
        fflush(stdout)
        midi.clearInbox()
        let m = midi.waitForSettled(timeout: 45) { (Juno106.parseParam($0)?.param ?? 0xFF) < 0x10 }
        guard let msg = m, let p = Juno106.parseParam(msg) else {
            print("nothing received ✗")
            failures += 1
            results.append(["step": "slider \(s.label)", "ok": false, "received": "none"])
            continue
        }
        let ok = Int(p.param) == s.rawValue
        if !ok { failures += 1 }
        let channelNote = p.channel == o.channel ? "" : "  (106 is on channel \(p.channel + 1), not \(o.channel + 1)!)"
        print(ok ? "✓ parameter \(p.param), value \(p.value)\(channelNote)"
                 : "✗ got parameter \(p.param), expected \(s.rawValue)\(channelNote)")
        results.append(["step": "slider \(s.label)", "ok": ok, "received": Juno106.hex(msg)])
    }

    // Part 2: switches decode the way I expect.
    print("\nPart 2 of 3 — switches and buttons")
    let L = layout
    let steps: [Step] = [
        Step(instruction: "Press DCO range 16'", param: 0x10, check: { L.decodeRange($0) == .r16 }, setup: "press DCO range 8'"),
        Step(instruction: "Press DCO range 4'", param: 0x10, check: { L.decodeRange($0) == .r4 }),
        Step(instruction: "Press DCO range 8'", param: 0x10, check: { L.decodeRange($0) == .r8 }),
        Step(instruction: "Turn the PULSE wave on", param: 0x10, check: { L.decodePulse($0) }, setup: "make sure the PULSE wave is off"),
        Step(instruction: "Turn the PULSE wave off", param: 0x10, check: { !L.decodePulse($0) }),
        Step(instruction: "Turn the SAW wave off", param: 0x10, check: { !L.decodeSaw($0) }, setup: "make sure the SAW wave is on"),
        Step(instruction: "Turn the SAW wave on", param: 0x10, check: { L.decodeSaw($0) }),
        Step(instruction: "Press CHORUS I", param: 0x10, check: { L.decodeChorus($0) == .one }, setup: "turn the CHORUS off"),
        Step(instruction: "Press CHORUS II", param: 0x10, check: { L.decodeChorus($0) == .two }),
        Step(instruction: "Turn the CHORUS off", param: 0x10, check: { L.decodeChorus($0) == .off }),
        Step(instruction: "Set the DCO PWM switch to LFO", param: 0x11, check: { !L.decodePwmManual($0) }, setup: "put the DCO PWM switch on MAN"),
        Step(instruction: "Set the DCO PWM switch to MAN", param: 0x11, check: { L.decodePwmManual($0) }),
        Step(instruction: "Set the VCA switch to ENV", param: 0x11, check: { !L.decodeVcaGate($0) }, setup: "put the VCA switch on GATE"),
        Step(instruction: "Set the VCA switch to GATE", param: 0x11, check: { L.decodeVcaGate($0) }),
        Step(instruction: "Set the VCF ENV polarity switch to INVERTED (upside-down envelope symbol)", param: 0x11, check: { L.decodeEnvInverted($0) },
             setup: "put the VCF ENV polarity switch on NORMAL (upright envelope symbol)"),
        Step(instruction: "Set the VCF ENV polarity switch back to NORMAL (upright envelope symbol)", param: 0x11, check: { !L.decodeEnvInverted($0) }),
        Step(instruction: "Move the HPF slider to 0", param: 0x11, check: { L.decodeHpf($0) == 0 }, setup: "put the HPF slider on 1"),
        Step(instruction: "Move the HPF slider to 3", param: 0x11, check: { L.decodeHpf($0) == 3 }),
        Step(instruction: "Move the HPF slider to 2 (slowly, and let it settle)", param: 0x11, check: { L.decodeHpf($0) == 2 }),
        Step(instruction: "Move the HPF slider to 1", param: 0x11, check: { L.decodeHpf($0) == 1 }),
    ]
    let (stepResults, stepFailures) = runSwitchSteps(midi, steps)
    results += stepResults
    failures += stepFailures

    // Part 3: the 106 obeys what I send.
    print("\nPart 3 of 3 — sending to the 106 (hands off the panel now)")
    var probe = Juno106.Panel.home
    probe.range = .r16
    probe.pulse = true
    probe.saw = false
    probe.chorus = .one
    midi.sendPanel(probe, layout: layout)
    Thread.sleep(forTimeInterval: 0.5)
    let ledsA = Console.yes("  Look at the LEDs: 16' lit, PULSE lit, SAW off, CHORUS I lit?")
    midi.sendPanel(.home, layout: layout)
    Thread.sleep(forTimeInterval: 0.5)
    let ledsB = Console.yes("  And now: 8' lit, SAW lit, PULSE off, chorus off?")
    print("  Playing C3 for 2 seconds…")
    play(midi, notes: [48], seconds: 2)
    let heardSaw = Console.yes("  Did you hear a bright, buzzy saw?")
    let heardDark = filterListeningTest(midi) == "duller"
    midi.sendPanel(.home, layout: layout)

    for (name, ok) in [("LEDs for 16'/pulse/chorus I", ledsA), ("LEDs back to home", ledsB),
                       ("audible saw", heardSaw), ("filter responds", heardDark)] {
        if !ok { failures += 1 }
        results.append(["step": "send: \(name)", "ok": ok])
    }

    let log = midi.log.map { ["time": $0.time.timeIntervalSince1970, "bytes": Juno106.hex($0.bytes)] as [String: Any] }
    let file = out.appendingPathComponent("verify_\(timestamp()).json")
    try writeJSON(["failures": failures, "results": results, "midi_log": log], to: file)

    print("")
    if failures == 0 {
        print("ALL CHECKS PASSED. The rig can drive your 106. Next: `measure-rig level`, then `measure-rig run`.")
    } else {
        print("\(failures) check\(failures == 1 ? "" : "s") failed. Don't record yet: \(file.path) has the raw switch bytes your 106 sent, which is what's needed to correct the layout (attach it to a GitHub issue).")
    }
}


/// Plays the same note open, then with the filter half closed. Returns "duller", "same" or "silent".
func filterListeningTest(_ midi: MidiIO) -> String {
    midi.sendPanel(.home, layout: layout)
    print("  Note 1: filter fully open…")
    play(midi, notes: [48], seconds: 1.5)
    Thread.sleep(forTimeInterval: 0.6)
    var dark = Juno106.Panel.home
    dark[.vcfFreq] = 4.5
    midi.sendPanel(dark, layout: layout)
    Thread.sleep(forTimeInterval: 0.3)
    print("  Note 2: filter half closed…")
    play(midi, notes: [48], seconds: 1.5)
    midi.sendPanel(.home, layout: layout)
    while true {
        let a = Console.ask("  Note 2 compared with note 1: d = duller, s = same, n = didn't hear it:").lowercased()
        if a.hasPrefix("d") { return "duller" }
        if a.hasPrefix("s") { return "same" }
        if a.hasPrefix("n") { return "silent" }
    }
}

/// Measures the same note at several cutoff settings via the audio input.
/// Returns (pass, levels by cutoff) — pass if every closed setting is audible but quieter than open.
func filterMeasuredTest(_ midi: MidiIO, _ rec: Recorder) -> (Bool, [[String: Any]]) {
    let cutoffs: [Double] = [10, 8, 6, 4.5, 3]
    var rows: [[String: Any]] = []
    var levels: [Double] = []
    // Noise floor with no note, for comparison.
    midi.sendPanel(.home, layout: layout)
    rec.resetPeaks()
    Thread.sleep(forTimeInterval: 1.0)
    let floor = rec.peaksDb().max() ?? -120
    print(String(format: "  Noise floor (no note): %.1f dBFS", floor))
    for cut in cutoffs {
        var p = Juno106.Panel.home
        p[.vcfFreq] = cut
        midi.sendPanel(p, layout: layout)
        Thread.sleep(forTimeInterval: 0.3)
        rec.resetPeaks()
        play(midi, notes: [48], seconds: 1.2)
        Thread.sleep(forTimeInterval: 0.2)
        let peak = rec.peaksDb().max() ?? -120
        levels.append(peak)
        let aboveFloor = peak - floor
        print(String(format: "  Cutoff %4.1f → %6.1f dBFS  (%4.1f dB above the noise floor)", cut, peak, aboveFloor))
        rows.append(["cutoff": cut, "peak_dbfs": peak, "above_floor_db": aboveFloor])
        Thread.sleep(forTimeInterval: 0.4)
    }
    midi.sendPanel(.home, layout: layout)
    let open = levels[0]
    let audible = levels.allSatisfy { $0 - floor > 6 }
    let quieter = levels.dropFirst().allSatisfy { $0 < open + 0.5 }
    if !audible { print("  ⚠ Some settings were at the noise floor: those notes didn't sound at all.") }
    return (audible && quieter, [["noise_floor_dbfs": floor]] + rows)
}

/// Finds which way round the VCF ENV polarity bit is by ear: the rig sends the bit both ways,
/// and normal polarity makes the note swell brighter while inverted makes it dip darker.
/// Returns true if "bit set" means inverted, or nil if undecided.
func polarityListeningTest(_ midi: MidiIO) -> Bool? {
    var p = Juno106.Panel.home
    p[.vcfFreq] = 4
    p[.vcfEnv] = 8
    p[.envA] = 6
    p[.envD] = 6
    p[.envS] = 0
    // Note 1: bit set. Note 2: bit clear.
    var setLayout = layout
    setLayout.envInvertedWhenSet = false
    var a = p
    a.envInverted = false   // with envInvertedWhenSet = false, "normal" sets the bit
    midi.sendPanel(a, layout: setLayout)
    Thread.sleep(forTimeInterval: 0.3)
    print("  Note 1…")
    play(midi, notes: [48], seconds: 2.5)
    Thread.sleep(forTimeInterval: 0.8)
    var b = p
    b.envInverted = true    // clears the bit
    midi.sendPanel(b, layout: setLayout)
    Thread.sleep(forTimeInterval: 0.3)
    print("  Note 2…")
    play(midi, notes: [48], seconds: 2.5)
    midi.sendPanel(.home, layout: layout)
    while true {
        let ans = Console.ask("  Which note got BRIGHTER in the middle (the other dips darker)? 1, 2, or r to replay:").lowercased()
        if ans.hasPrefix("1") { return false } // bit set = normal, so inverted when CLEAR
        if ans.hasPrefix("2") { return true }  // bit clear = normal, so inverted when SET
        if ans.hasPrefix("r") { return polarityListeningTest(midi) }
        if ans.hasPrefix("?") || ans.hasPrefix("n") { return nil }
    }
}

func layoutURL(_ o: Options) -> URL {
    URL(fileURLWithPath: o.outDir, isDirectory: true).appendingPathComponent("layout.json")
}

func loadLayout(_ o: Options) {
    guard let data = try? Data(contentsOf: layoutURL(o)),
          let obj = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
    if let v = obj["envInvertedWhenSet"] as? Bool {
        layout.envInvertedWhenSet = v
        print("(Using measured VCF ENV polarity from \(layoutURL(o).path))")
    }
}

/// Flip-and-report trials for the VCF ENV polarity switch: you flip it, the rig records the byte,
/// you say where the lever ended up. Consistent trials give the bit's meaning; inconsistent ones
/// point to a worn switch. Returns (envInvertedWhenSet or nil, trial records).
func polaritySwitchTrials(_ midi: MidiIO, trials: Int = 8) -> (Bool?, [[String: Any]]) {
    var normalPos = ""
    while normalPos != "u" && normalPos != "d" {
        normalPos = String(Console.ask("  On your 106, is NORMAL polarity (upright envelope symbol) with the lever up or down? u/d:")
            .lowercased().prefix(1))
    }
    print("  I'll ask you to flip the switch \(trials) times. After each flip, tell me where the lever is.")
    var records: [[String: Any]] = []
    var bitWhenUp: [Bool] = []
    var bitWhenDown: [Bool] = []
    var silentFlips = 0
    for i in 1...trials {
        midi.clearInbox()
        print("  Flip \(i) of \(trials): flip the polarity switch now… ", terminator: "")
        fflush(stdout)
        let msg = midi.waitForSettled(timeout: 30, quiet: 0.8) { Juno106.parseParam($0)?.param == 0x11 }
        if msg == nil { print("(nothing received)") } else { print("got it") }
        var pos = ""
        while pos != "u" && pos != "d" {
            pos = String(Console.ask("    Is the lever now up or down? u/d:").lowercased().prefix(1))
        }
        var rec: [String: Any] = ["flip": i, "position": pos == "u" ? "up" : "down"]
        if let m = msg, let p = Juno106.parseParam(m) {
            let bit = p.value & layout.envPolarity != 0
            rec["bits"] = bits7(p.value)
            rec["polarity_bit"] = bit
            if pos == "u" { bitWhenUp.append(bit) } else { bitWhenDown.append(bit) }
        } else {
            rec["bits"] = "none"
            silentFlips += 1
        }
        records.append(rec)
    }

    func summary(_ bits: [Bool]) -> String {
        let set = bits.filter { $0 }.count
        return "bit set \(set)×, clear \(bits.count - set)×"
    }
    print("  Lever up:   \(summary(bitWhenUp))")
    print("  Lever down: \(summary(bitWhenDown))")
    if silentFlips > 0 { print("  Flips with no message at all: \(silentFlips)") }

    let upConsistent = !bitWhenUp.isEmpty && Set(bitWhenUp).count == 1
    let downConsistent = !bitWhenDown.isEmpty && Set(bitWhenDown).count == 1
    guard upConsistent, downConsistent, bitWhenUp[0] != bitWhenDown[0], silentFlips == 0 else {
        print("  ⚠ The switch doesn't report consistently. It may have a worn or dirty contact.")
        return (nil, records)
    }
    let normalBit = normalPos == "u" ? bitWhenUp[0] : bitWhenDown[0]
    // Inverted is the other position, so inverted-when-set is true exactly when normal has the bit clear.
    return (!normalBit, records)
}

/// Settles the two open questions from the first verify.
func recheck(_ o: Options) throws {
    let midi = try openMidi(o)
    let out = try makeDir(o.outDir)
    Console.pause("""

    RECHECK 3 (about 3 minutes):
      1. Filter: the same note at five cutoff settings, measured through your audio interface. Hands off.
      2. Polarity switch: you flip it 8 times and tell me where the lever is each time.
         If the switch turns out to be unreliable, a short listening test decides instead.
    """)
    var results: [[String: Any]] = []
    var failures = 0

    let rec = try Recorder(channels: o.inputs)
    print(rec.description)
    print("\nTest 1 — filter (measured)")
    let (filterOK, filterRows) = filterMeasuredTest(midi, rec)
    if !filterOK { failures += 1 }
    results.append(["step": "send: filter responds (measured)", "ok": filterOK, "levels": filterRows])
    let filter = filterOK ? "duller" : "check"

    print("\nTest 2 — VCF ENV polarity switch")
    let (fromSwitch, trials) = polaritySwitchTrials(midi)
    results.append(["step": "polarity switch trials", "trials": trials, "ok": fromSwitch != nil])
    var decided = fromSwitch
    if decided == nil {
        print("\n  Deciding by ear instead (hands off the panel):")
        decided = polarityListeningTest(midi)
        results.append(["step": "polarity by ear", "ok": decided != nil, "envInvertedWhenSet": decided.map { $0 as Any } ?? NSNull()])
    }
    if let v = decided {
        layout.envInvertedWhenSet = v
        try writeJSON(["envInvertedWhenSet": v, "measured": timestamp()], to: layoutURL(o))
        print("  Settled: polarity bit \(v ? "SET" : "CLEAR") means inverted. Saved to \(layoutURL(o).path)")
    } else {
        failures += 1
    }

    let file = out.appendingPathComponent("recheck_\(timestamp()).json")
    try writeJSON(["failures": failures, "results": results], to: file)
    print("")
    if failures == 0 {
        print("ALL RECHECKS PASSED. Next: `measure-rig level`, then `measure-rig run`. (Keep \(file.lastPathComponent): it holds the switch data.)")
    } else if filter != "duller" {
        print("The filter levels look wrong. Details are in \(file.path).")
    } else {
        print("\(failures) recheck\(failures == 1 ? "" : "s") failed. Details are in \(file.path).")
    }
}

/// Plays the same note 12 times (two laps of the 106's six voices) and measures each one.
/// A dead or weak voice chip shows up as the same position being quiet on both laps.
func voiceCheck(_ o: Options) throws {
    let midi = try openMidi(o)
    let rec = try Recorder(channels: o.inputs)
    print(rec.description)
    Console.pause("""

    VOICES: plays C3 twelve times with the filter fully open, and measures each note.
    The 106 hands each new note to the next voice, so twelve notes = every voice twice.
    Hands off the panel. Listen for any that are silent or odd.
    """)
    midi.sendPanel(.home, layout: layout)
    Thread.sleep(forTimeInterval: 0.5)
    var levels: [Double] = []
    for i in 1...12 {
        rec.resetPeaks()
        print("  Note \(i)… ", terminator: "")
        fflush(stdout)
        play(midi, notes: [48], seconds: 1.0)
        Thread.sleep(forTimeInterval: 0.15)
        let peak = rec.peaksDb().max() ?? -120
        levels.append(peak)
        print(String(format: "%.1f dBFS", peak))
        Thread.sleep(forTimeInterval: 0.45)
    }
    let sorted = levels.sorted()
    let median = sorted[sorted.count / 2]
    var quiet: [Int] = []
    for (i, l) in levels.enumerated() where l < median - 12 { quiet.append(i + 1) }
    print("")
    print(String(format: "  Typical level: %.1f dBFS", median))
    if quiet.isEmpty {
        print("  All 12 notes measured at a similar level.")
    } else {
        print("  Quiet notes: \(quiet.map { String($0) }.joined(separator: ", "))")
        let positions = Set(quiet.map { ($0 - 1) % 6 + 1 })
        if quiet.count >= 2 && positions.count < quiet.count {
            print("  The same voice position was quiet on both laps → looks like a weak or dead voice.")
        }
    }
    let heard = Console.ask("  Which notes sounded silent or odd to you? (e.g. 2,8 — or Enter for none):")
    let out = try makeDir(o.outDir)
    let file = out.appendingPathComponent("voices_\(timestamp()).json")
    try writeJSON(["levels_dbfs": levels, "median_dbfs": median, "quiet_notes": quiet, "heard_odd": heard,
                   "audio_device": rec.deviceName], to: file)
    print("  Saved \(file.path).")
}

func level(_ o: Options) throws {
    let midi = try openMidi(o)
    let rec = try Recorder(channels: o.inputs)
    print(rec.description)
    print("""

    LEVEL: plays the loudest sound in the test plan so you can set the interface gain.
    Adjust only the INTERFACE gain, never the 106's volume. Aim for peaks between -10 and -4 dBFS.
    """)
    midi.sendPanel(TestPlan.loudest, layout: layout)
    Thread.sleep(forTimeInterval: 0.4)
    while true {
        rec.resetPeaks()
        play(midi, notes: [36, 48, 55, 60, 64, 67], seconds: 3)
        Thread.sleep(forTimeInterval: 0.3)
        let peaks = rec.peaksDb()
        let loudest = peaks.max() ?? -120
        let text = peaks.enumerated().map { "in \(rec.channels[$0.offset] + 1): \(String(format: "%.1f", $0.element)) dBFS" }
            .joined(separator: "   ")
        let advice: String
        if loudest > -1 { advice = "CLIPPING — turn the interface gain down a lot." }
        else if loudest > -4 { advice = "A bit hot — turn the gain down slightly." }
        else if loudest < -24 { advice = "Very low — is the 106 connected to these inputs? Turn the gain up." }
        else if loudest < -10 { advice = "A little low — turn the gain up a bit." }
        else { advice = "Good level. Leave the gain here for the whole session." }
        print("  Peak  \(text)   → \(advice)")
        if Console.ask("  Enter = test again, d = done:").lowercased().hasPrefix("d") { break }
    }
    midi.sendPanel(.home, layout: layout)
}

func runTests(_ o: Options) throws {
    var tests = TestPlan.all()
    if let only = o.only {
        tests = tests.filter { $0.group == only || $0.name.hasPrefix(only) }
        guard !tests.isEmpty else { throw RigError("No tests match \"\(only)\". Groups: filter, chorus, osc, env, hpf, voices, lfo") }
    }
    try record(tests, o, title: "RUN", folder: "run") { physicalSetupReminder(o) }
}

/// Voice spread: every voice measured separately. Needs Poly 1, which SysEx can't set.
func spread(_ o: Options) throws {
    try record(TestPlan.spread(), o, title: "SPREAD", folder: "spread",
               extra: ["poly_mode": "Poly 1", "keys": TestPlan.spreadKeys, "laps": TestPlan.spreadLaps, "stack_gap_s": TestPlan.stackGap, "stack_settle_s": TestPlan.stackSettle]) {
        physicalSetupReminder(o)
        print("\nSPREAD needs POLY 1.")
        while !Console.yes("Is the POLY 1 button lit?") {
            print("  Press POLY 1 on the 106, then answer again.")
        }
        print("  Each step holds keys 1, 1+2 … up to 1–6 one after another, lets go of all but the")
        print("  last key and records that voice alone. Don't play anything while it runs.")
        print("  Analyse afterwards with:")
        print("    python3 tools/analyze_spread.py <the spread_... folder>")
    }
}

/// The last measurements, all in one session: sustain curve, VCF LFO depth, LFO PWM depth,
/// and the two known filter gaps at low cutoff.
func leftovers(_ o: Options) throws {
    try record(TestPlan.leftovers(), o, title: "LEFTOVERS", folder: "leftovers") {
        physicalSetupReminder(o)
        print("  Any poly mode is fine for this one. Don't play anything while it runs.")
    }
}

/// Records a list of tests to WAV files plus manifest.json in a new timestamped folder.
func record(_ tests: [RigTest], _ o: Options, title: String, folder: String,
            extra: [String: Any] = [:], setup: () -> Void) throws {
    let midi = try openMidi(o)
    let rec = try Recorder(channels: o.inputs)
    print(rec.description)

    let total = tests.reduce(0.0) { $0 + $1.length + TestPlan.preroll + 0.6 }
    print("\n\(title): \(tests.count) recordings, about \(Int(total / 60) + 1) minutes. Hands off the 106 once it starts.")
    setup()

    let dir = try makeDir(o.outDir + "/\(folder)_" + timestamp())
    var manifest: [[String: Any]] = []
    let manifestURL = dir.appendingPathComponent("manifest.json")

    for (i, test) in tests.enumerated() {
        let counter = String(format: "[%3d/%d] ", i + 1, tests.count)
        print(counter + test.name.padding(toLength: 36, withPad: " ", startingAt: 0), terminator: "")
        fflush(stdout)

        midi.sendPanel(test.panel, layout: layout)
        Thread.sleep(forTimeInterval: 0.4)

        let file = dir.appendingPathComponent(test.name + ".wav")
        rec.resetPeaks()
        try rec.start(url: file)
        let t0 = Date()
        for (time, event) in test.events.sorted(by: { $0.0 < $1.0 }) {
            Thread.sleep(until: t0.addingTimeInterval(TestPlan.preroll + time))
            switch event {
            case .noteOn(let n): midi.noteOn(n)
            case .noteOff(let n): midi.noteOff(n)
            case .slider(let s, let v):
                midi.send(Juno106.paramChange(channel: o.channel, param: UInt8(s.rawValue), value: Juno106.Panel.value7(v)))
            }
        }
        Thread.sleep(until: t0.addingTimeInterval(TestPlan.preroll + test.length))
        let seconds = rec.stop()

        let peaks = rec.peaksDb()
        let peakText = peaks.map { String(format: "%.1f", $0) }.joined(separator: "/")
        let warn = (peaks.max() ?? -120) > -1 ? "  ⚠ near clipping" : ((peaks.max() ?? -120) < -70 && !test.events.isEmpty ? "  ⚠ silent?" : "")
        print("\(String(format: "%.1f", seconds)) s, peak \(peakText) dBFS\(warn)")

        let (s1, s2) = layout.encode(test.panel)
        manifest.append([
            "file": test.name + ".wav",
            "name": test.name,
            "group": test.group,
            "notes": test.notes,
            "panel": test.panel.describe(),
            "switch_bytes": [Int(s1), Int(s2)],
            "preroll_s": TestPlan.preroll,
            "length_s": test.length,
            "events": test.events.map { entry -> [String: Any] in
                let (time, event) = entry
                switch event {
                case .noteOn(let n): return ["t": time, "note_on": n]
                case .noteOff(let n): return ["t": time, "note_off": n]
                case .slider(let s, let v): return ["t": time, "slider": s.key, "value": v]
                }
            },
            "peak_dbfs": peaks,
        ])
        var header: [String: Any] = ["sample_rate": rec.sampleRate, "audio_device": rec.deviceName,
                                     "inputs": rec.channels.map { $0 + 1 }, "midi_channel": o.channel + 1,
                                     "recordings": manifest]
        header.merge(extra) { a, _ in a }
        try writeJSON(header, to: manifestURL)
    }

    midi.sendPanel(.home, layout: layout)
    print("\nDone. Recordings are in \(dir.path)")
    print("Zip that folder to keep or share the measurements.")
}

func patches(_ o: Options) throws {
    let midi = try openMidi(o)
    let out = try makeDir(o.outDir)
    Console.pause("""

    PATCHES: copies your 106 patches, one at a time.
    With the Function switch on III, each patch you select is sent over MIDI.
    After pressing Enter, select patches on the 106 (e.g. A11, A12 … B88).
    """)
    midi.clearInbox()
    _ = Console.ask("Selecting patches now… press Enter when you've finished:")

    var byNumber: [Int: Juno106.Dump] = [:]
    var raw: [UInt8] = []
    for m in midi.takeAll() {
        guard let d = Juno106.parseDump(m), d.kind == 0x30 else { continue }
        byNumber[d.patch] = d
        raw += m
    }
    guard !byNumber.isEmpty else {
        print("No patch data arrived. Check the Function switch is on III and the MIDI cables go both ways.")
        return
    }

    var list: [[String: Any]] = []
    for (number, d) in byNumber.sorted(by: { $0.key < $1.key }) {
        var sliders: [String: Int] = [:]
        for s in Juno106.Slider.allCases { sliders[s.key] = Int(d.data[s.rawValue]) }
        let s1 = d.data[16], s2 = d.data[17]
        list.append([
            "patch": Juno106.patchLabel(number),
            "number": number,
            "sliders_0_127": sliders,
            "switch_bytes": [Int(s1), Int(s2)],
            "decoded": [
                "range": layout.decodeRange(s1)?.label ?? "?",
                "pulse": layout.decodePulse(s1),
                "saw": layout.decodeSaw(s1),
                "chorus": layout.decodeChorus(s1).label,
                "pwm_source": layout.decodePwmManual(s2) ? "MAN" : "LFO",
                "vca_mode": layout.decodeVcaGate(s2) ? "GATE" : "ENV",
                "vcf_env_polarity": layout.decodeEnvInverted(s2) ? "-" : "+",
                "hpf": layout.decodeHpf(s2),
            ] as [String: Any],
        ])
    }
    let stamp = timestamp()
    let json = out.appendingPathComponent("patches_\(stamp).json")
    let syx = out.appendingPathComponent("patches_\(stamp).syx")
    try writeJSON(["patches": list], to: json)
    try Data(raw).write(to: syx)
    print("Saved \(list.count) patch\(list.count == 1 ? "" : "es"): \(json.path)")
}

func help() {
    print("""
    measure-rig — measures a Roland Juno-106 for DCO Model 6A

    Usage: swift run -c release measure-rig <command> [options]

    Commands (in the order you'll use them):
      devices    List MIDI ports and the current audio input
      verify     Guided check that the SysEx layout matches your 106 (do this first)
      recheck    Filter listening test + 8 flip-and-report trials of the VCF ENV polarity switch
      voices     Plays one note 12 times and measures each voice (finds a weak or dead voice)
      level      Plays the loudest test sound so you can set the interface gain
      run        Records the full test plan (~10 min) to WAV files + manifest.json
      spread     Records each voice separately (~7 min, needs POLY 1): voice-to-voice differences
      leftovers  The last measurements (~2 min): sustain curve, LFO depths, low-cutoff filter
      patches    Copies your own patches as you select them on the 106

    Options:
      --midi NAME      Part of the MIDI port name (if you have several)
      --channel N      MIDI channel of the 106, 1-16 (default 1)
      --inputs 1,2     Audio interface inputs to record (default 1,2)
      --only GROUP     With run: only one group (filter, chorus, osc, env, hpf, voices, lfo) or a name prefix
      --out DIR        Where files go (default ./Recordings)
    """)
}

// MARK: Main

// Ctrl-C: don't leave notes hanging on the 106.
signal(SIGINT, SIG_IGN)
let sigint = DispatchSource.makeSignalSource(signal: SIGINT, queue: .global())
sigint.setEventHandler {
    activeMidi?.send([0xB0 | UInt8(activeMidi?.channel ?? 0), 123, 0])
    for n in 0..<128 { activeMidi?.noteOff(n) }
    print("\nStopped.")
    exit(130)
}
sigint.resume()

do {
    let o = try Options.parse(Array(CommandLine.arguments.dropFirst()))
    loadLayout(o)
    switch o.command {
    case "devices": devices()
    case "verify": try verify(o)
    case "recheck": try recheck(o)
    case "voices": try voiceCheck(o)
    case "level": try level(o)
    case "run": try runTests(o)
    case "spread": try spread(o)
    case "leftovers": try leftovers(o)
    case "patches": try patches(o)
    default: help()
    }
} catch {
    print("Error: \(error)")
    exit(1)
}
