// Offline capture fixture. No camera, mic or audio device is opened.
import AVFoundation
import CoreImage

@main
struct ClipTests {
  static let rate = CommandLine.arguments.count > 2 ? Int(CommandLine.arguments[2])! : 48000
  static let start = 1000.0
  static func host(_ t: Double) -> UInt64 {
    CMClockConvertHostTimeToSystemUnits(CMTime(seconds: start + t, preferredTimescale: 1_000_000_000))
  }
  static func fill(_ block: inout ADClipBlock, _ i: Int) {
    block.first = UInt64(i)
    block.count = UInt32(min(128, 4 * rate - i))
    let end = Double(i + Int(block.count)) / Double(rate)
    block.hostEnd = host(end + sin(12 * end) * 0.0002)
    block.tempo = 75
    block.progress = Float(end.truncatingRemainder(dividingBy: 3.2) / 3.2)
    block.bar = 1 + Int32(end / 3.2)
    block.status = 5
    block.section = end >= 3.2 ? 2 : 1
    block.style = Int32(block.section == 1 ? ADStyleShuffle : ADStyleBritish)
    block.pedal = 3
    block.lead = end >= 2 ? 1 : 0
    block.hits.0 = UInt32(end / 0.4)
    block.hits.1 = UInt32((end + 0.4) / 0.8)
    block.hits.2 = UInt32(end / 0.2)
    block.wetPeak = 0.2
    withUnsafeMutableBytes(of: &block.samples) { raw in
      let data = raw.bindMemory(to: Float.self)
      for j in 0..<Int(block.count) {
        let t = Double(i + j) / Double(rate)
        if (i + j) % rate < rate / 8 {
          data[j * 2] = Float(0.25 * sin(2 * Double.pi * 400 * t))
          data[j * 2 + 1] = Float(0.2 * sin(2 * Double.pi * 800 * t))
        }
      }
    }
  }

  static func main() {
    do { try run() } catch {
      FileHandle.standardError.write(Data((error.localizedDescription + "\n").utf8))
      exit(1)
    }
  }

  // Exercise the same audio buffer decoder used by AVCaptureAudioDataOutput.
  static func microphone(_ data: [Float], host: Double) throws -> CMSampleBuffer {
    let format = AVAudioFormat(commonFormat: .pcmFormatFloat32, sampleRate: 44100,
                               channels: 1, interleaved: true)!
    var block: CMBlockBuffer?
    let bytes = data.count * MemoryLayout<Float>.stride
    let status = CMBlockBufferCreateWithMemoryBlock(allocator: kCFAllocatorDefault,
      memoryBlock: nil, blockLength: bytes, blockAllocator: kCFAllocatorDefault, customBlockSource: nil,
      offsetToData: 0, dataLength: bytes, flags: 0, blockBufferOut: &block)
    guard status == noErr, let block else { throw ClipError("Missing test buffer") }
    let copied = data.withUnsafeBytes { p in
      CMBlockBufferReplaceDataBytes(with: p.baseAddress!, blockBuffer: block,
                                    offsetIntoDestination: 0, dataLength: bytes)
    }
    var sample: CMSampleBuffer?
    let result = CMAudioSampleBufferCreateReadyWithPacketDescriptions(allocator: kCFAllocatorDefault,
      dataBuffer: block, formatDescription: format.formatDescription, sampleCount: data.count,
      presentationTimeStamp: CMTime(seconds: host, preferredTimescale: 44100),
      packetDescriptions: nil, sampleBufferOut: &sample)
    guard copied == noErr, result == noErr, let sample else { throw ClipError("Invalid test PCM") }
    return sample
  }

  static func clocksAndMix() throws {
    // Record a bar change even if it falls inside the display throttle
    // interval and no new drum hit has been delivered.
    var stage = StageHistory()
    var state = ADClipBlock()
    state.section = 1
    state.style = Int32(ADStyleShuffle)
    stage.add(&state, at: start)
    state.section = 2
    stage.add(&state, at: start + 0.002)
    state.style = Int32(ADStyleBritish)
    stage.add(&state, at: start + 0.004)
    precondition(stage.at(start + 0.001).section == 1)
    precondition(stage.at(start + 0.003).section == 2 && stage.at(start + 0.003).style == ADStyleShuffle)
    precondition(stage.at(start + 0.005).style == ADStyleBritish)
    var clock = ClipClock(rate: Double(rate))
    var block = ADClipBlock()
    // Fifteen minutes of 90 ppm device drift plus callback jitter.
    let distance = Double(128) / Double(rate)
    block.count = 128
    var worst = 0.0
    for i in 0..<(900 * rate / 128) {
      let t = Double(i + 1) * distance
      block.first = UInt64(i * 128)
      block.hostEnd = host(t * 1.00009 + 0.0006 * sin(65 * t))
      let mapped = try clock.accept(block)
      worst = max(worst, abs(mapped - (start + t * 1.00009 - distance)))
    }
    precondition(worst < 0.0004)
    do {
      _ = try clock.accept(block)
      preconditionFailure("Accepted a repeated block")
    } catch is ClipError {}
    var mix = try ClipMix(rate: Double(rate), voiceGain: 1)
    mix.voice.add([Float](repeating: 0.80, count: 128), at: start, rate: Double(rate))
    block.samples.0 = 1.6
    block.samples.1 = 0.4
    var samples: [Float] = []
    mix.append(&block, at: start, to: &samples)
    precondition(samples.allSatisfy { abs($0) < 0.901 })
    precondition(abs(samples[0] - 2 * samples[1]) < 0.0001)
    // Exercise mute and unmute inside the writer holdback window.
    let rate = 48000 // Fixed sample offsets for the mute ramp test only.
    var live = try ClipMix(rate: Double(rate), voiceGain: 1)
    live.voice.add([Float](repeating: 0.2, count: 1024), at: start, rate: Double(rate))
    live.mute(true, at: start + 0.005)
    live.mute(false, at: start + 0.014)
    samples = []
    for first in stride(from: 0, to: 1024, by: 128) {
      var part = ADClipBlock()
      part.count = 128
      part.samples.0 = 0.12
      live.append(&part, at: start + Double(first) / Double(rate), to: &samples)
    }
    precondition(samples[1] == 0.2 && samples.last == 0.2)
    for i in 241...671 {
      precondition(samples[2 * i + 1] == 0)
      precondition(samples[2 * i] == (i % 128 == 0 ? 0.12 : 0))
    }
    print(String(format: "Simulated 15-minute clock error ≤ %.2f ms. Linked limiter passed.", worst * 1000))
  }

