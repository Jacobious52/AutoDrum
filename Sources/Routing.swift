import CoreAudio
import Foundation

struct Bus: Equatable {
  var first: Int
  var stereo: Bool
  var numbers: String { stereo ? "\(first + 1)–\(first + 2)" : "\(first + 1)" }
  var inputLabel: String { stereo ? "Stereo · Inputs \(numbers)" : "Mono · Input \(numbers)" }
  var outputLabel: String { stereo ? "Outputs \(numbers)" : "Mono · Output \(numbers)" }
}

struct Device: Identifiable, Equatable {
  let id: UInt32
  let uid, name: String
  let inputs, outputs, frames: Int
  let rate: Double
  let transport: UInt32
  var inputLabels = [String](), outputLabels = [String]()
  var nano: Bool { name.localizedCaseInsensitiveContains("Nano Cortex") }
  var builtIn: Bool { transport == kAudioDeviceTransportTypeBuiltIn }
  var isInterface: Bool {
    if nano { return true }
    let external = [kAudioDeviceTransportTypeUSB, kAudioDeviceTransportTypeThunderbolt,
                    kAudioDeviceTransportTypeFireWire, kAudioDeviceTransportTypePCI]
    let microphone = ["microphone", "webcam", "headset", "camera", "airpods"].contains {
      name.localizedCaseInsensitiveContains($0)
    }
    return inputs > 0 && external.contains(transport) && !microphone
  }
  private func labeled(_ title: String, first: Int, labels: [String]) -> String {
    guard labels.indices.contains(first) else { return title }
    let label = labels[first].trimmingCharacters(in: .whitespacesAndNewlines)
    let redundant = ["", "\(first+1)", "channel \(first+1)", "input \(first+1)", "output \(first+1)"]
    if redundant.contains(label.lowercased()) { return title }
    return title + " · " + label
  }
  var inputNames: [String] {
    let labels = ["Dry Input 1", "Dry Input 2", "3   Wet Signal L", "4   Wet Signal R"]
    return (0..<inputs).map {
      if nano && $0 < labels.count { return labels[$0] }
      return labeled("Input \($0 + 1)", first: $0, labels: inputLabels)
    }
  }
  func returnName(_ bus: Bus) -> String {
    labeled(bus.inputLabel, first: bus.first, labels: inputLabels)
  }
  // Pair indices from previous versions remain valid. On the Nano only
  // USB 1–2 bypasses the pedal's guitar processing.
  var outputBuses: [Bus] {
    if outputs < 1 { return [] }
    if nano { return [Bus(first: 0, stereo: outputs >= 2)] }
    return (0..<(outputs / 2)).map { Bus(first: 2 * $0, stereo: true) }
      + (0..<outputs).map { Bus(first: $0, stereo: false) }
  }
  var outputNames: [String] {
    outputBuses.map {
      nano ? "USB \($0.numbers) · Direct playback"
           : labeled($0.outputLabel, first: $0.first, labels: outputLabels)
    }
  }
  func returns(excluding guitar: Int) -> [Bus] {
    if builtIn || inputs < 2 { return [] }
    if nano { return guitar == 0 && inputs >= 4 ? [Bus(first: 2, stereo: true)] : [] }
    let channels = (0..<inputs).filter { $0 != guitar }
    let pairs = channels.filter { $0 + 1 < inputs && $0 + 1 != guitar }
    return channels.map { Bus(first: $0, stereo: false) }
      + pairs.map { Bus(first: $0, stereo: true) }
  }
  var format: String {
    let rateText = String(format: "%g", rate / 1000)
    return "\(inputs) in · \(outputs) out · \(rateText) kHz"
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

enum GuitarSource: Int, Codable {
  case automatic, input, amp, fx
}

struct AmpSettings: Codable, Equatable {
  var drive = 3.0, gate = -57.0, presence = 0.0
  var cabinet = 0
  var lite = false
  static let cabinets = ["4×12 Dual mic", "4×12 Bright", "4×12 Dark"]
}

struct Settings: Codable, Equatable {
  var style = 0, pedal = 1, tempoMode = 0, monitor = 0
  var drumStyle: DrumStyle { DrumStyle.lookup(style) }
  var kicksOnly: Bool { !autoStyle && drumStyle.kicksOnly }
  // Manual arrangements survive switching Auto on and off. A missing
  // preference in a previous install means keep its manual style.
  private var savedAutoStyle: Bool?
  private var savedRange: Int?
  var autoStyle: Bool {
    get { savedAutoStyle ?? false }
    set { savedAutoStyle = newValue }
  }
  var styleRange: StyleRange {
    get { savedRange.flatMap(StyleRange.init(rawValue:)) ?? .heavyRock }
    set { savedRange = newValue.rawValue }
  }
  static var firstJam: Settings {
    var s = Settings()
    s.autoStyle = true
    return s
  }
  private var savedSections: Int?
  private var savedChorus: Int?
  static let sectionChoices = [0, 1, 4, 8, 16]
  var sections: Int {
    get { savedSections ?? 0 }
    set { savedSections = Self.sectionChoices.contains(newValue) ? newValue : 0 }
  }
  // nil follows the selected verse, -1 keeps the kit and lifts its accents.
  var autoPair: Bool { savedChorus == nil }
  mutating func pairAutomatically() { savedChorus = nil }
  var chorus: Int {
    get { savedChorus ?? drumStyle.partner?.id ?? -1 }
    set { savedChorus = (0..<ADStyleCount).contains(newValue) && newValue != ADStyleChugs ? newValue : -1 }
  }
  var hasSections: Bool { !autoStyle && sections != 0 && !kicksOnly }
  var chorusStyle: DrumStyle { chorus == -1 ? drumStyle : DrumStyle.lookup(chorus) }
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
  private var savedAmp: AmpSettings?
  private var savedSource: GuitarSource?
  // Remember a paired interface through a temporary fallback to the
  // Mac speakers. An explicit output selection cancels this preference.
  private var resumePair: String?
  private var returnFirst: Int?
  private var returnStereo: Bool?
  var amp: AmpSettings {
    get { savedAmp ?? AmpSettings() }
    set { savedAmp = newValue }
  }
  var clipSource: GuitarSource {
    get { savedSource ?? .automatic }
    set { savedSource = newValue }
  }
  var fx: Bus? {
    get { returnFirst.map { Bus(first: $0, stereo: returnStereo ?? false) } }
    set {
      returnFirst = newValue?.first
      returnStereo = newValue?.stereo
      if newValue == nil {
        if monitor == 3 { monitor = 0 }
        if clipSource == .fx { clipSource = .automatic }
      }
    }
  }
  func fxBus(_ input: Device?) -> Bus? {
    guard let input else { return nil }
    let choices = input.returns(excluding: channel)
    if input.nano { return choices.first }
    return choices.first { $0 == fx }
  }
  func outputBus(_ output: Device?) -> Bus? {
    guard let buses = output?.outputBuses, buses.indices.contains(pair) else { return nil }
    return buses[pair]
  }
  func defaultSource(_ input: Device?) -> GuitarSource {
    if monitor == 2 && input?.builtIn == false { return .amp }
    if fxBus(input) != nil && (monitor != 1 || input?.nano == true) { return .fx }
    return .input
  }
  func resolvedSource(_ input: Device?) -> GuitarSource {
    if input?.builtIn == true { return .input }
    if clipSource == .automatic || (clipSource == .fx && fxBus(input) == nil) {
      return defaultSource(input)
    }
    return clipSource
  }
  mutating func selectInput(_ d: Device) {
    resumePair = nil
    inputUID = d.uid
    channel = 0
    monitor = 0
    fx = nil
    clipSource = .automatic
    if d.outputs > 0 { selectOutput(d) }
  }
  mutating func selectOutput(_ d: Device) {
    resumePair = nil
    outputUID = d.uid
    pair = 0
  }
  mutating func selectChannel(_ ch: Int, input: Device?) {
    channel = ch
    if fxBus(input) == nil { fx = nil }
  }
  // Run while stopped. Never arm monitoring automatically, especially
  // when a remembered interface was unplugged or an input vanished.
  mutating func reconcile(_ devices: [Device], preferred: UInt32) {
    style = drumStyle.id
    if !(0...3).contains(pedal) { pedal = 1 }
    if !Self.sectionChoices.contains(sections) { sections = 0 }
    if chorus != -1 && (!(0..<ADStyleCount).contains(chorus) || chorus == ADStyleChugs) {
      chorus = -1
    }
    let inputs = devices.filter { $0.inputs > 0 }
    let outputs = devices.filter { $0.outputs > 0 }
    var source = inputs.first { $0.uid == inputUID }
    if source == nil {
      let available = inputs.filter(\.isInterface)
      source = available.first(where: \.nano) ?? available.first { $0.outputs > 0 } ?? available.first
      if let source { selectInput(source) }
    }
    if let source, resumePair == source.uid && source.outputs > 0 { selectOutput(source) }
    var dest = outputs.first { $0.uid == outputUID }
    if dest == nil {
      let pending = source == nil && !inputUID.isEmpty && inputUID == outputUID ? inputUID : resumePair
      dest = outputs.first { $0.uid == source?.uid } ?? outputs.first { $0.id == preferred } ?? outputs.first
      if let dest {
        if !outputUID.isEmpty && outputUID != dest.uid { monitor = 0 }
        selectOutput(dest)
        resumePair = pending
      }
    }
    if let source {
      if !(0..<source.inputs).contains(channel) {
        channel = 0
        monitor = 0
        fx = nil
      }
      if fxBus(source) == nil { fx = nil }
      if source.builtIn || !(0...3).contains(monitor) { monitor = 0 }
      if source.nano && monitor == 3 && source.uid != dest?.uid { monitor = 0 }
    }
    if outputBus(dest) == nil { pair = 0 }
    if !AmpSettings.cabinets.indices.contains(amp.cabinet) { amp.cabinet = 0 }
  }
  var halfTime: Bool { tempoMode == 2 }
  var fixed: Bool { tempoMode == 1 }
  var usesClick: Bool { fixed && metronome && !kicksOnly }
  var referenceBPM: Double { halfTime ? bpm * 0.5 : bpm }
  func params(_ input: Device?, holdStyle: Bool = false) -> ADParams {
    ADParams(
      style: Int32(style), pedal: Int32(pedal), tempoMode: Int32(tempoMode),
      monitor: input?.builtIn == false ? Int32(monitor) : 0, bpm: Float(bpm), threshold: Float(threshold),
      energy: Float(energy / 100), fills: Float(fills / 100), humanize: Float(humanize / 100),
      guitar: Float(monitor == 3 ? pow(10, wetDB / 20) : guitar / 100),
      drums: Float(drums / 100), kick: Float(kick / 100),
      snare: Float(snare / 100), cymbals: Float(cymbals / 100), toms: Float(toms / 100),
      punch: Float(punch / 100), lockTempo: lockTempo ? 1 : 0, metronome: metronome ? 1 : 0,
      clickLevel: Float(clickLevel / 100), clipGuitar: Int32(resolvedSource(input).rawValue),
      ampDrive: Float(amp.drive), ampGate: Float(amp.gate), ampPresence: Float(amp.presence),
      sectionMode: hasSections ? Int32(sections) : 0, chorusStyle: hasSections ? Int32(chorus) : -1,
      autoStyle: Int32(autoStyle ? styleRange.rawValue : ADManual), holdStyle: autoStyle && holdStyle ? 1 : 0)
  }
}
