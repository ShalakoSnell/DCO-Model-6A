// SPDX-License-Identifier: GPL-3.0-or-later
import AVFoundation
import CoreAudio
import Foundation

/// Records from the Mac's default audio input into 24-bit WAV files.
final class Recorder {
    let sampleRate: Double
    let deviceChannels: Int
    let channels: [Int] // zero-based device channels kept in each file
    let deviceName: String

    private let engine: AVAudioEngine
    private let lock = NSLock()
    private var file: AVAudioFile?
    private var peaks: [Float]
    private var framesWritten: Int64 = 0

    /// `channels` are 1-based input numbers as printed on the interface (e.g. [1, 2]).
    init(channels requested: [Int]) throws {
        guard Recorder.requestMicrophoneAccess() else {
            throw RigError("No permission to record. Allow your Terminal app under System Settings → Privacy & Security → Microphone, then run again.")
        }
        let eng = AVAudioEngine()
        engine = eng
        deviceName = Recorder.defaultInputName()
        let input = eng.inputNode
        let format = input.outputFormat(forBus: 0)
        guard format.channelCount > 0, format.sampleRate > 0 else {
            throw RigError("The default audio input (\(deviceName)) has no input channels.")
        }
        sampleRate = format.sampleRate
        deviceChannels = Int(format.channelCount)
        let zeroBased = requested.map { $0 - 1 }.filter { $0 >= 0 && $0 < Int(format.channelCount) }
        channels = zeroBased.isEmpty ? [0] : zeroBased
        peaks = Array(repeating: 0, count: channels.count)

        // All stored properties are set from here on.
        input.installTap(onBus: 0, bufferSize: 4096, format: format) { [weak self] buffer, _ in
            self?.handle(buffer)
        }
        eng.prepare()
        try eng.start()
    }

    deinit {
        engine.inputNode.removeTap(onBus: 0)
        engine.stop()
    }

    var description: String {
        "Audio in: \(deviceName), \(Int(sampleRate)) Hz, recording input\(channels.count > 1 ? "s" : "") "
            + channels.map { String($0 + 1) }.joined(separator: "+")
    }

    // MARK: Files

    func start(url: URL) throws {
        let settings: [String: Any] = [
            AVFormatIDKey: kAudioFormatLinearPCM,
            AVSampleRateKey: sampleRate,
            AVNumberOfChannelsKey: channels.count,
            AVLinearPCMBitDepthKey: 24,
            AVLinearPCMIsFloatKey: false,
            AVLinearPCMIsBigEndianKey: false,
            AVLinearPCMIsNonInterleaved: false,
        ]
        let f = try AVAudioFile(forWriting: url, settings: settings, commonFormat: .pcmFormatFloat32, interleaved: false)
        lock.lock()
        file = f
        framesWritten = 0
        lock.unlock()
    }

    /// Closes the current file; returns its length in seconds.
    @discardableResult
    func stop() -> Double {
        lock.lock()
        let frames = framesWritten
        file = nil // AVAudioFile finishes the WAV header when released
        lock.unlock()
        return Double(frames) / sampleRate
    }

    // MARK: Level meter

    func resetPeaks() {
        lock.lock(); peaks = Array(repeating: 0, count: channels.count); lock.unlock()
    }

    /// Peak per recorded channel in dBFS since the last reset.
    func peaksDb() -> [Double] {
        lock.lock(); defer { lock.unlock() }
        return peaks.map { $0 > 0 ? 20 * log10(Double($0)) : -120 }
    }

    // MARK: Tap (runs on an audio thread)

    private func handle(_ buffer: AVAudioPCMBuffer) {
        guard let data = buffer.floatChannelData else { return }
        let n = Int(buffer.frameLength)
        lock.lock()
        defer { lock.unlock() }
        for (k, ch) in channels.enumerated() {
            var p = peaks[k]
            let src = data[ch]
            for i in 0..<n { p = max(p, abs(src[i])) }
            peaks[k] = p
        }
        guard let file = file,
              let out = AVAudioPCMBuffer(pcmFormat: file.processingFormat, frameCapacity: AVAudioFrameCount(n)),
              let dst = out.floatChannelData else { return }
        out.frameLength = AVAudioFrameCount(n)
        for (k, ch) in channels.enumerated() {
            dst[k].update(from: data[ch], count: n)
        }
        do {
            try file.write(from: out)
            framesWritten += Int64(n)
        } catch {
            print("\nWrite error: \(error)")
        }
    }

    // MARK: System helpers

    private static func requestMicrophoneAccess() -> Bool {
        switch AVCaptureDevice.authorizationStatus(for: .audio) {
        case .authorized:
            return true
        case .notDetermined:
            let done = DispatchSemaphore(value: 0)
            var granted = false
            AVCaptureDevice.requestAccess(for: .audio) { ok in
                granted = ok
                done.signal()
            }
            done.wait()
            return granted
        default:
            return false
        }
    }

    static func defaultInputName() -> String {
        var deviceID = AudioDeviceID(0)
        var size = UInt32(MemoryLayout<AudioDeviceID>.size)
        var address = AudioObjectPropertyAddress(
            mSelector: kAudioHardwarePropertyDefaultInputDevice,
            mScope: kAudioObjectPropertyScopeGlobal,
            mElement: kAudioObjectPropertyElementMain)
        guard AudioObjectGetPropertyData(AudioObjectID(kAudioObjectSystemObject), &address, 0, nil, &size, &deviceID) == noErr
        else { return "unknown device" }

        var name: Unmanaged<CFString>?
        size = UInt32(MemoryLayout<Unmanaged<CFString>?>.size)
        address.mSelector = kAudioObjectPropertyName
        let status = withUnsafeMutablePointer(to: &name) { ptr in
            AudioObjectGetPropertyData(deviceID, &address, 0, nil, &size, ptr)
        }
        guard status == noErr, let cf = name?.takeRetainedValue() else { return "unknown device" }
        return cf as String
    }
}
