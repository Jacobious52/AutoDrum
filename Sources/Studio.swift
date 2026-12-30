import AVFoundation
import CoreAudio
import SwiftUI

struct Device: Identifiable, Equatable {
  let id: UInt32
  let uid, name: String
  let inputs, outputs, frames: Int
  let rate: Double
  let transport: UInt32
  var nano: Bool { name.localizedCaseInsensitiveContains("Nano Cortex") }
  var builtIn: Bool { transport == kAudioDeviceTransportTypeBuiltIn }
  var isInterface: Bool {
    nano
      || (inputs > 0 && outputs > 0
        && (transport == kAudioDeviceTransportTypeUSB
          || transport == kAudioDeviceTransportTypeThunderbolt))
  }
  var inputNames: [String] {
    if nano {
      return ["Dry Input 1", "Dry Input 2", "3   Wet Signal L", "4   Wet Signal R"].prefix(inputs)
        .map { $0 }
    }
    return (0..<inputs).map { "Input \($0+1)" }
  }
  var outputNames: [String] {
    if nano { return ["1–2   Direct playback"] }
    if outputs == 1 { return ["Mono"] }
    return (0..<(outputs / 2)).map { "Outputs \(2*$0+1)–\(2*$0+2)" }
  }
  init(_ raw: ADDevice) {
    id = raw.id
    uid = withUnsafeBytes(of: raw.uid) { String(decoding: $0.prefix { $0 != 0 }, as: UTF8.self) }
    name = withUnsafeBytes(of: raw.name) { String(decoding: $0.prefix { $0 != 0 }, as: UTF8.self) }
    inputs = Int(raw.inputs)
    outputs = Int(raw.outputs)
    frames = Int(raw.frames)
    rate = raw.rate
    transport = raw.transport
  }
}

struct Settings: Codable, Equatable {
  var style = 0, pedal = 1, tempoMode = 0, monitor = 0
  var bpm = 140.0, threshold = -40.0, energy = 66.0, fills = 44.0, humanize = 22.0
  var guitar = 54.0, drums = 70.0, kick = 100.0, snare = 100.0, cymbals = 100.0, toms = 100.0
  // Existing settings predate Punch. Keep their mix, routing and other preferences.
  private var savedPunch: Double?
  var punch: Double {
    get { savedPunch ?? 60 }
    set { savedPunch = newValue }
  }
  private var savedWetDB: Double?
  var wetDB: Double {
    get { savedWetDB ?? -9 }
    set { savedWetDB = max(-42, min(0, newValue)) }
  }
  // Optionals let previous installations keep their routing and mix.
  private var savedLockTempo: Bool?
  private var savedMetronome: Bool?
  private var savedClickLevel: Double?
  var lockTempo: Bool {
    get { savedLockTempo ?? true }
    set { savedLockTempo = newValue }
  }
  var metronome: Bool {
    get { savedMetronome ?? true }
    set { savedMetronome = newValue }
  }
  var clickLevel: Double {
    get { savedClickLevel ?? 60 }
    set { savedClickLevel = max(0, min(100, newValue)) }
  }
  var frames = 128, channel = 0, pair = 0
  var inputUID = "", outputUID = ""
  var halfTime: Bool { tempoMode == 2 }
  var fixed: Bool { tempoMode == 1 }
  var usesClick: Bool { fixed && metronome && style != 5 }
  var referenceBPM: Double { halfTime ? bpm * 0.5 : bpm }
  func params(_ muteMonitor: Bool) -> ADParams {
    ADParams(
      style: Int32(style), pedal: Int32(pedal), tempoMode: Int32(tempoMode),
      monitor: muteMonitor ? 0 : Int32(monitor), bpm: Float(bpm), threshold: Float(threshold),
      energy: Float(energy / 100), fills: Float(fills / 100), humanize: Float(humanize / 100),
      guitar: Float(monitor == 3 ? pow(10, wetDB / 20) : guitar / 100),
      drums: Float(drums / 100), kick: Float(kick / 100),
      snare: Float(snare / 100), cymbals: Float(cymbals / 100), toms: Float(toms / 100),
      punch: Float(punch / 100), lockTempo: lockTempo ? 1 : 0, metronome: metronome ? 1 : 0,
      clickLevel: Float(clickLevel / 100))
  }
}

