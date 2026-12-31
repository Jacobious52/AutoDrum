import Foundation

enum StyleRange: Int, CaseIterable, Identifiable {
  case heavyRock = 1, all, metal
  var id: Int { rawValue }
  var name: String {
    switch self {
    case .heavyRock: return "Metal & rock"
    case .all: return "All styles"
    case .metal: return "Metal only"
    }
  }
  var detail: String {
    switch self {
    case .heavyRock: return "Metal, gallops, classic rock, hard rock and punk"
    case .all: return "Adds funk, new wave, blues shuffle and reggae"
    case .metal: return "Heavy and modern metal, including both gallops"
    }
  }
}

func styleClue(_ reason: Int) -> String {
  switch reason {
  case ADSpaced: return "Spaced low accents"
  case ADPocket: return "Syncopated riff"
  case ADMutedRun: return "Tight sixteenths"
  case ADOpenChords: return "Ringing chords"
  case ADStraight: return "Straight pulse"
  case ADForward: return "Long · short · short"
  case ADReverse: return "Short · short · long"
  case ADDrive: return "Driving eighths"
  case ADRapid: return "Fast, even sixteenths"
  case ADSwing: return "Swinging eighths"
  case ADOffbeats: return "Offbeat strums"
  case ADChops: return "Short offbeat accents"
  default: return "Listening for a riff…"
  }
}

// Stable engine IDs, independent of the grouping in the browser. The video
// inset and the main window both use this catalog.
struct DrumStyle: Identifiable, Equatable {
  let id: Int
  let name: String
  let hint: String
  let detail: String
  let bpm: Int

  var kicksOnly: Bool { id == ADStyleChugs }
  var pulses: Int { id == ADStyleShuffle ? 3 : 4 }
  var meter: String { pulses == 3 ? "12/8" : "4/4" }
  var followsPart: Bool { id >= ADStyleRock }

  // A starting pair for hands-free playing. Keep the triplets of a blues
  // shuffle and the space on beat one of a one-drop unless asked to switch.
  var partner: DrumStyle? {
    let target: Int
    switch id {
    case ADStyleBritish, ADStyleReverse, ADStyleGroove, ADStyleMetalcore: target = ADStyleGallop
    case ADStyleGallop: target = ADStyleReverse
    case ADStyleBreakdown: target = ADStyleMetalcore
    case ADStyleBlast, ADStylePunk: target = ADStyleThrash
    case ADStyleThrash, ADStyleHardRock: target = ADStyleBritish
    case ADStyleRock, ADStyleNewWave: target = ADStyleHardRock
    case ADStyleFunk: target = ADStyleNewWave
    default: return nil
    }
    return Self.lookup(target)
  }

  init(_ value: Int, _ name: String, _ hint: String, _ detail: String, _ bpm: Int) {
    id = value
    self.name = name
    self.hint = hint
    self.detail = detail
    self.bpm = bpm
  }

  struct Group: Identifiable {
    let id: String
    let styles: [DrumStyle]
    init(_ title: String, _ styles: [DrumStyle]) {
      id = title
      self.styles = styles
    }
  }
  static let groups = [
    Group("Heavy metal", [
      DrumStyle(ADStyleBritish, "British metal", "NWOBHM · Ride bell and doubles",
                "New Wave of British Heavy Metal. Ride bell accents and short bursts of double kick.", 156),
      DrumStyle(ADStyleGallop, "Gallop", "Long · short · short",
                "One eighth and two sixteenths per beat. The hats open on the strong strokes.", 142),
      DrumStyle(ADStyleReverse, "Reverse gallop", "Short · short · long",
                "Two sixteenths lead into the longer stroke. The ride accents the second half of each beat.", 142),
      DrumStyle(ADStyleThrash, "Thrash", "Fast snare and open hats",
                "Offbeat snare and open hats give fast downpicking a double-time push.", 185),
    ]),
    Group("Rock & pop", [
      DrumStyle(ADStyleRock, "Classic rock", "Straight hats · Snare on 2 and 4",
                "A steady backbeat with eighth-note hats, a kick on three and a pickup into four.", 110),
      DrumStyle(ADStyleHardRock, "Hard rock", "Big quarters and floor tom",
                "Wide cymbal strokes, a deeper snare and floor tom accents leave room for big chords.", 108),
      DrumStyle(ADStylePunk, "Punk", "Driving eighths and open hats",
                "Fast alternating hats with an extra kick after each snare. Short rolls lead back to one.", 188),
      DrumStyle(ADStyleNewWave, "New wave", "Four on the floor · Offbeat hats",
                "A steady kick under bright offbeat hats, a short snare and pitched tom answers.", 124),
    ]),
    Group("Modern metal", [
      DrumStyle(ADStyleMetalcore, "Metalcore", "Backbeat with open hats and ride",
                "Syncopated kicks, open hats and a ride section. Smart follows palm mutes and lightens up on leads.", 156),
      DrumStyle(ADStyleBreakdown, "Breakdown", "Half-time snare and china",
                "China on the beat and a heavy snare on three. Plenty of space for stops and low chugs.", 96),
      DrumStyle(ADStyleBlast, "Blast beat", "Alternating snare and ride",
                "Snare between the eighths, with a ride bell marking the quarter notes.", 188),
      DrumStyle(ADStyleGroove, "Groove", "Pocket with ghost notes",
                "A solid backbeat with quieter snare notes. Half-time leaves more space between the accents.", 105),
    ]),
    Group("Other grooves", [
      DrumStyle(ADStyleFunk, "Funk", "Syncopated kicks and ghost notes",
                "Tight sixteenth-note hats, soft snare taps and a syncopated kick. Raise Intensity for more motion.", 105),
      DrumStyle(ADStyleShuffle, "Blues shuffle", "12/8 · Swinging ride",
                "Three pulses per beat. The ride plays the first and third. BPM counts four big beats per bar.", 92),
      DrumStyle(ADStyleReggae, "Reggae", "One drop · Kick and snare on 3",
                "The hats carry beat one. The kick and a short, high snare land together on three.", 82),
      DrumStyle(ADStyleChugs, "Kicks only", "One kick for each pick attack",
                "Check the guitar threshold with just the kick. Selecting this mode resets the drum clock.", 145),
    ]),
  ]
  static let ordered = groups.flatMap(\.styles)
  private static let byID = Dictionary(uniqueKeysWithValues: ordered.map { ($0.id, $0) })
  static func lookup(_ id: Int) -> DrumStyle { byID[id] ?? byID[ADStyleMetalcore]! }
  func neighbor(_ offset: Int, keepClock: Bool = false) -> DrumStyle {
    let index = Self.ordered.firstIndex { $0.id == id } ?? 0
    let n = Self.ordered.count
    let next = Self.ordered[(index + offset % n + n) % n]
    return keepClock && next.kicksOnly ? next.neighbor(offset < 0 ? -1 : 1) : next
  }
}
