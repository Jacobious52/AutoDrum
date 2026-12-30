import SwiftUI

struct InputPanel: View {
  @ObservedObject var s: Studio
  var monitorHint: String {
    if s.input == nil { return "Select an interface or open Setup." }
    if s.input?.builtIn == true { return "Mic input · Use headphones." }
    if s.input?.nano == true { return "Wet guitar stays on the Nano." }
    if let fx = s.fx { return "Direct sound · FX on input \(fx.numbers)" }
    return "Off for direct sound. Try NAM for a guitar plugged straight in."
  }
  var body: some View {
    let ins = s.inputs
    let outs = s.outputs
    let ch = s.input?.inputNames ?? []
    let pairs = s.output?.outputNames ?? []
    VStack(alignment: .leading, spacing: pairs.count > 1 ? 8 : 10) {
      HStack {
        Heading(title: "Guitar", icon: "guitars")
        Spacer()
        Circle().fill(s.meters.pickFlash > 0.3 ? Color.signal : Color(0x44464b)).frame(
          width: 7, height: 7)
        LabelCaps("Pick", s.meters.pickFlash > 0.3 ? .signal : .muted)
      }
      VStack(spacing: 7) {
        Select(
          name: "Guitar input", value: s.input?.name ?? "Select interface", items: ins.map(\.name)
        ) { s.chooseInput(ins[$0]) }
        Select(
          name: "Input channel",
          value: ch.indices.contains(s.settings.channel) ? ch[s.settings.channel] : "Channel",
          items: ch
        ) { s.chooseChannel($0) }
        .disabled(ch.isEmpty)
      }.disabled(s.routeLocked)
      LevelMeter(name: "Input level", level: s.meters.input, threshold: s.settings.threshold)
      Fader(
        name: "Threshold", value: $s.settings.threshold, limits: -60 ... -16, unit: " dB",
        fixed: -40
      )
      .help(
        "Move left for quiet pickups, right if noise triggers kicks. The white tick is your threshold."
      )
      VStack(alignment: .leading, spacing: 8) {
        HStack {
          Text("Guitar monitor").font(.system(size: 13, weight: .medium))
          Spacer()
          if s.settings.monitor == 2 {
            Button("Amp settings") { s.preferences(1) }
              .buttonStyle(.plain).font(.system(size: 12, weight: .medium))
              .foregroundStyle(Color.ember)
          } else if s.canMixWet {
            Button("Nano mix") { s.showBalance = true }
              .buttonStyle(.plain).font(.system(size: 12, weight: .medium))
              .foregroundStyle(Color.ember)
              .help("Balance the Nano’s wet guitar against the USB drums")
          } else {
            Button("Setup") { s.preferences() }
              .buttonStyle(.plain).font(.system(size: 12, weight: .medium))
              .foregroundStyle(Color.ember)
          }
        }
        .popover(isPresented: $s.showBalance) { NanoBalance(s: s) }
        Switcher(names: s.monitorNames, index: $s.monitorChoice)
        .disabled(s.input?.builtIn == true || s.input == nil)
        if s.settings.monitor == 0 {
          Text(monitorHint)
            .font(.system(size: 12)).foregroundStyle(Color.muted)
            .fixedSize(horizontal: false, vertical: true)
        } else {
          if s.settings.monitor == 3 {
            Fader(
              name: s.canMixWet ? "Wet guitar" : "FX return " + (s.fx?.numbers ?? ""), value: $s.settings.wetDB, limits: -42...0, unit: " dB",
              fixed: -9
            )
            .help("Trim the effects return. Your guitar input still triggers the drums.")
          } else {
            Fader(name: "Guitar level", value: $s.settings.guitar, fixed: 54)
          }
        }
      }
      Spacer(minLength: 0)
      Line()
      Heading(title: "Drum output", icon: "speaker.wave.2")
      VStack(spacing: 7) {
        Select(
          name: "Drum output", value: s.output?.name ?? "Select output", items: outs.map(\.name)
        ) { s.chooseOutput(outs[$0]) }
        if pairs.count > 1 {
          Select(
            name: "Output channels",
            value: pairs.indices.contains(s.settings.pair) ? pairs[s.settings.pair] : "Outputs",
            items: pairs
          ) { s.choosePair($0) }
        } else if s.output?.nano == true {
          Text("USB 1–2  ·  Bypasses effects").font(.system(size: 12)).foregroundStyle(Color.muted)
            .frame(maxWidth: .infinity, alignment: .leading)
            .help(
              "If your guitar is much louder, check Settings → USB Playback Volume in Cortex Cloud. The Nano defaults to −6 dB."
            )
        }
      }.disabled(s.routeLocked)
      LevelMeter(name: "Output level", level: s.meters.output)
      Fader(
        name: "Drum level", value: $s.settings.drums, limits: 0...400, fixed: 100,
        boostedLevel: true
      )
      .help(
        "The center mark is 100%. Raise the drums up to +12 dB before peak control. Double-click to return to 100%."
      )
      Fader(name: "Punch", value: $s.settings.punch, fixed: 60)
        .help(
          "Emphasize the attack and body of the kick, snare and toms. Set to 0% for the original samples."
        )
    }.padding(.horizontal, 20).padding(.vertical, 16).frame(width: 264).background(Color.panel)
  }
}