enum Mode: Int32 {
  case idle = -1
  case pads, preview, live
}
struct Display: Equatable {
  var input = 0.0, output = 0.0, tempo = 0.0, progress = 0.0
  var wet = 0.0, drums = 0.0
  var beat = -1, bar = 0, phase = 0, frames = 0, rate = 0, errors = 0
  var kicks = 0, picks = 0
  var lead = false
  var flashes = Array(repeating: 0.0, count: 11)
  var counts = Array(repeating: UInt32(0), count: 11)
  var seconds = 0.0
  var pickFlash = 0.0
}

@MainActor final class Studio: ObservableObject {
  static let styles = KitPart.styles
  static let hints = [
    "Backbeat with open hats and ride", "Half-time snare and china", "Fast snare and open hats",
    "Alternating snare and ride", "Pocket with ghost notes", "One kick for each pick attack",
  ]
  let folder: URL
  let engine: ADHandle
  let video = VideoRecorder()
  @Published var mode = Mode.idle
  @Published var devices: [Device] = []
  @Published var meters = Display()
  @Published var recording = false
  @Published var midi = false
  @Published var requesting = false
  @Published var issue: String?
  @Published var notice: String?
  @Published var showPreferences = false
  @Published var showHelp = false
  @Published var showMixer = false
  @Published var showBalance = false
  @Published var settings: Settings {
    didSet {
      apply()
      if let data = try? JSONEncoder().encode(settings) {
        UserDefaults.standard.set(data, forKey: "settings-v1")
      }
    }
  }
  private var padEnd = 0.0, messageEnd = 0.0, nextRefresh = 0.0
  private var lastCallback: UInt32 = 0
  private var lastSound = 0.0
  private var taps: [Double] = []
  private var timer: Timer?
  private var activeInput: UInt32 = 0, activeOutput: UInt32 = 0
  private var clock: Double { ProcessInfo.processInfo.systemUptime }
  var inputs: [Device] { devices.filter { $0.inputs > 0 } }
  var outputs: [Device] { devices.filter { $0.outputs > 0 } }
  var input: Device? { inputs.first { $0.uid == settings.inputUID } }
  var output: Device? { outputs.first { $0.uid == settings.outputUID } }
  var hasNanoReturn: Bool {
    guard let input else { return false }
    return input.nano && input.inputs >= 4 && settings.channel == 0
  }
  var canMixWet: Bool {
    guard let input, input.nano, input.inputs >= 4, input.id == output?.id else { return false }
    return settings.channel == 0 && settings.pair == 0
  }
  var monitorChoice: Int {
    get { settings.monitor }
    set {
      if newValue == 3 {
        showBalance = true
      } else {
        if settings.monitor == 3 {
          message("For direct sound, turn off Mute Guitar Output on your Nano.", 7)
        }
        settings.monitor = newValue
      }
    }
  }
  var busy: Bool { mode == .live || mode == .preview }
  var playing: Bool { mode == .live }
  var currentBPM: Double { meters.tempo > 0 ? meters.tempo : settings.referenceBPM }
  var displayBPM: Int { Int(currentBPM.rounded()) }
  var tempoText: String {
    let showFraction = meters.phase == 5 || settings.fixed
    if showFraction && abs(Double(displayBPM) - currentBPM) >= 0.05 {
      return String(format: "%.1f", currentBPM)
    }
    return String(displayBPM)
  }
  var countIn: Bool { playing && meters.phase == 6 }
  var styleHint: String {
    if settings.style == 4 && (settings.halfTime || (settings.tempoMode == 1 && settings.bpm < 100))
    {
      return "Heavy backbeat on 2 and 4"
    }
    return Studio.hints[settings.style]
  }
  // Keep the stored Auto and Fixed mode IDs compatible with older versions.
  var tempoChoice: Int {
    get { settings.halfTime ? 1 : settings.tempoMode == 1 ? 2 : 0 }
    set {
      guard newValue != tempoChoice else { return }
      taps.removeAll()
      if newValue == 2 {
        setTempo(currentBPM, exact: true)
        if playing && meters.tempo > 0 { message("Holding \(tempoText) BPM.") }
        return
      }
      var next = settings
      if settings.tempoMode == 1 && settings.bpm <= (newValue == 1 ? 110 : 75) {
        next.bpm = settings.bpm * 2
      }
      next.tempoMode = newValue == 1 ? 2 : 0
      settings = next
      if playing { message("Your next pick starts a new bar.") }
    }
  }
  var status: String {
    if requesting { return "Allow input access" }
    if mode == .preview { return "Preview" }
    if !playing { return input == nil ? "No input" : "Ready" }
    return [
      "Listening", "Finding tempo", "Following", "Fixed tempo", "Following kicks",
      "Tempo locked", "Metronome",
    ][meters.phase]
  }
  var detail: String {
    if let notice { return notice }
    if recording { return "Recording guitar, drums and MIDI" }
    if mode == .preview { return "Previewing a 4/4 riff at \(displayBPM) BPM" }
    if playing {
      if meters.input >= 0.98 { return "Guitar clipping · Lower the input gain" }
      if countIn {
        return "Come in on any beat  ·  Your first pick replaces the click with drums"
      }
      if meters.phase == 0 {
        if meters.picks > 0 {
          return "Ready for the next riff  ·  \(meters.picks) picks  ·  \(meters.kicks) kicks"
        }
        return "Play a riff to start the drums"
      }
      if meters.phase == 1 { return "Keep picking evenly to set the pulse" }
      if meters.phase == 5 || meters.phase == 3 {
        return "\(meters.picks) picks  ·  \(meters.kicks) kicks  ·  Space to stop"
      }
      return "\(meters.picks) picks  ·  \(meters.kicks) kicks"
    }
    if input == nil { return "Connect your interface or select a guitar input" }
    if settings.usesClick {
      return settings.clickLevel == 0 || settings.drums == 0
        ? "Click muted  ·  Check Mixer and Drum level"
        : "Start Jam for the metronome  ·  Play to bring in the kit"
    }
    if canMixWet && settings.monitor == 3 {
      return "Wet guitar from USB 3–4  ·  Keep Mute Guitar Output on while jamming"
    }
    if input?.nano == true && settings.monitor == 0 {
      if output?.nano == true { return "Nano Cortex  ·  Guitar through effects, drums direct" }
      return "Guitar through Nano Cortex  ·  Drums through \(output?.name ?? "selected output")"
    }
    if input?.builtIn == true { return "Use headphones to prevent drum feedback" }
    return "Start a jam, then play your first note"
  }
  init(folder: URL = FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent(
    "Music/AutoDrum", isDirectory: true)
  ) {
    self.folder = folder
    guard let path = Bundle.main.path(forResource: "Forge", ofType: "adk"), let h = adCreate(path)
    else {
      let alert = NSAlert()
      alert.messageText = "The bundled drum kit is missing or damaged."
      alert.runModal()
      exit(1)
    }
    engine = h
    settings =
      UserDefaults.standard.data(forKey: "settings-v1").flatMap {
        try? JSONDecoder().decode(Settings.self, from: $0)
      } ?? Settings()
    refresh()
    apply()
    let t = Timer(timeInterval: 1 / 30.0, repeats: true) { [weak self] _ in
      MainActor.assumeIsolated { self?.poll() }
    }
    RunLoop.main.add(t, forMode: .common)
    timer = t
  }
  deinit { adDestroy(engine) }
  func apply() { adSet(engine, settings.params(input?.builtIn == true)) }
  func refresh() {
    var raw = Array(repeating: ADDevice(), count: 128)
    var preferred: UInt32 = 0
    let n = adDevices(&raw, 128, &preferred)
    let found = raw.prefix(Int(n)).map(Device.init)
    if found == devices && (mode != .idle || (input != nil && output != nil)) { return }
    devices = found
    if mode != .idle && (output?.id != activeOutput || (playing && input?.id != activeInput)) {
      stop()
      message("Audio device disconnected. Check your routing.", 7)
    }
    guard mode == .idle else { return }
    if settings.inputUID.isEmpty,
      let choice = inputs.first(where: { $0.nano }) ?? inputs.first(where: { $0.isInterface })
    {
      chooseInput(choice)
    }
    if settings.outputUID.isEmpty {
      let direct = outputs.first { $0.nano }
      let fallback = outputs.first { $0.id == preferred } ?? outputs.first
      if let choice = (input?.nano == true ? direct : nil) ?? fallback { chooseOutput(choice) }
    }
    if let i = input, settings.channel >= i.inputNames.count { settings.channel = 0 }
    if let o = output, settings.pair >= o.outputNames.count { settings.pair = 0 }
  }
  func chooseInput(_ d: Device) {
    if mode == .pads { stop() }
    settings.inputUID = d.uid
    settings.channel = 0
    settings.monitor = 0
  }
  func chooseOutput(_ d: Device) {
    if mode == .pads { stop() }
    if settings.monitor == 3 && d.id != input?.id { settings.monitor = 0 }
    settings.outputUID = d.uid
    settings.pair = 0
  }
  func message(_ text: String, _ seconds: Double = 3) {
    notice = text
    messageEnd = clock + seconds
  }
  func poll() {
    let time = clock
    if time > nextRefresh {
      nextRefresh = time + 1.5
      refresh()
    }
    if notice != nil && time > messageEnd { notice = nil }
    guard mode != .idle else { return }
    if mode == .pads && time >= padEnd {
      stop()
      return
    }
    let s = adStats(engine)
    if s.callbacks != lastCallback {
      lastCallback = s.callbacks
      lastSound = time
    }
    if time - lastSound > 2.5 {
      stop()
      issue =
        "Audio stopped responding. Check that the selected devices are connected, then try again."
      return
    }
    var m = meters
    // Skip sub-visible changes while idle. The audio callback is independent of drawing.
    m.input = max(Double(s.input), m.input * 0.84)
    m.output = max(Double(s.output), m.output * 0.84)
    if video.usesAudio {
      m.wet = max(Double(s.wet), m.wet * 0.84)
      m.drums = max(Double(s.drums), m.drums * 0.84)
    }
    if m.input < 0.001 { m.input = 0 }
    if m.output < 0.001 { m.output = 0 }
    m.tempo = Double(s.tempo)
    m.progress = floor(Double(s.progress) * 16) / 16
    m.beat = Int(s.beat)
    m.bar = Int(s.bar)
    m.phase = Int(s.status)
    m.lead = s.lead != 0
    m.frames = Int(s.frames)
    m.rate = Int(s.rate)
    m.seconds = floor(s.takeSeconds)
    m.pickFlash = Int(s.picks) != m.picks ? 1 : m.pickFlash * 0.75
    if m.pickFlash < 0.3 { m.pickFlash = 0 }
    m.picks = Int(s.picks)
    withUnsafeBytes(of: s.hits) { bytes in
      let hits = bytes.bindMemory(to: UInt32.self)
      for j in 0..<11 {
        m.flashes[j] = hits[j] != m.counts[j] ? 1 : m.flashes[j] * 0.74
        if m.flashes[j] < 0.02 { m.flashes[j] = 0 }
        m.counts[j] = hits[j]
      }
    }
    m.kicks = Int(m.counts[0])
    m.errors = Int(s.errors)
    if meters != m { meters = m }
    video.reflect(m, settings: settings)
    if recording && s.dropped > 0 { finishRecording() }
    if s.errors > 40 && s.errors * 2 > s.callbacks {
      stop()
      issue =
        "Could not read audio reliably. Check microphone access and the device sample rate, then try a larger buffer."
    }
  }
  func toggle() {
    if busy {
      stop()
      return
    }
    guard input != nil, output != nil else {
      showPreferences = true
      return
    }
    guard !requesting else { return }
    switch AVCaptureDevice.authorizationStatus(for: .audio) {
    case .authorized: start(.live)
    case .notDetermined:
      requesting = true
      AVCaptureDevice.requestAccess(for: .audio) { [weak self] ok in
        DispatchQueue.main.async {
          self?.requesting = false
          if ok { self?.start(.live) } else { self?.denied() }
        }
      }
    default: denied()
    }
  }
  func denied() {
    issue =
      "Allow AutoDrum in System Settings → Privacy & Security → Microphone. macOS requires this for the USB guitar input too. Then reopen AutoDrum."
  }
  func start(_ newMode: Mode) {
    guard !recording else { return }
    if mode != .idle { stop() }
    refresh()
    guard let dest = output else {
      issue = "Select a connected drum output."
      return
    }
    if newMode == .live && input == nil {
      issue = "Select a connected guitar input."
      return
    }
    let s = settings
    apply()
    guard
      adStart(
        engine, newMode.rawValue, input?.id ?? 0, Int32(s.channel), dest.id, Int32(s.pair * 2),
        Int32(s.frames)) != 0
    else {
      issue = String(cString: adError(engine))
      return
    }
    activeInput = input?.id ?? 0
    activeOutput = dest.id
    lastSound = clock
    lastCallback = 0
    notice = nil
    mode = newMode
  }
  func strike(_ drum: Int) {
    if mode == .idle { start(.pads) }
    padEnd = clock + 4.7
    if mode != .idle { adStrike(engine, Int32(drum)) }
  }
  func stop() {
    video.jamStopping()
    if recording { finishRecording() }
    adStop(engine)
    mode = .idle
    meters = Display()
  }
  func rearm() {
    adRearm(engine)
    message(settings.usesClick ? "Metronome restarted" : "Play the next downbeat", 1.6)
  }
  func setTempo(_ val: Double, exact: Bool = false) {
    var next = settings
    next.tempoMode = 1
    next.bpm = max(37.5, min(260, exact ? val : val.rounded()))
    settings = next
  }
  func tap() {
    let t = clock
    if t - (taps.last ?? 0) > 1.8 { taps = [] }
    if t - (taps.last ?? 0) < 0.16 { return }
    taps.append(t)
    if taps.count > 6 { taps.removeFirst() }
    guard taps.count > 1 else {
      message("Tap again to set the tempo", 1.4)
      return
    }
    setTempo(60 * Double(taps.count - 1) / (t - taps[0]))
    message("Tempo set to \(Int(settings.bpm)) BPM", 1.2)
  }
  func toggleMIDI() {
    if adMidi(engine, midi ? 0 : 1) != 0 {
      midi.toggle()
    } else {
      issue = "Could not open the AutoDrum MIDI source."
    }
  }
  func record() {
    if recording {
      finishRecording()
      return
    }
    guard playing, !video.usesAudio else { return }
    let fmt = DateFormatter()
    fmt.dateFormat = "yyyy-MM-dd HH.mm.ss.SSS"
    let dir = folder.appendingPathComponent("Jam " + fmt.string(from: Date()), isDirectory: true)
    do {
      try FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
      if adRecord(engine, dir.path) != 0 {
        recording = true
        notice = nil
      } else {
        issue = "Could not write a new take to Music/AutoDrum."
      }
    } catch { issue = error.localizedDescription }
  }
  func finishRecording() {
    if adEndRecord(engine) != 0 {
      message("Saved guitar, drums and MIDI in Music/AutoDrum", 5)
    } else {
      issue = "The take is incomplete. Check free disk space and the files in Music/AutoDrum."
    }
    recording = false
  }
  func openFolder() {
    do {
      try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
      NSWorkspace.shared.open(folder)
    } catch { issue = error.localizedDescription }
  }
}
