import SwiftUI

private struct SectionOptions: View {
  @ObservedObject var s: Studio
  @Environment(\.dismiss) private var dismiss
  private static let choices = DrumStyle.ordered.filter { !$0.kicksOnly }
  private var names: [String] {
    let partner = s.settings.drumStyle.partner?.name ?? "Lift the kit"
    return ["Auto · " + partner, "Same style · Lift the kit"] + Self.choices.map(\.name)
  }

  private var instructions: String {
    switch s.settings.sections {
    case 1:
      return "Start with your main riff. Open up into chords, dig in or change the picking pattern for a chorus. Return to your riff to bring the verse back. Smart reacts between changes."
    case 4, 8, 16:
      return "Alternate verse and chorus every \(s.settings.sections) bars. The first full bar of drums starts the count. The click stays out of it."
    default:
      return "Smart still reacts to your playing in one style. Choose Listen for guitar-led changes, or a bar count for a regular verse and chorus."
    }
  }
  var body: some View {
    VStack(alignment: .leading, spacing: 15) {
      Heading(title: "Auto sections", icon: "repeat")
      Switcher(names: ["Off", "Listen", "4 bars", "8 bars", "16 bars"], index: Binding(
        get: { Settings.sectionChoices.firstIndex(of: s.settings.sections) ?? 0 },
        set: { s.settings.sections = Settings.sectionChoices[$0] }))
      Text(instructions).font(.system(size: 13)).foregroundStyle(Color.muted)
        .fixedSize(horizontal: false, vertical: true).lineSpacing(2)
      Line()
      HStack(alignment: .top, spacing: 14) {
        VStack(alignment: .leading, spacing: 9) {
          LabelCaps("Verse")
          Text(s.settings.drumStyle.name).font(.system(size: 13, weight: .semibold))
            .lineLimit(1).frame(height: 36)
        }.frame(width: 132, alignment: .leading)
        VStack(alignment: .leading, spacing: 9) {
          LabelCaps("Chorus")
          let index = s.settings.autoPair ? 0 :
            Self.choices.firstIndex { $0.id == s.settings.chorus }.map { $0 + 2 } ?? 1
          Select(name: "Chorus style", value: names[index], items: names) { choice in
            if choice == 0 { s.settings.pairAutomatically() }
            else { s.settings.chorus = choice == 1 ? -1 : Self.choices[choice - 2].id }
          }
        }
      }
      Text("Auto pairs the verse with a chorus. Choose Same style for a lift that keeps the backbeat. Section changes keep your tempo and kick setting.")
        .font(.system(size: 12.5)).foregroundStyle(Color.muted).fixedSize(horizontal: false, vertical: true)
      HStack(spacing: 9) {
        if !s.playing {
          Button { s.mode == .preview ? s.stop() : s.start(.preview) } label: {
            Label(s.mode == .preview ? "End Preview" : "Preview", systemImage: "headphones")
          }.buttonStyle(Tile(active: s.mode == .preview)).disabled(s.requesting)
        }
        Text(s.playing ? (s.settings.sections == 1 ? "Listen changes parts on beat one or three." : "Changes take effect on beat one.") :
               s.settings.sections == 1 ? "Preview demonstrates four bars of each part." : "Preview uses the current tempo.")
          .font(.system(size: 12)).foregroundStyle(Color.muted)
          .fixedSize(horizontal: false, vertical: true)
        Spacer()
        Button("Done") { dismiss() }.keyboardShortcut(.defaultAction)
      }
    }.padding(22).frame(width: 434).foregroundStyle(Color.paper).background(Color.panel)
      .preferredColorScheme(.dark).tint(Color.ember)
  }
}

