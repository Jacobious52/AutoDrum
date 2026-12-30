import AVFoundation
import CoreImage

struct SavedClip {
  var url: URL
  var seconds: Double
  var notes: [String]
}

// All methods run on one serial movie queue. Nothing here can stall the
// HAL callback. Write directly to H.264/AAC and publish only a closed MP4.
final class ClipWriter {
  private let destination: URL, temp: URL
  private let file: AVAssetWriter
  private let video: AVAssetWriterInput, audio: AVAssetWriterInput
  private let adaptor: AVAssetWriterInputPixelBufferAdaptor
  private let canvas: ClipCanvas
  private let options: ClipOptions
  private var mix: ClipMix
  private var history = StageHistory()
  private(set) var clock: ClipClock
  private var pending: [(host: Double, block: ADClipBlock)] = []
  private var written: Int64 = 0
  private var lastTime = -1.0
  private var gap = 0.0
  private let rate: Int32
  var canAcceptFrame: Bool { video.isReadyForMoreMediaData || file.status != .writing }

  init(to url: URL, rate: Int32, options: ClipOptions, canvas: ClipCanvas) throws {
    guard [44100, 48000, 88200, 96000, 176400, 192000].contains(rate) else {
      throw ClipError("Set your interface to 44.1 or 48 kHz in Audio MIDI Setup to record a video.")
    }
    destination = url
    self.rate = rate
    self.options = options
    self.canvas = canvas
    clock = ClipClock(rate: Double(rate))
    mix = try ClipMix(rate: Double(rate),
                      voiceGain: options.useVoice ? ClipOptions.gain(options.voiceDB) : 0)
    let dir = url.deletingLastPathComponent()
    try FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
    if let bytes = try? dir.resourceValues(forKeys: [.volumeAvailableCapacityKey]).volumeAvailableCapacity,
       bytes < 64_000_000 {
      throw ClipError("Free up some disk space before recording a video.")
    }
    temp = dir.appendingPathComponent(".AutoDrum-\(UUID().uuidString).mp4")
    file = try AVAssetWriter(outputURL: temp, fileType: .mp4)
    file.shouldOptimizeForNetworkUse = true
    file.movieTimeScale = rate
    let w = Int(ClipCanvas.bounds.width), h = Int(ClipCanvas.bounds.height)
    video = AVAssetWriterInput(mediaType: .video, outputSettings: [
      AVVideoCodecKey: AVVideoCodecType.h264, AVVideoWidthKey: w, AVVideoHeightKey: h,
      AVVideoCompressionPropertiesKey: [
        AVVideoAverageBitRateKey: 8_000_000, AVVideoExpectedSourceFrameRateKey: 30,
        AVVideoMaxKeyFrameIntervalKey: 60, AVVideoProfileLevelKey: AVVideoProfileLevelH264HighAutoLevel,
        AVVideoAllowFrameReorderingKey: false,
      ],
      AVVideoColorPropertiesKey: [
        AVVideoColorPrimariesKey: AVVideoColorPrimaries_ITU_R_709_2,
        AVVideoTransferFunctionKey: AVVideoTransferFunction_ITU_R_709_2,
        AVVideoYCbCrMatrixKey: AVVideoYCbCrMatrix_ITU_R_709_2,
      ],
    ])
    video.mediaTimeScale = rate
    audio = AVAssetWriterInput(mediaType: .audio, outputSettings: [
      AVFormatIDKey: kAudioFormatMPEG4AAC, AVNumberOfChannelsKey: 2,
      AVSampleRateKey: rate % 44100 == 0 ? 44100 : 48000, AVEncoderBitRateKey: 256_000,
    ])
    audio.expectsMediaDataInRealTime = true
    video.expectsMediaDataInRealTime = true
    adaptor = AVAssetWriterInputPixelBufferAdaptor(assetWriterInput: video,
      sourcePixelBufferAttributes: [
        kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_32BGRA,
        kCVPixelBufferWidthKey as String: w, kCVPixelBufferHeightKey as String: h,
        kCVPixelBufferIOSurfacePropertiesKey as String: [:] as [String: Any],
      ])
    guard file.canAdd(video), file.canAdd(audio) else {
      throw ClipError("This Mac could not prepare the MP4 encoder.")
    }
    file.add(video)
    file.add(audio)
    guard file.startWriting() else {
      throw file.error ?? ClipError("Could not start recording to Music/AutoDrum.")
    }
    file.startSession(atSourceTime: .zero)
  }

  func addAudio(_ block: inout ADClipBlock) throws {
    let host = try clock.accept(block)
    history.add(&block, at: clock.duration)
    pending.append((host, block))
    guard clock.frames - written < 2 * Int64(rate) else {
      throw ClipError("The movie encoder fell behind the guitar. Check free disk space.")
    }
  }

  func addVoice(_ samples: [Float], host: Double, rate: Double) {
    mix.voice.add(samples, at: host, rate: rate)
  }

  func muteVoice(_ muted: Bool, host: Double) { mix.mute(muted, at: host) }

