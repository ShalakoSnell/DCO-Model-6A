// SPDX-License-Identifier: GPL-3.0-or-later
import CoreMIDI
import Foundation

/// MIDI in and out for talking to the 106. Collects complete SysEx messages from the input.
final class MidiIO {
    struct Endpoint { let ref: MIDIEndpointRef; let name: String }

    let channel: Int // 0-15
    private var client = MIDIClientRef()
    private var outPort = MIDIPortRef()
    private var inPort = MIDIPortRef()
    private var destination: MIDIEndpointRef = 0

    private let lock = NSLock()
    private var sysexBuffer: [UInt8] = []
    private var inSysex = false
    private var inbox: [(time: Date, bytes: [UInt8])] = []
    private(set) var log: [(time: Date, bytes: [UInt8])] = []

    init(channel: Int) throws {
        self.channel = channel
        guard MIDIClientCreateWithBlock("DCO Model 6A measure-rig" as CFString, &client, nil) == noErr else {
            throw RigError("Could not create a CoreMIDI client")
        }
        guard MIDIOutputPortCreate(client, "out" as CFString, &outPort) == noErr else {
            throw RigError("Could not create a MIDI output port")
        }
        // Classic byte-stream input: simplest way to get raw SysEx bytes.
        let status = MIDIInputPortCreateWithBlock(client, "in" as CFString, &inPort) { [weak self] list, _ in
            self?.receive(list)
        }
        guard status == noErr else { throw RigError("Could not create a MIDI input port") }
    }

    // MARK: Devices

    static func destinations() -> [Endpoint] {
        (0..<MIDIGetNumberOfDestinations()).map { Endpoint(ref: MIDIGetDestination($0), name: displayName(MIDIGetDestination($0))) }
    }

    static func sources() -> [Endpoint] {
        (0..<MIDIGetNumberOfSources()).map { Endpoint(ref: MIDIGetSource($0), name: displayName(MIDIGetSource($0))) }
    }

    static func displayName(_ obj: MIDIObjectRef) -> String {
        var name: Unmanaged<CFString>?
        if MIDIObjectGetStringProperty(obj, kMIDIPropertyDisplayName, &name) == noErr, let s = name?.takeRetainedValue() {
            return s as String
        }
        return "(unnamed)"
    }

    /// Picks the MIDI port the 106 is on: by name if given, else the only real one, else asks.
    func choosePorts(nameFilter: String?) throws {
        let dest = try Self.pick(Self.destinations(), kind: "MIDI output (to the 106)", filter: nameFilter)
        let src = try Self.pick(Self.sources(), kind: "MIDI input (from the 106)", filter: nameFilter)
        destination = dest.ref
        guard MIDIPortConnectSource(inPort, src.ref, nil) == noErr else { throw RigError("Could not listen to \(src.name)") }
        print("MIDI out: \(dest.name)   MIDI in: \(src.name)   channel: \(channel + 1)")
    }

    private static func pick(_ list: [Endpoint], kind: String, filter: String?) throws -> Endpoint {
        if let f = filter?.lowercased(), !f.isEmpty {
            if let match = list.first(where: { $0.name.lowercased().contains(f) }) { return match }
            throw RigError("No \(kind) matching \"\(filter!)\". Run `measure-rig devices` to see the names.")
        }
        let real = list.filter { !$0.name.lowercased().contains("iac") && !$0.name.lowercased().contains("network") }
        if real.count == 1 { return real[0] }
        guard !list.isEmpty else { throw RigError("No \(kind) found. Is the MIDI interface plugged in?") }
        print("Choose the \(kind):")
        for (i, e) in list.enumerated() { print("  \(i + 1). \(e.name)") }
        let answer = Console.ask("Number:")
        guard let n = Int(answer), n >= 1, n <= list.count else { throw RigError("No port chosen") }
        return list[n - 1]
    }

    // MARK: Sending