struct StyleRangeMenu: View {
  @ObservedObject var s: Studio
  var body: some View {
    Menu {
      Picker("Auto style range", selection: $s.settings.styleRange) {
        ForEach(StyleRange.allCases) { range in
          Text(range.name).tag(range)
        }
      }.pickerStyle(.inline)
    } label: {
      HStack(spacing: 6) {
        Image(systemName: "waveform")
        Text(s.settings.styleRange.name)
        Image(systemName: "chevron.down").font(.system(size: 9, weight: .semibold))
      }.font(.system(size: 12, weight: .medium)).padding(.horizontal, 9).frame(height: 28)
        .foregroundStyle(Color.signal)
        .background(Color(0x1d3430), in: RoundedRectangle(cornerRadius: 6))
        .contentShape(Rectangle())
    }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden)
      .help("Choose which styles Auto can play. Turn off Auto style for manual verse and chorus settings.")
      .accessibilityLabel("Auto style range").accessibilityValue(s.settings.styleRange.name)
  }
}

struct SectionButton: View {
  @ObservedObject var s: Studio
  @LocalState private var open = false
  private var caption: String {
    if !s.settings.hasSections { return "Auto sections" }
    if s.meters.section == 0 {
      return s.settings.sections == 1 ? "Sections · Listen" : "Sections · \(s.settings.sections) bars"
    }
    let chorus = s.meters.section == 2
    let part = chorus ? "Chorus" : "Verse"
    if s.meters.sectionQueued {
      return chorus ? "Chorus → Verse" : "Verse → Chorus"
    }
    if s.settings.sections == 1 && s.playing {
      return s.meters.learned ? part + " · Listen" : "Learning riff"
    }
    let length = s.settings.sections == 1 ? 4 : s.settings.sections
    return "\(part) · \(s.meters.sectionBars)/\(length)"
  }
  var body: some View {
    Button { open = true } label: {
      HStack(spacing: 6) {
        Image(systemName: "repeat")
        Text(caption).monospacedDigit().lineLimit(1)
        Image(systemName: "chevron.down").font(.system(size: 9, weight: .semibold))
      }.font(.system(size: 12, weight: .medium)).padding(.horizontal, 9).frame(height: 28)
        .foregroundStyle(s.settings.hasSections ? Color.signal : Color.paper)
        .background(s.settings.hasSections ? Color(0x1d3430) : Color(0x2c2e32),
                    in: RoundedRectangle(cornerRadius: 6))
        .contentShape(Rectangle())
    }.buttonStyle(.plain).disabled(s.settings.kicksOnly)
      .opacity(s.settings.kicksOnly ? 0.5 : 1)
      .help("Auto sections · Let your guitar cue the chorus or alternate every 4, 8 or 16 bars.")
      .accessibilityLabel("Auto sections").accessibilityValue(caption)
      .popover(isPresented: $open) { SectionOptions(s: s) }
  }
}

struct PerformanceControls: View {
  @ObservedObject var s: Studio
  var body: some View {
    HStack(spacing: 18) {
      if s.settings.hasSections && s.busy && s.meters.section != 0 {
        HStack(spacing: 5) {
          Circle().fill(Color.signal).frame(width: 5, height: 5)
          Text(s.audibleStyle.name).lineLimit(1)
        }.foregroundStyle(Color.signal)
      }
      if s.canFill {
        Button(action: s.cueFill) {
          Label(s.meters.fillQueued ? "Fill queued" : "Fill", systemImage: "waveform.path")
            .foregroundStyle(s.meters.fillQueued ? Color.ember : Color.paper)
          Text("F").font(.digits(10)).padding(.horizontal, 4).padding(.vertical, 2)
            .background(Color(0x34363a), in: RoundedRectangle(cornerRadius: 3))
        }.buttonStyle(.plain).keyboardShortcut("f", modifiers: [])
          .help("Cue a fill on the next beat four. Press F again to cancel.")
      }
      if s.playing && !s.settings.kicksOnly {
        Button(action: s.rearm) {
          Label(
            s.settings.usesClick
              ? (s.countIn ? "Restart click" : "Back to click") : "Reset downbeat",
            systemImage: "arrow.counterclockwise")
        }.buttonStyle(.plain).keyboardShortcut("r", modifiers: []).help(
          s.settings.usesClick
            ? "Restart the metronome on beat one (R)" : "Start a new bar with your next pick (R)")
      } else if !s.canFill {
        Text(s.mode == .preview ? "Previewing the kit" : "Click a drum to play it")
      }
    }.font(.system(size: 12, weight: .medium)).foregroundStyle(Color.muted).frame(height: 32)
  }
}
