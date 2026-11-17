// SPDX-License-Identifier: GPL-3.0-or-later
import AppKit
import Combine
import SynthCore

/// UI state for the synth. Everything here runs on the main thread.
final class SynthModel: ObservableObject {
    @Published var values: [Float]
    @Published var presetIndex: Int? = nil
    @Published var cpu: Float = 0
    @Published var activeVoices = 0
    @Published var midiSources: [String] = []
    @Published var pressedNotes: Set<Int> = []
    @Published var octave = 4 // computer-keyboard octave: 'A' plays C4 (MIDI 60)
    /// 0 = Basic (original model), 1 = Eco (measured model, 2x), 2 = Real (measured model, 4x). Default Real.
    @Published var quality = 2 {
        didSet { dco_set_quality_ui(audio.engine, Int32(quality)) }
    }

    @Published var page = 0                 // 0 = CORE panel, 1 = EXTRAS
    @Published var patchName = ""
    @Published var edited = false
    @Published var userPatches: [URL] = []

    let presetNames: [String]
    let modSourceNames: [String]
    let modDestNames: [String]
    let lfo2ShapeNames: [String]
    let voiceCount = 6

    private let audio: SynthAudio
    private var midi: MIDIInput?
    private var ids: [String: Int] = [:]
    private var timer: Timer?
    private var lastCcCount: Int32 = 0
    private var keyMonitor: Any?
    private var resignObserver: NSObjectProtocol?
    private var keyNotes: [String: Int] = [:]

    private static let keyOffsets: [String: Int] = [
        "a": 0, "w": 1, "s": 2, "e": 3, "d": 4, "f": 5, "t": 6, "g": 7, "y": 8, "h": 9,
        "u": 10, "j": 11, "k": 12, "o": 13, "l": 14, "p": 15, ";": 16, "'": 17,
    ]

    init() {
        let count = Int(dco_param_count())
        values = (0..<count).map { dco_param_default(Int32($0)) }
        presetNames = (0..<Int(dco_preset_count())).map { String(cString: dco_preset_name(Int32($0))) }
        modSourceNames = (0..<Int(dco_mod_source_count())).map { String(cString: dco_mod_source_name(Int32($0))) }
        modDestNames = (0..<Int(dco_mod_dest_count())).map { String(cString: dco_mod_dest_name(Int32($0))) }
        lfo2ShapeNames = (0..<7).map { String(cString: dco_lfo2_shape_name(Int32($0))) }
        var lookup: [String: Int] = [:]
        for i in 0..<count { lookup[String(cString: dco_param_name(Int32(i)))] = i }

        audio = SynthAudio()
        ids = lookup

        let midiInput = MIDIInput(engine: audio.engine)
        midiInput.onSourcesChanged = { [weak self] names in self?.midiSources = names }
        midi = midiInput
        midiInput.connectAll()

        timer = Timer.scheduledTimer(withTimeInterval: 0.1, repeats: true) { [weak self] _ in self?.poll() }
        installKeyboardMonitor()
        loadPreset(0)
        refreshPatchList()
    }

    // MARK: Parameters

    func id(_ name: String) -> Int {
        guard let i = ids[name] else { fatalError("Unknown parameter \(name)") }
        return i
    }

    func help(_ id: Int) -> String { String(cString: dco_param_help(Int32(id))) }
    func defaultValue(_ id: Int) -> Float { dco_param_default(Int32(id)) }
    func steps(_ id: Int) -> Int { Int(dco_param_steps(Int32(id))) }
    func ccNumber(_ id: Int) -> Int { Int(dco_param_default_cc(Int32(id))) }

    func set(_ id: Int, _ value: Float) {
        guard values[id] != value else { return }
        values[id] = value
        presetIndex = nil
        edited = true
        dco_set_param_ui(audio.engine, Int32(id), value)
    }

    func loadPreset(_ index: Int) {
        for p in 0..<values.count {
            let v = dco_preset_value(Int32(index), Int32(p))
            values[p] = v
            dco_set_param_ui(audio.engine, Int32(p), v)
        }
        presetIndex = index
        patchName = presetNames[index]
        edited = false
    }

