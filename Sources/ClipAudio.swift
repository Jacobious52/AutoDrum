import AVFoundation

struct ClipError: LocalizedError {
  let errorDescription: String?
  init(_ message: String) { errorDescription = message }
}

struct ClipOptions: Codable, Equatable {
  enum Layout: String, Codable, CaseIterable {
    case window = "App + camera", kit = "Kit inset", camera = "Camera only", app = "App only"
    var needsWindow: Bool { self == .window || self == .app }
    var needsCamera: Bool { self != .app }
  }
  var layout: Layout = .window
  var left = false, mirror = false
  var largeCamera = false
  var guitarDB = 0.0, drumsDB = -3.0, voiceDB = 0.0
  // Keep the existing hardware trim when switching to the louder amp.
  private var savedAmpDB: Double?
  var ampDB: Double {
    get { savedAmpDB ?? -6 }
    set { savedAmpDB = max(-36, min(18, newValue)) }
  }
  var cameraID = "", voiceID = ""
  var useVoice = false
  static func gain(_ db: Double) -> Float { Float(pow(10, db / 20)) }
}

// Derive movie time from the actual input sample count. Smooth the small
// difference between the device oscillator and the host clock. Camera and
// mic PTS are converted to that same host clock, never timed at delivery.
struct ClipClock {
  let rate: Double
  private(set) var origin: Double?
  private(set) var frames: Int64 = 0
  var duration: Double { Double(frames) / rate }

  mutating func accept(_ block: ADClipBlock) throws -> Double {
    guard block.count > 0, block.count <= AD_CLIP_FRAMES, block.first == frames else {
      throw ClipError("Guitar audio skipped samples. Check the interface and try a larger buffer.")
    }
    frames += Int64(block.count)
    let host = CMClockMakeHostTimeFromSystemUnits(block.hostEnd).seconds
    let measured = host - duration
    if let prior = origin {
      let error = measured - prior
      guard abs(error) < 0.20 else {
        throw ClipError("The audio device stopped delivering continuous sound.")
      }
      let adjustment = min(0.005, max(-0.005, error)) * Double(block.count) / (rate * 0.5)
      origin = prior + adjustment
    } else {
      origin = measured
    }
    return (origin ?? measured) + duration - Double(block.count) / rate
  }
}

// Timestamped, mono voice from the explicitly selected microphone.
// Its sample clock is independent of the guitar interface. Keep enough
// history to tolerate camera and mic buffers arriving out of order.
struct VoiceTrack {
  private struct Packet {
    var start: Double, rate: Double, data: [Float]
    var end: Double { start + Double(data.count) / rate }
  }
  private var packets: [Packet] = []
  private(set) var peak: Float = 0
  private(set) var covered = 0
  var through: Double? { packets.last?.end }

  mutating func add(_ data: [Float], at time: Double, rate: Double) {
    guard !data.isEmpty, rate > 0, time.isFinite else { return }
    if let last = packets.last, time <= last.start { return }
    packets.append(Packet(start: time, rate: rate, data: data))
    while let first = packets.first, first.end < time - 2.5 { packets.removeFirst() }
  }

  mutating func sample(at time: Double) -> Float {
    while packets.count > 1 && packets[1].start <= time { packets.removeFirst() }
    guard let p = packets.first else { return 0 }
    let t = (time - p.start) * p.rate
    guard t >= 0, t < Double(p.data.count) else { return 0 }
    let a = Int(t), b = min(a + 1, p.data.count - 1)
    let x = p.data[a] + (p.data[b] - p.data[a]) * Float(t - Double(a))
    covered += 1
    let value = x.isFinite ? x : 0
    peak = max(peak, abs(value))
    return value
  }

