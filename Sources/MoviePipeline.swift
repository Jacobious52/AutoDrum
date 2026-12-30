import AVFoundation
import CoreImage

struct MovieUpdate {
  var preview: CGImage?
  var voice: Float
  var seconds: Double
  var micReady: Bool
}

// Runs camera, app and guitar sample handling in timestamp order on a single
// serial queue. The main thread only receives preview frames and UI state.
final class MoviePipeline {
  let queue = DispatchQueue(label: "AutoDrum.movie", qos: .userInitiated,
                            autoreleaseFrequency: .workItem)
  private let engine: ADHandle
  private let update: (MovieUpdate) -> Void
  private let failure: (Error) -> Void
  private lazy var canvas = ClipCanvas()
  private var options: ClipOptions
  private var writer: ClipWriter?
  private var timer: DispatchSourceTimer?
  private var active = true
  private var errorSent = false
  private var windows: [(time: Double, image: CGImage)] = []
  private var latestCamera = 0.0, latestMic = 0.0, lastUpdate = 0.0
  private var lastFrame = 0.0, began = 0.0
  private var micLevel: Float = 0
  private var stage = ClipStage()
  private var ending: Double?
  private var completion: ((Result<SavedClip, Error>) -> Void)?
  private var now: Double { CMClockGetTime(CMClockGetHostTimeClock()).seconds }
  private let blank = CIImage(color: .black).cropped(to: ClipCanvas.bounds)

  init(engine: ADHandle, options: ClipOptions, update: @escaping (MovieUpdate) -> Void,
       failure: @escaping (Error) -> Void) {
    self.engine = engine
    self.options = options
    self.update = update
    self.failure = failure
  }

  func configure(_ options: ClipOptions) {
    queue.async { [weak self] in self?.options = options }
  }

  func muteVoice(_ muted: Bool) {
    let time = now
    queue.async { [weak self] in self?.writer?.muteVoice(muted, host: time) }
  }

  func previewState(_ stage: ClipStage) {
    queue.async { [weak self] in self?.stage = stage }
  }

  func start() {
    queue.async { [self] in
      let timer = DispatchSource.makeTimerSource(queue: queue)
      timer.schedule(deadline: .now(), repeating: .milliseconds(10), leeway: .milliseconds(2))
      timer.setEventHandler { [weak self] in self?.tick() }
      self.timer = timer
      timer.resume()
    }
  }

  func record(to path: URL, rate: Int32) {
    queue.async { [self] in
      do {
        writer = try ClipWriter(to: path, rate: rate, options: options, canvas: canvas)
        began = now
        lastFrame = began
        try pull()
      } catch { report(error) }
    }
  }

  func finish(_ done: @escaping (Result<SavedClip, Error>) -> Void) {
    queue.async { [self] in
      guard writer != nil else {
        done(.failure(ClipError("The video encoder could not start.")))
        return
      }
      completion = done
      ending = now
      tick()
    }
  }

  func close() {
    queue.async { [self] in
      active = false
      timer?.cancel()
      timer = nil
      windows.removeAll()
    }
  }

  private func report(_ error: Error) {
    guard !errorSent, active else { return }
    errorSent = true
    failure(error)
  }

  // Called on queue by the window stream. Copy pixels out of the system
  // surface pool promptly and retain a short history for delayed cameras.
  func window(_ buffer: CMSampleBuffer) {
    guard active, let pixel = buffer.imageBuffer else { return }
    let frame = CIImage(cvPixelBuffer: pixel)
    guard let image = canvas.context.createCGImage(frame, from: frame.extent) else { return }
    let stamp = buffer.presentationTimeStamp.seconds
    let host = abs(stamp - now) < 3 ? stamp : now
    windows.append((host, image))
    while windows.count > 10 || (windows.count > 1 && host - windows[0].time > 0.32) {
      windows.removeFirst()
    }
  }

  // Called on queue by the selected video and voice ports.
  func capture(_ sample: CMSampleBuffer, host: Double, mic: Bool) {
    guard active else { return }
    do {
      if mic {
        let packet = try VoiceTrack.decode(sample)
        latestMic = now
        micLevel = max(micLevel, packet.data.reduce(0) { max($0, abs($1)) })
        writer?.addVoice(packet.data, host: host, rate: packet.rate)
      } else if let pixel = sample.imageBuffer {
        latestCamera = now
        try frame(CIImage(cvPixelBuffer: pixel), at: host)
      }
    } catch { report(error) }
  }

  private func frame(_ camera: CIImage, at host: Double) throws {
    let current = now
    let app = (windows.last { $0.time <= host } ?? windows.first)?.image
    if options.layout.needsWindow && app == nil { return }
    if let writer {
      if try writer.frame(camera, host: host, window: app) { lastFrame = current }
      if current - lastUpdate >= 0.20 { notify(nil, at: current) }
    } else if current - lastUpdate >= 0.065 {
      let preview = canvas.composite(camera: camera, options: options, stage: stage,
                                     time: stage.time, window: app)
      notify(canvas.preview(preview), at: current)
    }
  }

  private func notify(_ image: CGImage?, at time: Double) {
    lastUpdate = time
    update(MovieUpdate(preview: image, voice: micLevel, seconds: writer?.clock.duration ?? 0,
                       micReady: !options.useVoice || time - latestMic < 1))
    micLevel = 0
  }

  private func pull() throws {
    guard let writer else { return }
    var block = ADClipBlock()
    while adClipRead(engine, &block) != 0 { try writer.addAudio(&block) }
    if adClipLost(engine) > 0 {
      throw ClipError("A video audio buffer overflowed. Try closing other recording apps.")
    }
  }

  private func tick() {
    guard active else { return }
    let time = now
    do {
      if writer != nil { try pull() }
      if options.layout == .app, ending == nil {
        // A static settings window may produce no new display samples.
        // Repeat its last state against the audio clock at movie cadence.
        try frame(blank, at: time)
      }
      if let end = ending, let done = completion, let movie = writer {
        // Continue to accept late exposures and microphone packets. Only
        // media inside the already closed audio interval is eligible.
        if time - end < 0.28 || (movie.waitingForVoice && time - end < 1) {
          try movie.drain()
          return
        }
        if try movie.drain(final: true) {
          close()
          active = false
          writer = nil
          completion = nil
          movie.finish(done)
        } else if time - end > 5 {
          throw ClipError("Timed out closing the MP4. Check free disk space.")
        }
        return
      }
      try writer?.drain()
      if writer != nil && time - lastFrame > 2 {
        throw ClipError("No video frames arrived. Check the camera or show the AutoDrum window.")
      }
      if options.layout.needsCamera, latestCamera > 0, time - latestCamera > 2 {
        throw ClipError("The camera stopped responding.")
      }
      if options.useVoice && latestMic > 0 && time - latestMic > 2 {
        throw ClipError("The voice mic disconnected. Check the mic or turn Voice off.")
      }
    } catch {
      if let done = completion {
        writer?.cancel()
        writer = nil
        completion = nil
        close()
        done(.failure(error))
      } else {
        report(error)
      }
    }
  }
}