    func send(_ bytes: [UInt8]) {
        guard destination != 0 else { return }
        let size = 1024
        let buffer = UnsafeMutableRawPointer.allocate(byteCount: size, alignment: 8)
        defer { buffer.deallocate() }
        let list = buffer.bindMemory(to: MIDIPacketList.self, capacity: 1)
        var packet = MIDIPacketListInit(list)
        bytes.withUnsafeBufferPointer { b in
            packet = MIDIPacketListAdd(list, size, packet, 0, b.count, b.baseAddress!)
        }
        MIDISend(outPort, destination, list)
    }

    func noteOn(_ note: Int) { send([0x90 | UInt8(channel), UInt8(note & 0x7F), 100]) }
    func noteOff(_ note: Int) { send([0x80 | UInt8(channel), UInt8(note & 0x7F), 0]) }
    func allNotesOff() {
        send([0xB0 | UInt8(channel), 123, 0])
        for n in 0..<128 { noteOff(n) }
    }

    /// Sends a whole panel setting, spaced out so the 106 can keep up. Sent twice: the verify log
    /// showed the 106 drops bytes under dense MIDI traffic, and repeating a value is harmless.
    func sendPanel(_ panel: Juno106.Panel, layout: Juno106.Layout) {
        let messages = Juno106.messages(for: panel, channel: channel, layout: layout)
        for _ in 0..<2 {
            for m in messages {
                send(m)
                Thread.sleep(forTimeInterval: 0.012)
            }
        }
    }

    // MARK: Receiving

    private func receive(_ list: UnsafePointer<MIDIPacketList>) {
        let dataOffset = MemoryLayout<MIDIPacket>.offset(of: \MIDIPacket.data) ?? 10
        for packet in list.unsafeSequence() {
            let length = Int(packet.pointee.length)
            let base = UnsafeRawPointer(packet) + dataOffset
            for i in 0..<length { feed(base.load(fromByteOffset: i, as: UInt8.self)) }
        }
    }

    private func feed(_ byte: UInt8) {
        if byte >= 0xF8 { return } // real-time bytes can appear anywhere
        if byte == 0xF0 {
            inSysex = true
            sysexBuffer = [byte]
            return
        }
        guard inSysex else { return }
        if byte == 0xF7 {
            sysexBuffer.append(byte)
            let message = sysexBuffer
            inSysex = false
            lock.lock()
            inbox.append((Date(), message))
            log.append((Date(), message))
            lock.unlock()
        } else if byte >= 0x80 {
            inSysex = false // interrupted
        } else {
            sysexBuffer.append(byte)
        }
    }

    /// Throws away anything received so far.
    func clearInbox() {
        lock.lock(); inbox.removeAll(); lock.unlock()
    }

    /// Takes all received messages.
    func takeAll() -> [[UInt8]] {
        lock.lock(); defer { lock.unlock() }
        let all = inbox.map { $0.bytes }
        inbox.removeAll()
        return all
    }

    /// Waits for a message that matches, discarding others. Returns nil on timeout.
    func waitFor(timeout: Double, _ matches: ([UInt8]) -> Bool) -> [UInt8]? {
        let deadline = Date().addingTimeInterval(timeout)
        while Date() < deadline {
            lock.lock()
            if let i = inbox.firstIndex(where: { matches($0.bytes) }) {
                let m = inbox[i].bytes
                inbox.removeFirst(i + 1)
                lock.unlock()
                return m
            }
            lock.unlock()
            Thread.sleep(forTimeInterval: 0.02)
        }
        return nil
    }

    /// After the user moves a control, the 106 may send a burst; keep the last matching one.
    func waitForSettled(timeout: Double, quiet: Double = 0.6, _ matches: ([UInt8]) -> Bool) -> [UInt8]? {
        guard var last = waitFor(timeout: timeout, matches) else { return nil }
        while let next = waitFor(timeout: quiet, matches) { last = next }
        return last
    }
}