  // AVCaptureAudioDataOutput is configured for mono Float PCM.
  static func decode(_ buffer: CMSampleBuffer) throws -> (data: [Float], rate: Double) {
    guard let desc = buffer.formatDescription,
      let format = CMAudioFormatDescriptionGetStreamBasicDescription(desc)?.pointee,
      format.mFormatID == kAudioFormatLinearPCM,
      format.mFormatFlags & kAudioFormatFlagIsFloat != 0, format.mBitsPerChannel == 32,
      format.mChannelsPerFrame == 1, format.mSampleRate > 0,
      let bytes = buffer.dataBuffer, buffer.numSamples > 0
    else { throw ClipError("The voice microphone did not supply mono PCM. Try another mic.") }
    var data = [Float](repeating: 0, count: buffer.numSamples)
    let status = data.withUnsafeMutableBytes { p in
      CMBlockBufferCopyDataBytes(bytes, atOffset: 0, dataLength: p.count, destination: p.baseAddress!)
    }
    guard status == noErr else { throw ClipError("Could not read the voice microphone.") }
    return (data, format.mSampleRate)
  }
}

struct ClipMix {
  let rate: Double, voiceGain: Float
  var voice = VoiceTrack()
  private var gain: Float = 1
  private var muted = false
  private var opened = -Double.infinity
  private var switches: [(time: Double, mute: Bool)] = []
  private let release: Float
  private(set) var wetPeak: Float = 0
  private let format: CMAudioFormatDescription

  init(rate: Double, voiceGain: Float) throws {
    self.rate = rate
    self.voiceGain = voiceGain
    release = Float(1 - exp(-1 / (rate * 0.055)))
    guard let pcm = AVAudioFormat(
      commonFormat: .pcmFormatFloat32, sampleRate: rate, channels: 2, interleaved: true)
    else { throw ClipError("The guitar interface uses an unsupported recording format.") }
    format = pcm.formatDescription
  }

  mutating func mute(_ value: Bool, at host: Double) {
    switches.append((host, value))
  }

  // The mix trails capture. Apply a mic toggle at
  // its actual click time, with a short fade on the audible side only.
  private mutating func narration(at time: Double) -> Float {
    if voiceGain == 0 { return 0 }
    while let event = switches.first, time >= event.time {
      muted = event.mute
      if !muted { opened = event.time }
      switches.removeFirst()
    }
    let sample = voice.sample(at: time)
    if muted { return 0 }
    let edge = min(time - opened, (switches.first?.time ?? .infinity) - time)
    return voiceGain * sample * Float(min(1, edge / 0.004))
  }

  mutating func append(_ block: inout ADClipBlock, at host: Double, to samples: inout [Float]) {
    wetPeak = max(wetPeak, block.wetPeak)
    let n = Int(block.count)
    withUnsafeBytes(of: &block.samples) { bytes in
      let mix = bytes.bindMemory(to: Float.self)
      for i in 0..<n {
        let v = narration(at: host + Double(i) / rate)
        let l = mix[2 * i] + v, r = mix[2 * i + 1] + v
        // One linked limiter on the final sum. Leave room for AAC peaks.
        let peak = max(0.90, abs(l), abs(r))
        gain = min(gain + release * (1 - gain), 0.90 / peak)
        samples.append(l * gain)
        samples.append(r * gain)
      }
    }
  }

  func buffer(_ samples: [Float], first: Int64) throws -> CMSampleBuffer {
    let size = samples.count * MemoryLayout<Float>.stride
    var storage: CMBlockBuffer?
    guard CMBlockBufferCreateWithMemoryBlock(
      allocator: kCFAllocatorDefault, memoryBlock: nil, blockLength: size,
      blockAllocator: kCFAllocatorDefault, customBlockSource: nil, offsetToData: 0,
      dataLength: size, flags: 0, blockBufferOut: &storage) == noErr,
      let storage
    else { throw ClipError("Could not allocate the recording audio buffer.") }
    let result = samples.withUnsafeBytes {
      CMBlockBufferReplaceDataBytes(with: $0.baseAddress!, blockBuffer: storage,
                                    offsetIntoDestination: 0, dataLength: size)
    }
    var out: CMSampleBuffer?
    let pts = CMTime(value: first, timescale: Int32(rate))
    guard result == noErr, CMAudioSampleBufferCreateReadyWithPacketDescriptions(
      allocator: kCFAllocatorDefault, dataBuffer: storage, formatDescription: format,
      sampleCount: samples.count / 2, presentationTimeStamp: pts,
      packetDescriptions: nil, sampleBufferOut: &out) == noErr, let out
    else { throw ClipError("Could not package the recording audio.") }
    return out
  }
}