struct DrummerPanel: View {
  @ObservedObject var s: Studio
  @LocalState var drag: Double? = nil
  var tempo: some View {
    VStack(alignment: .leading, spacing: 10) {
      HStack {
        LabelCaps("Tempo")
        Spacer()
        Button(action: s.tap) {
          Text("Tap").font(.system(size: 12, weight: .semibold)).padding(.horizontal, 11).frame(
            height: 24
          )
          .background(Color(0x34363a), in: RoundedRectangle(cornerRadius: 5))
        }.buttonStyle(.plain).keyboardShortcut("t", modifiers: []).help("Tap quarter notes (T)")
      }
      HStack(spacing: 8) {
        SmallButton(icon: "minus", hint: "Decrease tempo") { s.setTempo(Double(s.displayBPM) - 1) }
        Spacer(minLength: 0)
        Text(s.tempoText).font(.system(size: 42, weight: .semibold, design: .rounded))
          .monospacedDigit().lineLimit(1).minimumScaleFactor(0.78)
          .gesture(
            DragGesture(minimumDistance: 1).onChanged { e in
              if drag == nil { drag = Double(s.displayBPM) }
              s.setTempo((drag ?? 140) - e.translation.height * 0.55)
            }.onEnded { _ in drag = nil }
          ).help("Drag up or down to set BPM")
        LabelCaps("BPM")
        Spacer(minLength: 0)
        SmallButton(icon: "plus", hint: "Increase tempo") { s.setTempo(Double(s.displayBPM) + 1) }
      }.frame(height: 47)
      Switcher(names: ["Auto", "Half-time", "Fixed"], index: $s.tempoChoice)
        .help(
          "Auto learns the tempo. Half-time learns at half that BPM. Fixed uses the chosen BPM or holds the current tempo mid-jam."
        )
      Group {
        if s.settings.fixed {
          Toggle(isOn: $s.settings.metronome) {
            Label("Click until first pick", systemImage: "metronome")
          }
          .help(
            "Hear a metronome before the drums join. Set its volume in Mixer. Press R during a jam to return to the click."
          )
        } else {
          Toggle(isOn: $s.settings.lockTempo) {
            Label("Lock tempo", systemImage: s.settings.lockTempo ? "lock.fill" : "lock.open")
          }
          .help(
            "Keep the opening tempo through rests and riff changes. Press R to learn again. Turn off to follow tempo changes and stop on silence."
          )
        }
      }
      .toggleStyle(.switch).controlSize(.small)
      .font(.system(size: 12.5, weight: .medium))
      .frame(maxWidth: .infinity, alignment: .leading)
    }
  }
  var body: some View {
    VStack(alignment: .leading, spacing: 13) {
      Heading(title: "Drummer", icon: "waveform")
      VStack(alignment: .leading, spacing: 8) {
        Select(name: "Drumming style", value: Studio.styles[s.settings.style], items: Studio.styles)
        { s.settings.style = $0 }
        Text(s.styleHint).font(.system(size: 12)).foregroundStyle(Color.muted)
          .lineLimit(1).minimumScaleFactor(0.88)
      }
      Line()
      tempo.disabled(s.settings.style == 5).opacity(s.settings.style == 5 ? 0.42 : 1)
      Line()
      VStack(alignment: .leading, spacing: 8) {
        LabelCaps("Kick pattern")
        Switcher(
          names: ["Follow", "Smart", "16ths"],
          index: s.settings.style == 5 ? .constant(0) : $s.settings.pedal
        )
        .disabled(s.settings.style == 5)
        .help(
          "Follow matches each pick. Smart follows palm mutes and holds a backing groove when notes ring, even on the low strings. 16ths plays a continuous double pedal."
        )
        Group {
          if s.settings.style == 5 || s.settings.pedal == 0 {
            Text("One kick per pick")
          } else if s.settings.pedal == 2 {
            Text("Continuous double pedal")
          } else if s.playing && !s.countIn && s.meters.tempo > 0 {
            HStack(spacing: 6) {
              Circle().fill(s.meters.lead ? Color.signal : Color.ember).frame(width: 6, height: 6)
              Text(s.meters.lead ? "Lead · Holding the groove" : "Rhythm · Following chugs")
                .foregroundStyle(s.meters.lead ? Color.signal : Color.paper)
            }
          } else {
            Text("Follows chugs · Backs off for leads")
          }
        }
        .font(.system(size: 12)).foregroundStyle(Color.muted)
        .lineLimit(1).minimumScaleFactor(0.9)
      }
      Spacer(minLength: 0)
      Fader(name: "Intensity", value: $s.settings.energy, fixed: 66)
        .help("Controls how hard the kit plays. Higher settings add doubles and extra accents under leads.")
      Fader(name: "Fills", value: $s.settings.fills, fixed: 44).disabled(s.settings.style == 5)
        .help("Add tom fills at phrase endings. Lower it for shorter, less frequent fills.")
      Fader(name: "Humanize", value: $s.settings.humanize, fixed: 22)
    }.padding(20).frame(width: 264).background(Color.panel)
  }
}

