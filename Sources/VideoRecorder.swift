import AVFoundation
import SwiftUI

@MainActor final class VideoRecorder: NSObject, ObservableObject, NSWindowDelegate {
  enum Phase { case closed, setup, starting, preview, recording, finishing, saved }
  @Published private(set) var phase = Phase.closed
  @Published private(set) var cameras: [AVCaptureDevice] = []
  @Published private(set) var mics: [AVCaptureDevice] = []
  @Published private(set) var image: CGImage?
  @Published private(set) var micLevel = 0.0
  @Published private(set) var seconds = 0
  @Published private(set) var voiceMuted = false
  @Published private(set) var issue: String?
  @Published private(set) var privacy: String?
  @Published private(set) var saved: SavedClip?
  @Published var options: ClipOptions {
    didSet {
      if let data = try? JSONEncoder().encode(options) {
        UserDefaults.standard.set(data, forKey: "clip-options")
      }
      if phase == .preview || phase == .starting {
        if oldValue.useVoice != options.useVoice || oldValue.cameraID != options.cameraID
          || oldValue.voiceID != options.voiceID || oldValue.layout != options.layout {
          // Make device changes explicit, including switching the mic off.
          stopPreview()
        } else {
          pipeline?.configure(options)
        }
      }
    }
  }
  var busy: Bool { phase == .recording || phase == .finishing }
  var usesAudio: Bool { busy || phase == .preview || phase == .starting }
  var canRecord: Bool { phase == .preview && image != nil && micReady && routeReady }
  var camera: AVCaptureDevice? { cameras.first { $0.uniqueID == options.cameraID } }
  var mic: AVCaptureDevice? { mics.first { $0.uniqueID == options.voiceID } }
  var recordingAmp: Bool {
    guard let s = studio else { return false }
    return s.settings.resolvedSource(s.input) == .amp
  }
  var guitarTrim: Double {
    get { recordingAmp ? options.ampDB : options.guitarDB }
    set {
      if recordingAmp { options.ampDB = newValue }
      else { options.guitarDB = newValue }
    }
  }
  var routeReady: Bool {
    guard let s = studio, s.playing else { return false }
    return adClipReady(s.engine) != 0
  }
  var lastClip: URL? {
    guard let path = UserDefaults.standard.string(forKey: "last-movie"),
          FileManager.default.fileExists(atPath: path) else { return nil }
    return URL(fileURLWithPath: path)
  }
  private weak var studio: Studio?
  private weak var window: NSWindow?
  private var panel: NSWindow?
  private var feeder: Camera?
  private var windowFeed: WindowCapture?
  private var pipeline: MoviePipeline?
  private var permissionTask: Task<Void, Never>?
  private var ownsJam = false, micReady = false, quitting = false
  private var generation = 0, nextStage = 0.0

  override init() {
    options = UserDefaults.standard.data(forKey: "clip-options").flatMap {
      try? JSONDecoder().decode(ClipOptions.self, from: $0)
    } ?? ClipOptions()
    super.init()
  }

  func attach(_ s: Studio, to window: NSWindow) {
    studio = s
    self.window = window
  }

  func open() {
    if phase == .recording { finish(); return }
    guard !busy, let s = studio, !s.recording else { return }
    if s.mode == .pads { s.stop() }
    if phase == .closed {
      phase = .setup
      issue = nil
      privacy = nil
      refreshDevices()
    }
    showPanel()
  }