  private var voiceLag: Double {
    guard options.useVoice, let origin = clock.origin else { return 0 }
    guard let through = mix.voice.through else { return .infinity }
    return max(0, origin + clock.duration - through)
  }

  var waitingForVoice: Bool { voiceLag > 0.002 }

  // Wait for the microphone's timestamp to cover each group of guitar
  // frames. Keep at least 1/4 s for delayed packets and UI mute events.
  // Cap the wait so a failed microphone cannot stop the interface audio.
  @discardableResult
  func drain(final: Bool = false) throws -> Bool {
    guard file.status == .writing else { throw failure }
    let delay = min(1, max(0.25, voiceLag + 0.005))
    let hold = final || !options.useVoice ? 0 : Int64(Double(rate) * delay)
    let end = clock.frames - hold
    while !pending.isEmpty && audio.isReadyForMoreMediaData {
      if !final && written + 1024 > end { break }
      var samples: [Float] = []
      samples.reserveCapacity(4096)
      var count = 0
      while count < pending.count && samples.count < 3584 {
        let blockEnd = Int64(pending[count].block.first) + Int64(pending[count].block.count)
        if blockEnd > end { break }
        let time = pending[count].host
        mix.append(&pending[count].block, at: time, to: &samples)
        count += 1
      }
      if count == 0 { break }
      pending.removeFirst(count)
      guard audio.append(try mix.buffer(samples, first: written)) else { throw failure }
      written += Int64(samples.count / 2)
    }
    return pending.isEmpty
  }

  @discardableResult
  func frame(_ camera: CIImage, host: Double, window: CGImage?) throws -> Bool {
    guard let origin = clock.origin else { return false }
    let time = host - origin
    // A delayed microphone or camera must never move the interface audio.
    // Drop stale exposures and preserve the actual times across a gap.
    guard time.isFinite, time >= -0.010, time <= clock.duration + 0.010,
          time - lastTime > 0.026 else { return false }
    guard file.status == .writing else { throw failure }
    guard video.isReadyForMoreMediaData, let pool = adaptor.pixelBufferPool else { return false }
    var pixel: CVPixelBuffer?
    guard CVPixelBufferPoolCreatePixelBuffer(kCFAllocatorDefault, pool, &pixel) == kCVReturnSuccess,
          let pixel else { return false }
    let position = lastTime < 0 ? 0 : time
    let composited = canvas.composite(camera: camera, options: options, stage: history.at(time),
                                      time: time, window: window)
    canvas.context.render(composited, to: pixel, bounds: ClipCanvas.bounds,
                          colorSpace: CGColorSpace(name: CGColorSpace.itur_709))
    let stamp = CMTime(seconds: position, preferredTimescale: rate)
    guard adaptor.append(pixel, withPresentationTime: stamp) else { throw failure }
    gap = max(gap, time - max(0, lastTime))
    lastTime = position
    return true
  }

  private var failure: Error {
    file.error ?? ClipError("The MP4 encoder stopped. Check disk space and try again.")
  }

  func cancel() {
    if file.status == .writing { file.cancelWriting() }
    try? FileManager.default.removeItem(at: temp)
  }

  func finish(_ done: @escaping (Result<SavedClip, Error>) -> Void) {
    guard lastTime >= 0, written > 0, pending.isEmpty, file.status == .writing else {
      let error = file.error ?? ClipError("No complete video frame with guitar audio. Try a longer clip.")
      cancel()
      done(.failure(error))
      return
    }
    var notes: [String] = []
    if mix.wetPeak < 0.0001 {
      notes.append("No guitar was detected in the video mix. Check MP4 guitar and its meter in Video.")
    }
    if options.useVoice {
      if mix.voice.peak < 0.0001 {
        notes.append("No voice signal was detected. Check the selected microphone.")
      } else if Double(mix.voice.covered) < Double(written) * 0.97 {
        notes.append("Part of the mic audio was unavailable.")
      }
    }
    let end = CMTime(value: written, timescale: rate)
    if max(gap, end.seconds - lastTime) > 0.30 {
      notes.append("The camera skipped some frames. The audio kept running.")
    }
    let saved = SavedClip(url: destination, seconds: end.seconds, notes: notes)
    file.endSession(atSourceTime: end)
    video.markAsFinished()
    audio.markAsFinished()
    file.finishWriting { [self] in
      guard file.status == .completed else {
        let problem = failure
        cancel()
        done(.failure(problem))
        return
      }
      do {
        try FileManager.default.moveItem(at: temp, to: destination)
        done(.success(saved))
      } catch {
        // Never overwrite an existing take, even if the system clock changed.
        let backup = destination.deletingLastPathComponent()
          .appendingPathComponent("Recovered \(UUID().uuidString).mp4")
        do {
          try FileManager.default.moveItem(at: temp, to: backup)
          var recovered = saved
          recovered.url = backup
          done(.success(recovered))
        } catch {
          done(.failure(ClipError("The movie was written but could not be renamed. It is at \(temp.path).")))
        }
      }
    }
  }
}