  static func run() throws {
    try clocksAndMix()
    let canvas = ClipCanvas(resources: URL(fileURLWithPath: "Resources"))
    var options = ClipOptions()
    options.layout = .kit
    options.useVoice = true
    let path = CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : ".build/video/sync.mp4"
    let writer = try ClipWriter(to: URL(fileURLWithPath: path), rate: Int32(rate),
                                options: options, canvas: canvas)
    let image = CIImage(color: CIColor(red: 0.045, green: 0.115, blue: 0.165))
      .cropped(to: ClipCanvas.bounds)
    let flash = CIImage(color: .white).cropped(to: CGRect(x: 100, y: 330, width: 400, height: 400))
    let cue = flash.composited(over: image)
    var nextVoice = 0, nextFrame = 0, total = 0
    var first = 0
    let startTime = CFAbsoluteTimeGetCurrent()
    for i in stride(from: 0, to: 4 * rate, by: 128) {
      var block = ADClipBlock()
      fill(&block, i)
      try writer.addAudio(&block)
      let current = i + Int(block.count)
      // A simulated camera delivers its frames 80 ms late. Drop one
      // exposure entirely. Neither should shift the recorded image.
      if current >= nextFrame * rate / 30 + rate * 8 / 100 && nextFrame < 120 {
        if nextFrame != 21 {
          let t = Double(nextFrame) / 30
          let limit = Date().addingTimeInterval(2)
          while !writer.canAcceptFrame && Date() < limit {
            try writer.drain()
            Thread.sleep(forTimeInterval: 0.002)
          }
          let ok = try autoreleasepool {
            try writer.frame(nextFrame % 30 < 4 ? cue : image, host: start + t, window: nil)
          }
          if ok { total += 1 }
        }
        nextFrame += 1
      }
      // Simulate a 44.1 kHz mic delivering 40 ms packets 420 ms late.
      // It pulses 1/2 s after each flash in both output channels.
      if current >= (nextVoice + 1) * rate / 25 + rate * 42 / 100 || current == 4 * rate {
        repeat {
          let v = (0..<1764).map { k -> Float in
            let t = Double(nextVoice * 1764 + k) / 44100
            let frac = t - floor(t)
            return frac >= 0.5 && frac < 0.625 ? Float(0.15 * sin(2 * Double.pi * 1200 * t)) : 0
          }
          let sample = try microphone(v, host: start + Double(nextVoice) * 0.04)
          let packet = try VoiceTrack.decode(sample)
          writer.addVoice(packet.data, host: sample.presentationTimeStamp.seconds, rate: packet.rate)
          nextVoice += 1
        } while current == 4 * rate && nextVoice < 100
      }
      try writer.drain()
      first += Int(block.count)
    }
    precondition(first == 4 * rate)
    // A real stop drains the camera buffers whose exposure precedes
    // the last audio sample, even when delivery comes after Stop.
    for j in nextFrame..<120 {
      let until = Date().addingTimeInterval(2)
      while !writer.canAcceptFrame && Date() < until {
        try writer.drain()
        Thread.sleep(forTimeInterval: 0.002)
      }
      if try writer.frame(image, host: start + Double(j) / 30, window: nil) { total += 1 }
    }
    let deadline = Date().addingTimeInterval(10)
    while try !writer.drain(final: true) {
      guard Date() < deadline else { throw ClipError("Audio drain timed out") }
      Thread.sleep(forTimeInterval: 0.005)
    }
    let done = DispatchSemaphore(value: 0)
    writer.finish { result in
      switch result {
      case .success(let movie):
        print(movie.url.path, movie.notes)
        if movie.seconds != 4 || !movie.notes.isEmpty { exit(1) }
      case .failure(let err): print(err.localizedDescription); exit(1)
      }
      done.signal()
    }
    precondition(done.wait(timeout: .now() + 15) == .success)
    print("Encoded \(total) exposures in \(CFAbsoluteTimeGetCurrent() - startTime)s")
    precondition(total >= 95)
  }
}
