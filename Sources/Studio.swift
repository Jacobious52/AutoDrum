import AVFoundation
import CoreAudio
import SwiftUI

enum Mode: Int32 {
  case idle = -1
  case pads, preview, live
}
struct Display: Equatable {
  var input = 0.0, output = 0.0, tempo = 0.0, progress = 0.0
  var wet = 0.0, drums = 0.0
  var beat = -1, bar = 0, phase = 0, frames = 0, rate = 0, errors = 0
  var kicks = 0, picks = 0
  var lead = false, fillQueued = false
  var style = 0
  var styleReason = ADListening, nextStyle = -1
  var section = 0, sectionBars = 0
  var feel = ADFeelRiff
  var sectionQueued = false, learned = false
  var flashes = Array(repeating: 0.0, count: 11)
  var counts = Array(repeating: UInt32(0), count: 11)
  var seconds = 0.0
  var pickFlash = 0.0
}

@MainActor final class Studio: ObservableObject {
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
  @Published var preferencesTab = 0
  @Published var showHelp = false
  @Published var showMixer = false
  @Published var showBalance = false
  @Published private(set) var holdingStyle = false
  @Published var settings: Settings {
    didSet {
      if oldValue.autoStyle != settings.autoStyle || oldValue.styleRange != settings.styleRange {
        holdingStyle = false
      }
      apply()
      if let data = try? JSONEncoder().encode(settings) {
        // Keep v1 readable by older builds whose pickers had just six rows.
        UserDefaults.standard.set(data, forKey: "settings-v2")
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
  var fx: Bus? { settings.fxBus(input) }
  var canMixWet: Bool {
    input?.nano == true && fx != nil && input?.id == output?.id && settings.pair == 0
  }
  var monitorNames: [String] {
    var labels = ["Off", "Input", "NAM"]
    if canMixWet { labels.append("Wet") }
    else if input?.nano == false && fx != nil { labels.append("FX") }
    return labels
  }
  var monitorChoice: Int {
    get { monitorNames.indices.contains(settings.monitor) ? settings.monitor : 0 }
    set {
      guard monitorNames.indices.contains(newValue), input?.builtIn == false else { return }
      if newValue == 3 && canMixWet {
        showBalance = true
      } else {
        if settings.monitor == 3 && canMixWet {
          message("For direct sound, turn off Mute Guitar Output on your Nano.", 7)
        } else if newValue == 2 {
          message("Use headphones or monitors. Turn off direct guitar monitoring to avoid doubling.", 7)
        }
        settings.monitor = newValue
      }
    }
  }
  var clipChoices: [GuitarSource] {
    if input == nil || input?.builtIn == true { return [.automatic, .input] }
    return fx == nil ? [.automatic, .input, .amp] : [.automatic, .input, .amp, .fx]
  }
  func sourceName(_ source: GuitarSource) -> String {
    switch source {
    case .automatic: return "Auto · " + sourceName(settings.defaultSource(input))
    case .input: return "Input \(settings.channel + 1)"
    case .amp: return "NAM A2"
    case .fx:
      if input?.nano == true { return "Wet USB 3–4" }
      return "FX return \(fx?.numbers ?? "")"
    }
  }
  var clipLabel: String { sourceName(settings.resolvedSource(input)) }
  var routeLocked: Bool { busy || requesting || video.usesAudio }
  func preferences(_ tab: Int = 0) {
    preferencesTab = tab
    showPreferences = true
  }
  var busy: Bool { mode == .live || mode == .preview }
  var playing: Bool { mode == .live }
  var currentBPM: Double { meters.tempo > 0 ? meters.tempo : settings.referenceBPM }
  var tempoToScale: Double { settings.fixed ? settings.bpm : currentBPM }
  func scaleTempo(_ factor: Double) {
    let target = tempoToScale * factor
    guard (37.5...260).contains(target) else { return }
    taps.removeAll()
    setTempo(target, exact: true)
    if playing {
      let value = target.formatted(.number.precision(.fractionLength(0...1)))
      message("Holding \(value) BPM · Fixed")
    }
  }
  var playingFeel: String {
    if meters.feel == ADFeelSpace { return "Rest · Keeping time" }
    if meters.lead { return "Lead · Holding the groove" }
    switch meters.feel {
    case ADFeelMuted: return "Muted · Tight groove"
    case ADFeelOpen: return "Open · Ringing chords"
    default: return audibleStyle.followsPart ? "Riff · Matching accents" : "Riff · Following picks"
    }
  }
  var displayBPM: Int { Int(currentBPM.rounded()) }
  var tempoText: String {
    let showFraction = meters.phase == 5 || settings.fixed
    if showFraction && abs(Double(displayBPM) - currentBPM) >= 0.05 {
      return String(format: "%.1f", currentBPM)
    }
    return String(displayBPM)
  }
  var countIn: Bool { playing && meters.phase == 6 }
  var audibleStyle: DrumStyle {
    if busy && meters.tempo > 0 { return DrumStyle.lookup(meters.style) }
    return settings.autoStyle ? DrumStyle.lookup(ADStyleGroove) : settings.drumStyle
  }
  var styleTitle: String {
    if !settings.autoStyle { return settings.drumStyle.name }
    if mode == .preview { return audibleStyle.name }
    if !playing { return "Waiting for guitar" }
    if countIn || meters.tempo == 0 { return "Listening…" }
    return audibleStyle.name
  }
  var stylePending: Bool {
    if settings.autoStyle { return playing && !holdingStyle && meters.nextStyle >= 0 }
    let target = meters.section == 2 && settings.hasSections ? settings.chorusStyle : settings.drumStyle
    return playing && !countIn && !settings.kicksOnly && !audibleStyle.kicksOnly
      && audibleStyle.id != target.id
  }
  var canFill: Bool { busy && !countIn && !settings.kicksOnly && meters.tempo > 0 }
  func cueFill() {
    if canFill { adFill(engine) }
  }
  func stepStyle(_ direction: Int) {
    let from = settings.autoStyle ? audibleStyle : settings.drumStyle
    chooseStyle(from.neighbor(direction, keepClock: playing).id)
  }
  func chooseStyle(_ id: Int) {
    var next = settings
    next.autoStyle = false
    next.style = id
    settings = next
  }
  var canHoldStyle: Bool { settings.autoStyle && playing && canFill }
  func toggleStyleHold() {
    guard canHoldStyle else { return }
    holdingStyle.toggle()
    apply()
  }
  var styleHint: String {
    if settings.autoStyle {
      if mode == .preview { return "Preview · Auto listens in a jam" }
      if !playing { return "Changes style on beat one" }
      if countIn || meters.tempo == 0 { return "Waiting for the groove" }
      if holdingStyle { return "Style held · H to resume" }
      if meters.lead { return "Lead · Keeping this style" }
      if meters.feel == ADFeelSpace { return "Rest · Keeping this style" }
      if stylePending { return "Hearing " + DrumStyle.lookup(meters.nextStyle).name + "…" }
      return styleClue(meters.styleReason)
    }
    if stylePending { return "Next bar · Playing " + audibleStyle.name }
    if settings.hasSections && settings.chorus != -1 {
      return "Chorus · " + settings.chorusStyle.name
    }
    if settings.style == ADStyleGroove && (settings.halfTime || (settings.tempoMode == 1 && settings.bpm < 100))
    {
      return "Heavy backbeat on 2 and 4"
    }
    return settings.drumStyle.hint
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
    if mode == .preview { return "\(audibleStyle.name)  ·  \(displayBPM) BPM  ·  [  ] to change styles" }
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
      if meters.phase == 1 { return "Keep playing · Listening for the repeating pulse" }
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
    if settings.monitor == 2 { return "5153  ·  \(AmpSettings.cabinets[settings.amp.cabinet])  ·  Start Jam to hear your guitar" }
    if settings.monitor == 3 { return "FX return \(fx?.numbers ?? "")  ·  Input \(settings.channel + 1) triggers the drums" }
    if settings.monitor == 0 { return "Already hearing your guitar? Leave Off selected. For a guitar plugged straight in, try NAM." }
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
    settings = ["settings-v2", "settings-v1"].lazy.compactMap { key in
      UserDefaults.standard.data(forKey: key).flatMap { try? JSONDecoder().decode(Settings.self, from: $0) }
    }.first ?? Settings.firstJam
    refresh()
    apply()
    let t = Timer(timeInterval: 1 / 30.0, repeats: true) { [weak self] _ in
      MainActor.assumeIsolated { self?.poll() }
    }
    RunLoop.main.add(t, forMode: .common)
    timer = t
  }
  deinit { adDestroy(engine) }
  func apply() { adSet(engine, settings.params(input, holdStyle: holdingStyle)) }
  func refresh() {
    var raw = Array(repeating: ADDevice(), count: 128)
    var preferred: UInt32 = 0
    let n = adDevices(&raw, 128, &preferred)
    // Drivers may describe inputs as Instrument, Line, Loopback, etc.
    // Read these labels off the audio thread, once per connected device.
    let found = raw.prefix(Int(n)).map { info -> Device in
      var d = Device(info)
      guard !d.nano && !d.builtIn else { return d }
      if let old = devices.first(where: { $0.uid == d.uid && $0.id == d.id
        && $0.inputs == d.inputs && $0.outputs == d.outputs && $0.rate == d.rate }) {
        d.inputLabels = old.inputLabels
        d.outputLabels = old.outputLabels
      } else {
        func labels(_ count: Int, input: Bool) -> [String] {
          (0..<min(128, count)).map { i in
            var chars = [CChar](repeating: 0, count: 256)
            guard adChannelName(d.id, input ? 1 : 0, Int32(i + 1), &chars, 256) != 0 else { return "" }
            return String(cString: chars)
          }
        }
        d.inputLabels = labels(d.inputs, input: true)
        d.outputLabels = labels(d.outputs, input: false)
      }
      return d
    }
    if found == devices && (mode != .idle || (input != nil && output != nil)) { return }
    let oldInput = input, oldOutput = output
    devices = found
    if mode != .idle && (output?.id != activeOutput || output?.outputs != oldOutput?.outputs
      || output?.rate != oldOutput?.rate || (playing && (input?.id != activeInput
        || input?.inputs != oldInput?.inputs || input?.rate != oldInput?.rate))) {
      stop()
      message("Audio device changed. Check your routing before restarting.", 7)
    }
    guard mode == .idle else { return }
    var next = settings
    next.reconcile(found, preferred: preferred)
    if next != settings { settings = next }
    if input?.uid != oldInput?.uid && video.phase == .setup { video.refreshDevices() }
  }
  func chooseInput(_ d: Device) {
    guard !routeLocked else { return }
    if mode == .pads { stop() }
    settings.selectInput(d)
    if video.phase == .setup { video.refreshDevices() }
  }
  func chooseChannel(_ index: Int) {
    guard !routeLocked, let input, input.inputNames.indices.contains(index) else { return }
    if mode == .pads { stop() }
    settings.selectChannel(index, input: input)
  }
  func chooseOutput(_ d: Device) {
    guard !routeLocked else { return }
    if mode == .pads { stop() }
    if settings.monitor == 3 && input?.nano == true && d.id != input?.id { settings.monitor = 0 }
    settings.selectOutput(d)
  }
  func choosePair(_ index: Int) {
    guard !routeLocked, let output, output.outputBuses.indices.contains(index) else { return }
    if mode == .pads { stop() }
    settings.pair = index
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
    m.style = Int(s.style)
    m.styleReason = Int(s.styleReason)
    m.nextStyle = Int(s.nextStyle)
    m.fillQueued = s.fillQueued != 0
    m.section = Int(s.section)
    m.sectionBars = Int(s.sectionBars)
    m.sectionQueued = s.sectionQueued != 0
    m.learned = s.learned != 0
    m.feel = Int(s.feel)
    let slots = Double(4 * DrumStyle.lookup(m.style).pulses)
    m.progress = floor(Double(s.progress) * slots) / slots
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
      preferences()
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
      "Allow AutoDrum in System Settings → Privacy & Security → Microphone. macOS requires this for an audio interface too. Then reopen AutoDrum."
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
    guard let bus = settings.outputBus(dest) else {
      issue = "Select a drum output channel in Audio settings."
      return
    }
    let hardware = fx
    adRoute(engine, Int32(hardware?.first ?? -1), hardware?.stereo == true ? 1 : 0,
            bus.stereo ? 0 : 1, Int32(s.amp.cabinet), s.amp.lite ? 1 : 0)
    apply()
    guard
      adStart(
        engine, newMode.rawValue, input?.id ?? 0, Int32(s.channel), dest.id, Int32(bus.first),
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
    holdingStyle = false
    mode = .idle
    meters = Display()
  }
  func rearm() {
    if holdingStyle {
      holdingStyle = false
      apply()
    }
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