  private func showPanel() {
    guard let s = studio else { return }
    if panel == nil {
      let w = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 938, height: 616),
                       styleMask: [.titled, .closable, .fullSizeContentView],
                       backing: .buffered, defer: false)
      w.title = "AutoDrum Video"
      w.titlebarAppearsTransparent = true
      w.titleVisibility = .hidden
      w.isReleasedWhenClosed = false
      w.isMovableByWindowBackground = true
      w.backgroundColor = NSColor(white: 0.075, alpha: 1)
      w.delegate = self
      let view = NSHostingView(rootView: VideoPanel(s: s, video: self))
      view.sizingOptions = []
      w.contentView = view
      w.center()
      panel = w
    }
    panel?.makeKeyAndOrderFront(nil)
  }

  func refreshDevices() {
    guard !usesAudio else { return }
    cameras = AVCaptureDevice.DiscoverySession(
      deviceTypes: [.builtInWideAngleCamera, .external, .continuityCamera],
      mediaType: .video, position: .unspecified).devices.filter { $0.isConnected }
    mics = AVCaptureDevice.DiscoverySession(
      deviceTypes: [.microphone, .external], mediaType: .audio, position: .unspecified
    ).devices.filter {
      $0.isConnected && $0.uniqueID != studio?.input?.uid
        && $0.localizedName != studio?.input?.name
    }
    if camera == nil {
      let preferred = cameras.first { $0.deviceType == .builtInWideAngleCamera }
      options.cameraID = (preferred ?? cameras.first)?.uniqueID ?? ""
    }
    if mic == nil {
      let builtIn = Set(studio?.devices.filter(\.builtIn).map(\.uid) ?? [])
      let preferred = mics.first { builtIn.contains($0.uniqueID) }
        ?? mics.first { $0.localizedName.localizedCaseInsensitiveContains("MacBook") }
      options.voiceID = (preferred ?? mics.first)?.uniqueID ?? ""
    }
  }

  private func authorize(_ media: AVMediaType) async throws {
    let granted = await Camera.requestAccess(for: media)
    try Task.checkCancellation()
    guard granted else {
      privacy = media == .video ? "Camera" : "Microphone"
      throw ClipError(media == .video
        ? "Allow Camera access for AutoDrum, or select App only."
        : "Allow Microphone access for AutoDrum. macOS also requires it for an audio interface.")
    }
  }

  func preview() {
    guard let s = studio, let window, phase == .setup else { return }
    issue = nil
    privacy = nil
    guard s.input != nil, s.output != nil, !s.recording, s.mode != .preview else {
      issue = "Choose a guitar input and a drum output in the main window."
      return
    }
    if options.layout.needsCamera && camera == nil {
      issue = "Connect a camera and refresh the device list, or choose App only."
      return
    }
    if options.useVoice && mic == nil {
      issue = "Select a voice microphone or turn Voice off."
      return
    }
    phase = .starting
    generation += 1
    let id = generation
    permissionTask = Task { @MainActor [weak self] in
      guard let self else { return }
      do {
        try await authorize(.audio)
        try Task.checkCancellation()
        if options.layout.needsCamera { try await authorize(.video) }
        try Task.checkCancellation()
        if !s.playing {
          s.start(.live)
          ownsJam = s.playing
        }
        guard s.playing, routeReady else {
          throw ClipError("Check the guitar input and output in Audio settings, then restart the jam.")
        }
        let fail: (Error) -> Void = { [weak self] error in
          DispatchQueue.main.async { self?.failed(error, id: id) }
        }
        let pipe = MoviePipeline(engine: s.engine, options: options, update: { [weak self] state in
          DispatchQueue.main.async { self?.receive(state, id: id) }
        }, failure: fail)
        pipeline = pipe
        if options.layout.needsWindow {
          let capture = WindowCapture(output: { [weak pipe] in pipe?.window($0) }, failure: fail)
          windowFeed = capture
          try await capture.start(window: window, queue: pipe.queue)
          try Task.checkCancellation()
        }
        if options.layout.needsCamera || options.useVoice {
          let devices = Camera(output: { [weak pipe] sample, host, mic in
            pipe?.capture(sample, host: host, mic: mic)
          }, failure: fail)
          feeder = devices
          devices.start(camera: options.layout.needsCamera ? camera : nil,
                        mic: options.useVoice ? mic : nil, queue: pipe.queue)
        }
        pipe.start()
        try await Task.sleep(for: .seconds(10))
        if phase == .starting {
          throw ClipError("No preview arrived. Check the camera and voice input, then try again.")
        }
      } catch is CancellationError {
      } catch { failed(error, id: id) }
    }
  }

  private func receive(_ update: MovieUpdate, id: Int) {
    guard id == generation else { return }
    if phase == .starting || phase == .preview {
      micReady = update.micReady
      if let preview = update.preview { image = preview }
      micLevel = max(Double(update.voice), micLevel * 0.73)
      if micReady && image != nil && phase == .starting { phase = .preview }
    }
    if phase == .recording {
      if options.useVoice { micLevel = Double(update.voice) }
      if Int(update.seconds) != seconds { seconds = Int(update.seconds) }
    }
  }

  func reflect(_ meters: Display, settings: Settings) {
    guard (phase == .starting || phase == .preview)
      && (options.layout == .kit || options.layout == .window) else { return }
    let now = ProcessInfo.processInfo.systemUptime
    if now < nextStage { return }
    nextStage = now + 0.05
    var stage = ClipStage(time: now, tempo: meters.tempo, progress: meters.progress, style: meters.style,
                          pedal: meters.style == ADStyleChugs ? 0 : settings.pedal, bar: meters.bar,
                          status: meters.phase, lead: meters.lead)
    stage.section = meters.section
    stage.strikes = meters.flashes.map { now - (1 - $0) * 0.15 }
    pipeline?.previewState(stage)
  }

  func record() {
    guard let s = studio, let pipeline, canRecord else { return }
    let rate = adClipBegin(s.engine, ClipOptions.gain(guitarTrim),
                          ClipOptions.gain(options.drumsDB))
    guard rate != 0 else { issue = "Check the audio interface, then restart the preview."; return }
    let formatter = DateFormatter()
    formatter.locale = Locale(identifier: "en_US_POSIX")
    formatter.dateFormat = "yyyy-MM-dd HH.mm.ss.SSS"
    let url = s.folder.appendingPathComponent("AutoDrum \(formatter.string(from: Date())).mp4")
    seconds = 0
    voiceMuted = false
    phase = .recording
    panel?.orderOut(nil)
    window?.makeKeyAndOrderFront(nil)
    pipeline.record(to: url, rate: rate)
    image = nil
  }

  func toggleVoice() {
    guard phase == .recording && options.useVoice else { return }
    voiceMuted.toggle()
    pipeline?.muteVoice(voiceMuted)
  }

  func finish(stoppingJam: Bool = false) {
    guard let s = studio, let pipeline, phase == .recording else { return }
    phase = .finishing
    adClipEnd(s.engine)
    pipeline.finish { [weak self] result in
      DispatchQueue.main.async { self?.completed(result) }
    }
    endOwnedJam(stoppingJam)
  }

  private func completed(_ result: Result<SavedClip, Error>) {
    tearDown()
    switch result {
    case .success(var clip):
      if let issue { clip.notes.append(issue) }
      saved = clip
      UserDefaults.standard.set(clip.url.path, forKey: "last-movie")
      phase = .saved
    case .failure(let error):
      issue = issue ?? error.localizedDescription
      phase = .setup
    }
    if quitting {
      NSApplication.shared.reply(toApplicationShouldTerminate: true)
    } else {
      showPanel()
    }
  }

  private func failed(_ error: Error, id: Int) {
    guard generation == id, usesAudio, phase != .finishing else { return }
    issue = error.localizedDescription
    if phase == .recording { finish() } else { stopPreview() }
  }

  private func tearDown() {
    generation += 1
    permissionTask?.cancel()
    permissionTask = nil
    feeder?.stop()
    feeder = nil
    windowFeed?.stop()
    windowFeed = nil
    pipeline?.close()
    pipeline = nil
    micLevel = 0
    micReady = false
    image = nil
  }

  private func endOwnedJam(_ stopping: Bool) {
    let stop = ownsJam && !stopping
    ownsJam = false
    if stop { studio?.stop() }
  }

  func stopPreview(stoppingJam: Bool = false) {
    guard phase == .starting || phase == .preview else { return }
    tearDown()
    phase = .setup
    endOwnedJam(stoppingJam)
  }

  func jamStopping() {
    if phase == .recording { finish(stoppingJam: true) }
    else { stopPreview(stoppingJam: true) }
  }

  func prepareToQuit() -> Bool {
    quitting = busy
    return quitting
  }

  func another() {
    phase = .setup
    saved = nil
    issue = nil
    refreshDevices()
  }

  func dismiss() { panel?.close() }

  func windowWillClose(_ notification: Notification) {
    guard !busy else { return }
    stopPreview()
    phase = .closed
    saved = nil
    panel?.contentView = nil
    panel = nil
    window?.makeKeyAndOrderFront(nil)
  }
}