struct Stage: View {
  @ObservedObject var s: Studio
  var body: some View {
    VStack(spacing: 0) {
      HStack(spacing: 8) {
        LabelCaps("Forge", .paper)
        Text("/").foregroundStyle(Color(0x61646a))
        LabelCaps("Acoustic kit")
        Spacer()
        Button {
          s.showMixer.toggle()
        } label: {
          Label("Mixer", systemImage: "slider.horizontal.3").font(
            .system(size: 12, weight: .medium)
          ).foregroundStyle(Color.paper)
        }.buttonStyle(.plain).popover(isPresented: $s.showMixer) {
          VStack(spacing: 20) {
            HStack {
              Heading(title: "Kit mixer", icon: "slider.horizontal.3")
              Spacer()
              Button("Reset") {
                s.settings.kick = 100
                s.settings.snare = 100
                s.settings.cymbals = 100
                s.settings.toms = 100
                s.settings.clickLevel = 60
              }
            }
            Fader(name: "Kick", value: $s.settings.kick, limits: 0...150, fixed: 100)
            Fader(name: "Snare", value: $s.settings.snare, limits: 0...150, fixed: 100)
            Fader(name: "Toms", value: $s.settings.toms, limits: 0...150, fixed: 100)
            Fader(name: "Cymbals", value: $s.settings.cymbals, limits: 0...150, fixed: 100)
            Line()
            Fader(name: "Metronome", value: $s.settings.clickLevel, fixed: 60)
              .help("The Fixed tempo click goes to your speakers only. Drum level also affects it.")
          }.padding(24).frame(width: 306)
        }
      }.padding(.horizontal, 22).frame(height: 51)
      ZStack {
        RadialGradient(
          colors: [Color(0x303135), Color(0x141518)], center: .center, startRadius: 20,
          endRadius: 330)
        Canvas { ctx, size in
          for x in stride(from: 0, to: size.width, by: 14) {
            for y in stride(from: 0, to: size.height, by: 14) {
              ctx.fill(
                Path(ellipseIn: CGRect(x: x, y: y, width: 1.2, height: 1.2)),
                with: .color(.white.opacity(0.08)))
            }
          }
        }.drawingGroup()
        KitView(studio: s).padding(.horizontal, 8).padding(.vertical, 4)
      }
      HStack {
        if s.playing && s.settings.style != 5 {
          Button {
            s.rearm()
          } label: {
            Label(
              s.settings.usesClick
                ? (s.countIn ? "Restart click" : "Back to click") : "Reset downbeat",
              systemImage: "arrow.counterclockwise")
          }
          .buttonStyle(.plain).keyboardShortcut("r", modifiers: []).help(
            s.settings.usesClick
              ? "Restart the metronome on beat one (R)" : "Start a new bar with your next pick (R)")
        } else {
          Text(s.mode == .preview ? "Previewing the kit" : "Click a drum to play it")
        }
      }.font(.system(size: 12, weight: .medium)).foregroundStyle(Color.muted).frame(height: 32)
      BeatBar(studio: s)
    }.background(Color(0x141518))
  }
}

