// SPDX-License-Identifier: GPL-3.0-or-later
import AVFoundation
import AudioToolbox
import CoreAudio
import SynthCore

/// Owns the C++ engine and feeds it to the Mac's audio output.
final class SynthAudio {
    /// Pointer to the C++ engine. Lives for the whole app run.
    let engine: OpaquePointer
    let sampleRate: Double

    private let avEngine: AVAudioEngine
    private var source: AVAudioSourceNode?
    private var configObserver: NSObjectProtocol?

    init() {
        let av = AVAudioEngine()
        let outRate = av.outputNode.outputFormat(forBus: 0).sampleRate
        let rate = outRate > 0 ? outRate : 48_000
        avEngine = av
        sampleRate = rate
        engine = dco_create(rate, 6, 2) // 2 = Real quality

        // The render block runs on the real-time audio thread: no allocation, no locks, no Swift objects.
        let e = engine
        let format = AVAudioFormat(standardFormatWithSampleRate: rate, channels: 2)!
        let node = AVAudioSourceNode(format: format) { _, _, frameCount, bufferList in
            let buffers = UnsafeMutableAudioBufferListPointer(bufferList)
            guard buffers.count >= 2,
                  let left = buffers[0].mData?.assumingMemoryBound(to: Float.self),
                  let right = buffers[1].mData?.assumingMemoryBound(to: Float.self)
            else { return noErr }
            dco_render(e, left, right, Int32(frameCount))
            return noErr
        }
        source = node
        avEngine.attach(node)
        avEngine.connect(node, to: avEngine.mainMixerNode, format: format)
        avEngine.mainMixerNode.outputVolume = 1.0

        requestBufferSize(256) // ~5 ms at 48 kHz, for a responsive keyboard

        // Restart if the output device changes (headphones plugged in, etc.).
        configObserver = NotificationCenter.default.addObserver(
            forName: .AVAudioEngineConfigurationChange, object: avEngine, queue: .main
        ) { [weak self] _ in
            self?.requestBufferSize(256)
            self?.start()
        }
        start()
    }

    deinit {
        avEngine.stop()
        dco_destroy(engine)
    }

    func start() {
        guard !avEngine.isRunning else { return }
        avEngine.prepare()
        do { try avEngine.start() } catch { print("Audio failed to start: \(error)") }
    }

    private func requestBufferSize(_ frames: UInt32) {
        guard let unit = avEngine.outputNode.audioUnit else { return }
        var size = frames
        let status = AudioUnitSetProperty(unit, kAudioDevicePropertyBufferFrameSize, kAudioUnitScope_Global, 0,
                                          &size, UInt32(MemoryLayout<UInt32>.size))
        if status != noErr { print("Could not set buffer size (\(status)); using the system default") }
    }
}
