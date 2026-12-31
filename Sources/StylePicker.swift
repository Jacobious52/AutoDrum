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

struct AutoStyleButton: View {
  let active: Bool
  let toggle: () -> Void
  var body: some View {
    Button(action: toggle) {
      HStack(spacing: 6) {
        Image(systemName: active ? "checkmark.circle.fill" : "circle")
          .font(.system(size: 12, weight: .semibold))
        Text("Auto style").font(.system(size: 12, weight: .semibold))
      }.foregroundStyle(active ? Color.signal : Color.paper)
        .padding(.horizontal, 9).frame(height: 28)
        .background(active ? Color(0x1d3430) : Color(0x2c2e32), in: RoundedRectangle(cornerRadius: 6))
        .contentShape(Rectangle())
    }.buttonStyle(.plain).accessibilityLabel("Auto style").accessibilityValue(active ? "On" : "Off")
      .help("Let the guitar choose a style. Turn off to restore your manual arrangement (A).")
  }
}

private struct StyleBrowser: View {
  @ObservedObject var s: Studio
  @Environment(\.dismiss) private var dismiss

  var body: some View {
    let auto = s.settings.autoStyle
    let style = auto ? s.audibleStyle : s.settings.drumStyle
    let listening = auto && s.mode != .preview && (!s.playing || s.countIn || s.meters.tempo == 0)
    VStack(alignment: .leading, spacing: 13) {
      HStack(spacing: 12) {
        AutoStyleButton(active: auto) { s.settings.autoStyle.toggle() }
        Switcher(names: StyleRange.allCases.map(\.name), index: Binding(
          get: { StyleRange.allCases.firstIndex(of: s.settings.styleRange) ?? 0 },
          set: { index in
            var next = s.settings
            next.styleRange = StyleRange.allCases[index]
            next.autoStyle = true
            s.settings = next
          }))
          .accessibilityLabel("Auto style range")
      }
      Text(auto ? s.settings.styleRange.detail + ". Pick a row to go manual." :
             "Choose a range above to let your riff pick the style. Your manual settings stay saved.")
        .font(.system(size: 12)).foregroundStyle(Color.muted).fixedSize(horizontal: false, vertical: true)
      Line()
      HStack {
        Heading(title: s.settings.hasSections ? "Verse style" : "Drum styles", icon: "waveform")
        Spacer()
        Text("First bar of kicks").font(.system(size: 12)).foregroundStyle(Color.muted)
        Image(systemName: "chart.bar.xaxis").foregroundStyle(Color.ember)
      }
      StyleGrid(selection: listening ? -1 : style.id) { s.chooseStyle($0) }
      Line()
      VStack(alignment: .leading, spacing: 5) {
        HStack(spacing: 8) {
          Text(listening ? "Auto style" : style.name).font(.system(size: 16, weight: .semibold))
          if !listening { Text(style.meter).font(.digits()).foregroundStyle(Color.muted) }
          Spacer()
          if auto {
            Text(s.styleHint).foregroundStyle(Color.signal).font(.system(size: 12, weight: .medium))
          } else if s.playing {
            Text(s.stylePending ? "Queued for next bar" : s.audibleStyle.name + " playing")
              .foregroundStyle(Color.signal).font(.system(size: 12, weight: .medium))
          } else if !style.kicksOnly {
            Button("Set \(style.bpm) BPM") { s.setTempo(Double(style.bpm)) }
              .buttonStyle(.plain).font(.system(size: 12.5, weight: .semibold))
              .foregroundStyle(Color.ember).help("Switch to Fixed at the suggested tempo")
          }
        }
        Text(listening ? "Play a few beats. Auto listens for picking patterns, mutes and open chords. It changes styles on beat one and keeps your tempo and kick mode." : style.detail)
          .font(.system(size: 13)).foregroundStyle(Color.muted)
          .lineSpacing(2).frame(maxWidth: .infinity, minHeight: 36, alignment: .topLeading)
      }
      HStack(spacing: 12) {
        if !s.playing {
          Button { s.mode == .preview ? s.stop() : s.start(.preview) } label: {
            Label(s.mode == .preview ? "End Preview" : "Preview", systemImage: "headphones")
          }.buttonStyle(Tile(active: s.mode == .preview)).disabled(s.requesting)
        }
        Text(auto ? (s.playing ? "H holds a style. A restores your manual setup." : "Preview plays Groove. Start Jam listens to your guitar.")
             : s.playing ? "Changes land on beat one. Kicks only resets the clock." :
               "Use [ and ] to compare styles at \(s.tempoText) BPM.")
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

  private var browse: some View {
    Button { open = true } label: {
      HStack(spacing: 6) {
        if s.settings.autoStyle {
          Image(systemName: "waveform").foregroundStyle(Color.signal)
        }
        Text(s.styleTitle).font(.system(size: 13, weight: .semibold)).lineLimit(1).minimumScaleFactor(0.88)
        Spacer(minLength: 0)
        Image(systemName: "chevron.up.chevron.down").font(.system(size: 10, weight: .semibold))
          .foregroundStyle(Color.muted)
      }.padding(.horizontal, 11).frame(maxWidth: .infinity, minHeight: 36)
        .background(Color.slot, in: RoundedRectangle(cornerRadius: 7))
        .overlay(RoundedRectangle(cornerRadius: 7).stroke(open ? Color.ember : Color.border))
        .contentShape(Rectangle())
    }.buttonStyle(.plain).popover(isPresented: $open, arrowEdge: .leading) { StyleBrowser(s: s) }
      .accessibilityLabel("Drumming style").accessibilityValue(s.styleTitle)
      .help("Browse styles or set the Auto range. Use [ and ] to switch manually.")
  }
  var body: some View {
    VStack(alignment: .leading, spacing: 8) {
      HStack(spacing: 4) {
        Heading(title: "Drummer", icon: "waveform")
        Spacer(minLength: 0)
        AutoStyleButton(active: s.settings.autoStyle) { s.settings.autoStyle.toggle() }
          .keyboardShortcut("a", modifiers: [])
      }
      HStack(spacing: 4) {
        browse
        if s.canHoldStyle {
          Button(action: s.toggleStyleHold) {
            Label(s.holdingStyle ? "Held" : "Hold", systemImage: s.holdingStyle ? "lock.fill" : "lock.open")
              .font(.system(size: 12, weight: .semibold))
              .foregroundStyle(s.holdingStyle ? Color.ember : Color.paper)
              .frame(width: 62, height: 36)
              .background(s.holdingStyle ? Color(0x43291f) : Color(0x2c2e32), in: RoundedRectangle(cornerRadius: 7))
              .contentShape(Rectangle())
          }.buttonStyle(.plain).keyboardShortcut("h", modifiers: [])
            .help(s.holdingStyle ? "Resume Auto style (H)" : "Keep this style. Smart still follows your guitar (H).")
        }
        HStack(spacing: 4) {
          SmallButton(icon: "chevron.left", hint: "Previous style ([)") { s.stepStyle(-1) }
            .keyboardShortcut("[", modifiers: [])
          SmallButton(icon: "chevron.right", hint: "Next style (])") { s.stepStyle(1) }
            .keyboardShortcut("]", modifiers: [])
        }.frame(width: s.settings.autoStyle ? 0 : 60)
          .opacity(s.settings.autoStyle ? 0 : 1).allowsHitTesting(!s.settings.autoStyle)
          .accessibilityHidden(s.settings.autoStyle)
      }
      Text(s.styleHint).font(.system(size: 12)).foregroundStyle(s.stylePending ? Color.signal : Color.muted)
        .lineLimit(1).minimumScaleFactor(0.85)
    }
  }
}

#if DEBUG
#Preview("Auto style") {
  HStack {
    AutoStyleButton(active: true) {}
    AutoStyleButton(active: false) {}
  }.padding().background(Color.panel).preferredColorScheme(.dark)
}
#Preview("Style comparison") {
  StyleGrid(selection: ADStyleGallop) { _ in }
    .padding(22).frame(width: 538).background(Color.panel).preferredColorScheme(.dark)
}
#endif