struct TopBar: View {
  @ObservedObject var s: Studio
  var body: some View {
    HStack(spacing: 14) {
      HStack(spacing: 4) {
        ForEach(0..<3, id: \.self) { _ in
          RoundedRectangle(cornerRadius: 1).fill(Color.ember).frame(width: 5, height: 23)
        }
      }.rotationEffect(.degrees(21))
      HStack(spacing: 0) {
        Text("Auto").foregroundStyle(Color.paper)
        Text("Drum").foregroundStyle(Color.ember)
      }.font(.system(size: 23, weight: .heavy)).italic().tracking(-0.9)
      Spacer()
      HStack(spacing: 7) {
        Circle().fill(
          s.input == nil && !s.busy ? Color.muted : s.mode == .preview ? Color.ember : Color.signal
        ).frame(width: 7, height: 7)
        Text(s.status).font(.system(size: 13, weight: .medium))
      }
      Rectangle().fill(Color.border).frame(width: 1, height: 18)
      Text(
        "\(String(format:"%g", (s.meters.rate>0 ? Double(s.meters.rate) : (s.input?.rate ?? s.output?.rate ?? 0))/1000)) kHz   ·   \(s.meters.frames>0 ? s.meters.frames : (s.settings.frames>0 ? s.settings.frames : s.input?.frames ?? 0)) samples"
      )
      .font(.digits(11)).foregroundStyle(Color.muted)
      if s.meters.errors > 0 {
        Image(systemName: "exclamationmark.triangle.fill").foregroundColor(.ember)
          .help("\(s.meters.errors) audio interruptions. Try a larger buffer.")
      }
      SmallButton(icon: "gearshape", hint: "Audio settings") { s.preferences() }
      SmallButton(icon: "questionmark.circle", hint: "Getting started") { s.showHelp = true }
    }.padding(.leading, 94).padding(.trailing, 20).frame(height: 62).background(Color(0x191a1d))
  }
}
struct Transport: View {
  @ObservedObject var s: Studio
  var body: some View {
    HStack(spacing: 14) {
      Button(action: s.toggle) {
        Label(s.busy ? "Stop" : "Start Jam", systemImage: s.busy ? "stop.fill" : "play.fill")
          .frame(width: 110)
      }.buttonStyle(Tile(main: true)).disabled(s.requesting).keyboardShortcut(.space, modifiers: [])
        .help("Start or stop (Space)")
      Button {
        s.mode == .preview ? s.stop() : s.start(.preview)
      } label: {
        Label(s.mode == .preview ? "End Preview" : "Preview", systemImage: "headphones")
      }.buttonStyle(Tile(active: s.mode == .preview)).disabled(s.playing || s.requesting).opacity(
        s.playing ? 0.48 : 1)
      Text(s.detail).font(.system(size: 12.5, weight: .medium)).foregroundStyle(
        s.notice == nil ? Color.muted : Color.paper
      )
      .lineLimit(2).padding(.leading, 7)
      Spacer(minLength: 2)
      RecordButtons(s: s, video: s.video)
      SmallButton(icon: "folder", hint: "Open Music/AutoDrum") { s.openFolder() }
    }.padding(.horizontal, 22).frame(height: 80).background(Color(0x191a1d))
  }
}
struct WindowView: View {
  @ObservedObject var studio: Studio
  var body: some View {
    VStack(spacing: 0) {
      TopBar(s: studio)
      Line()
      HStack(spacing: 0) {
        InputPanel(s: studio)
        Rectangle().fill(Color.border).frame(width: 1)
        Stage(s: studio)
        Rectangle().fill(Color.border).frame(width: 1)
        DrummerPanel(s: studio)
      }
      Line()
      Transport(s: studio)
    }.foregroundStyle(Color.paper).background(Color.ink).ignoresSafeArea()
      .preferredColorScheme(.dark).tint(Color.ember)
      .sheet(isPresented: $studio.showPreferences) { AudioOptions(s: studio) }
      .sheet(isPresented: $studio.showHelp) { HelpView(s: studio) }
      .alert(
        "AutoDrum",
        isPresented: Binding(get: { studio.issue != nil }, set: { if !$0 { studio.issue = nil } })
      ) {
        if studio.issue?.contains("Microphone") == true {
          Button("Open Settings") {
            NSWorkspace.shared.open(
              URL(
                string: "x-apple.systempreferences:com.apple.preference.security?Privacy_Microphone"
              )!)
          }
        }
        Button("OK") { studio.issue = nil }
      } message: {
        Text(studio.issue ?? "")
      }
  }
}
