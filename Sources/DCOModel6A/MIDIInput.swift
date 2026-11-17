// SPDX-License-Identifier: GPL-3.0-or-later
import CoreMIDI
import Foundation
import SynthCore

/// Listens to every MIDI source on the Mac (USB keyboards, knob controllers, IAC bus...)
/// and passes channel messages straight to the engine. Reconnects when devices are plugged in or out.
final class MIDIInput {
    private var client = MIDIClientRef()
    private var port = MIDIPortRef()
    private var connected: [MIDIEndpointRef] = []
    private let engine: OpaquePointer

    /// Called on the main thread with the names of the connected sources.
    var onSourcesChanged: (([String]) -> Void)?

    init(engine: OpaquePointer) {
        self.engine = engine

        let clientStatus = MIDIClientCreateWithBlock("DCO Model 6A" as CFString, &client) { [weak self] note in
            if note.pointee.messageID == .msgSetupChanged {
                DispatchQueue.main.async { self?.connectAll() }
            }
        }
        if clientStatus != noErr { print("CoreMIDI client failed: \(clientStatus)"); return }

        let e = engine
        let portStatus = MIDIInputPortCreateWithProtocol(client, "Input" as CFString, ._1_0, &port) { list, _ in
            MIDIInput.handle(list, engine: e)
        }
        if portStatus != noErr { print("CoreMIDI input port failed: \(portStatus)"); return }
    }

    func connectAll() {
        guard port != 0 else { return }
        for src in connected { MIDIPortDisconnectSource(port, src) }
        connected.removeAll()
        var names: [String] = []
        let count = MIDIGetNumberOfSources()
        for i in 0..<count {
            let src = MIDIGetSource(i)
            if src != 0, MIDIPortConnectSource(port, src, nil) == noErr {
                connected.append(src)
                names.append(MIDIInput.displayName(of: src))
            }
        }
        onSourcesChanged?(names)
    }

    private static func displayName(of object: MIDIObjectRef) -> String {
        var name: Unmanaged<CFString>?
        if MIDIObjectGetStringProperty(object, kMIDIPropertyDisplayName, &name) == noErr,
           let value = name?.takeRetainedValue() {
            return value as String
        }
        return "MIDI device"
    }

    /// Runs on CoreMIDI's thread. Messages arrive as Universal MIDI Packets; MIDI 1.0
    /// channel voice messages are type 0x2: 0x2g SS DD DD (group, status, data1, data2).
    private static func handle(_ list: UnsafePointer<MIDIEventList>, engine: OpaquePointer) {
        for packet in list.unsafeSequence() {
            let wordCount = Int(packet.pointee.wordCount)
            var words = packet.pointee.words
            withUnsafeBytes(of: &words) { raw in
                let capacity = raw.count / 4
                var i = 0
                while i < wordCount && i < capacity {
                    let word = raw.load(fromByteOffset: i * 4, as: UInt32.self)
                    let type = word >> 28
                    if type == 0x2 {
                        dco_midi(engine, Int32((word >> 16) & 0xFF), Int32((word >> 8) & 0x7F), Int32(word & 0x7F))
                    }
                    i += wordsInMessage(type)
                }
            }
        }
    }

    private static func wordsInMessage(_ type: UInt32) -> Int {
        switch type {
        case 0x0, 0x1, 0x2, 0x6, 0x7: return 1
        case 0x3, 0x4, 0x8, 0x9, 0xA: return 2
        case 0xB, 0xC: return 3
        default: return 4
        }
    }
}
