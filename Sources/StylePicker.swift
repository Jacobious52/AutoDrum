import SwiftUI

// The marks come from the engine's opening bar. Groups stay aligned even
// when the shuffle has three subdivisions to another style's four.
private struct KickMap: View {
  let style: DrumStyle
  let selected: Bool

  var body: some View {
    let mask = adKickPattern(Int32(style.id))
    Canvas { context, size in
      let gap: CGFloat = 4
      let width = (size.width - 3 * gap) / 4
      let step = width / CGFloat(style.pulses)
      for i in 0..<(style.pulses * 4) {
        let active = mask & (1 << i) != 0
        let x = CGFloat(i / style.pulses) * (width + gap) + CGFloat(i % style.pulses) * step
        let height: CGFloat = active ? (i % style.pulses == 0 ? 12 : 9) : 4
        let rect = CGRect(x: x, y: (size.height - height) / 2, width: step - 1.5, height: height)
        let color = active ? (selected ? Color.ember : Color(0xc5c8cd)) : Color(0x4c4e53)
        context.fill(Path(roundedRect: rect, cornerRadius: 1.1), with: .color(color))
      }
    }.frame(width: 93, height: 16).accessibilityHidden(true)
  }
}

private struct StyleRow: View {
  let style: DrumStyle
  let selected: Bool
  let choose: () -> Void
  @LocalState private var hover = false

  var body: some View {
    Button(action: choose) {
      HStack(spacing: 6) {
        Text(style.name).font(.system(size: 13, weight: selected ? .semibold : .medium))
          .foregroundStyle(selected ? Color.ember : Color.paper)
          .lineLimit(1).minimumScaleFactor(0.88)
        Spacer(minLength: 0)
        KickMap(style: style, selected: selected)
      }.padding(.horizontal, 10).frame(height: 32)
        .background(selected ? Color(0x422b22) : hover ? Color(0x323438) : Color(0x24262a),
                    in: RoundedRectangle(cornerRadius: 6))
        .overlay(RoundedRectangle(cornerRadius: 6).stroke(selected ? Color.ember.opacity(0.68) : .clear))
        .contentShape(Rectangle())
    }.buttonStyle(.plain)
      .accessibilityLabel(style.name).accessibilityHint(style.detail)
      .accessibilityAddTraits(selected ? .isSelected : [])
      .onHover { hover = $0 }
  }
}

private struct StyleGrid: View {
  let selection: Int
  let choose: (Int) -> Void
  private let columns = Array(repeating: GridItem(.flexible(), spacing: 16), count: 2)

  var body: some View {
    LazyVGrid(columns: columns, spacing: 16) {
      ForEach(DrumStyle.groups) { group in
        VStack(alignment: .leading, spacing: 4) {
          LabelCaps(group.id).padding(.bottom, 3)
          ForEach(group.styles) { style in
            StyleRow(style: style, selected: style.id == selection) { choose(style.id) }
          }
        }
      }
    }
  }
}

private struct StyleBrowser: View {
  @ObservedObject var s: Studio
  @Environment(\.dismiss) private var dismiss

  var body: some View {
    let style = s.settings.drumStyle
    VStack(alignment: .leading, spacing: 16) {
      HStack {
        Heading(title: s.settings.hasSections ? "Verse style" : "Drum styles", icon: "waveform")
        Spacer()
        Text("First bar of kicks").font(.system(size: 12)).foregroundStyle(Color.muted)
        Image(systemName: "chart.bar.xaxis").foregroundStyle(Color.ember)
      }
      StyleGrid(selection: style.id) { s.settings.style = $0 }
      Line()
      VStack(alignment: .leading, spacing: 5) {
        HStack(spacing: 8) {
          Text(style.name).font(.system(size: 16, weight: .semibold))
          Text(style.meter).font(.digits()).foregroundStyle(Color.muted)
          Spacer()
          if s.playing {
            Text(s.stylePending ? "Queued for next bar" : s.audibleStyle.name + " playing")
              .foregroundStyle(Color.signal).font(.system(size: 12, weight: .medium))
          } else if !style.kicksOnly {
            Button("Set \(style.bpm) BPM") { s.setTempo(Double(style.bpm)) }
              .buttonStyle(.plain).font(.system(size: 12.5, weight: .semibold))
              .foregroundStyle(Color.ember).help("Switch to Fixed at the suggested tempo")
          }
        }
        Text(style.detail).font(.system(size: 13)).foregroundStyle(Color.muted)
          .lineSpacing(2).frame(maxWidth: .infinity, minHeight: 36, alignment: .topLeading)
      }
      HStack(spacing: 12) {
        if !s.playing {
          Button { s.mode == .preview ? s.stop() : s.start(.preview) } label: {
            Label(s.mode == .preview ? "End Preview" : "Preview", systemImage: "headphones")
          }.buttonStyle(Tile(active: s.mode == .preview)).disabled(s.requesting)
        }
        Text(s.playing ? "Changes land on beat one. Kicks only resets the clock."
             : "Use [ and ] to compare styles at \(s.tempoText) BPM.")
          .lineLimit(2).font(.system(size: 12)).foregroundStyle(Color.muted)
        Spacer()
        Button("Done") { dismiss() }.keyboardShortcut(.defaultAction)
      }.frame(height: 36)
    }.padding(22).frame(width: 538).foregroundStyle(Color.paper).background(Color.panel)
      .preferredColorScheme(.dark).tint(Color.ember)
  }
}

struct StylePicker: View {
  @ObservedObject var s: Studio
  @LocalState private var open = false

  var body: some View {
    VStack(alignment: .leading, spacing: 8) {
      HStack(spacing: 4) {
        Heading(title: "Drummer", icon: "waveform")
        Spacer()
        SmallButton(icon: "chevron.left", hint: "Previous style ([)") { s.stepStyle(-1) }
          .keyboardShortcut("[", modifiers: [])
        SmallButton(icon: "chevron.right", hint: "Next style (])") { s.stepStyle(1) }
          .keyboardShortcut("]", modifiers: [])
      }
      Button { open = true } label: {
        HStack(spacing: 8) {
          Image(systemName: "square.grid.2x2").foregroundStyle(Color.ember)
          Text(s.settings.drumStyle.name).font(.system(size: 13, weight: .semibold))
          Spacer(minLength: 0)
          Image(systemName: "chevron.up.chevron.down").font(.system(size: 10, weight: .semibold))
            .foregroundStyle(Color.muted)
        }.padding(.horizontal, 12).frame(maxWidth: .infinity, minHeight: 36)
          .background(Color.slot, in: RoundedRectangle(cornerRadius: 7))
          .overlay(RoundedRectangle(cornerRadius: 7).stroke(open ? Color.ember : Color.border))
          .contentShape(Rectangle())
      }.buttonStyle(.plain).popover(isPresented: $open, arrowEdge: .leading) { StyleBrowser(s: s) }
        .accessibilityLabel("Drumming style").accessibilityValue(s.settings.drumStyle.name)
        .help("Browse styles and preview the kit. Use [ and ] to switch styles.")
      Text(s.styleHint).font(.system(size: 12)).foregroundStyle(s.stylePending ? Color.signal : Color.muted)
        .lineLimit(1).minimumScaleFactor(0.85)
    }
  }
}

#if DEBUG
#Preview("Style comparison") {
  StyleGrid(selection: ADStyleGallop) { _ in }
    .padding(22).frame(width: 538).background(Color.panel).preferredColorScheme(.dark)
}
#endif