    // MARK: Patches (save / load)

    func paramName(_ id: Int) -> String { String(cString: dco_param_name(Int32(id))) }

    func refreshPatchList() { userPatches = PatchStore.list() }

    func savePatchDialog() {
        let suggested = patchName.isEmpty ? "My patch" : patchName
        guard let url = PatchStore.askWhereToSave(suggestedName: suggested) else { return }
        let name = url.deletingPathExtension().lastPathComponent
        var params: [String: Float] = [:]
        for i in 0..<values.count { params[paramName(i)] = values[i] }
        do {
            try PatchStore.save(name: name, params: params, to: url)
            patchName = name
            edited = false
            refreshPatchList()
        } catch {
            NSAlert(error: error).runModal()
        }
    }

    func loadPatchDialog() {
        guard let url = PatchStore.askWhichToLoad() else { return }
        loadPatch(url)
    }

    func loadPatch(_ url: URL) {
        do {
            let patch = try PatchStore.load(from: url)
            for i in 0..<values.count {
                let v = patch.params[paramName(i)] ?? defaultValue(i)   // older patches: extras keep defaults
                values[i] = v
                dco_set_param_ui(audio.engine, Int32(i), v)
            }
            presetIndex = nil
            patchName = patch.name
            edited = false
        } catch {
            NSAlert(error: error).runModal()
        }
    }

    // MARK: Notes

    func noteDown(_ note: Int) {
        guard (0...127).contains(note), !pressedNotes.contains(note) else { return }
        pressedNotes.insert(note)
        dco_note_on_ui(audio.engine, Int32(note), 100)
    }

    func noteUp(_ note: Int) {
        guard pressedNotes.contains(note) else { return }
        pressedNotes.remove(note)
        dco_note_off_ui(audio.engine, Int32(note))
    }

    func panic() {
        pressedNotes.removeAll()
        keyNotes.removeAll()
        dco_all_notes_off_ui(audio.engine)
    }

    // MARK: Meters and MIDI CC feedback

    private func poll() {
        cpu = dco_cpu_load(audio.engine)
        activeVoices = Int(dco_active_voices(audio.engine))
        let ccCount = dco_midi_ccs_seen(audio.engine)
        if ccCount != lastCcCount {
            // A knob on a MIDI controller moved: pull the engine's values so the faders follow.
            lastCcCount = ccCount
            for p in 0..<values.count {
                let v = dco_param_value(audio.engine, Int32(p))
                if values[p] != v { values[p] = v }
            }
            presetIndex = nil
        }
    }

    // MARK: Computer keyboard

    private func installKeyboardMonitor() {
        keyMonitor = NSEvent.addLocalMonitorForEvents(matching: [.keyDown, .keyUp]) { [weak self] event in
            guard let self = self else { return event }
            if event.modifierFlags.contains(.command) { return event } // keep Cmd+Q etc.
            // Let save/open panels and text fields have their keys.
            if event.window is NSPanel || event.window?.firstResponder is NSText { return event }
            guard let key = event.charactersIgnoringModifiers?.lowercased(), !key.isEmpty else { return event }

            if key == "z" || key == "x" {
                if event.type == .keyDown && !event.isARepeat {
                    self.octave = max(0, min(8, self.octave + (key == "z" ? -1 : 1)))
                }
                return nil
            }
            guard let offset = Self.keyOffsets[key] else { return event }

            if event.type == .keyDown {
                if event.isARepeat { return nil }
                let note = (self.octave + 1) * 12 + offset
                self.keyNotes[key] = note
                self.noteDown(note)
            } else if let note = self.keyNotes.removeValue(forKey: key) {
                self.noteUp(note)
            }
            return nil
        }
        // Don't leave notes hanging if the window loses focus while a key is held.
        resignObserver = NotificationCenter.default.addObserver(
            forName: NSApplication.didResignActiveNotification, object: nil, queue: .main
        ) { [weak self] _ in
            guard let self = self else { return }
            for note in self.keyNotes.values { self.noteUp(note) }
            self.keyNotes.removeAll()
        }
    }
}
