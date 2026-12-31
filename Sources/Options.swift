import SwiftUI

struct AudioOptions: View {
  @ObservedObject var s: Studio
  let sizes = [0, 64, 128, 256, 512]
  var body: some View {
    VStack(alignment: .leading, spacing: 16) {
      Heading(title: "Audio settings", icon: "slider.horizontal.3")
      Switcher(names: ["Routing", "NAM amp", "Buffer & MIDI"], index: $s.preferencesTab)
      Group {
        switch s.preferencesTab {
        case 1: amp
        case 2: advanced
        default: routing
        }
      }
      .font(.system(size: 13))
      Spacer(minLength: 0)
      Line()
      HStack {
        if s.preferencesTab == 0 {
          Button("Refresh devices") { s.refresh() }
        }
        if s.routeLocked {
          Text("Stop playback to change routing.").font(.caption).foregroundStyle(Color.muted)
        }
        Spacer()
        Button("Done") { s.showPreferences = false }.keyboardShortcut(.defaultAction)
      }
    }.padding(24).frame(width: 530, height: 576, alignment: .top)
      .preferredColorScheme(.dark).tint(Color.ember)
  }
  func hint(_ text: String) -> some View {
    Text(text).font(.system(size: 12.5)).foregroundStyle(Color.muted)
      .fixedSize(horizontal: false, vertical: true).lineSpacing(2)
  }
  var routing: some View {
    let ins = s.inputs, outs = s.outputs
    let channels = s.input?.inputNames ?? [], pairs = s.output?.outputNames ?? []
    let returns = s.input?.returns(excluding: s.settings.channel) ?? []
    return VStack(alignment: .leading, spacing: 13) {
      HStack {
        LabelCaps("Guitar input")
        Spacer()
        Text(s.input?.format ?? "Connect an interface").font(.digits()).foregroundStyle(Color.muted)
      }
      HStack {
        Select(name: "Guitar interface", value: s.input?.name ?? "Choose an interface", items: ins.map(\.name)) {
          s.chooseInput(ins[$0])
        }.disabled(ins.isEmpty)
        Select(name: "Guitar channel", value: channels.indices.contains(s.settings.channel)
               ? channels[s.settings.channel] : "Channel", items: channels) { s.chooseChannel($0) }
          .disabled(channels.isEmpty).frame(width: 194)
      }
      if let nano = ins.first(where: \.nano), s.input?.nano != true {
        Button("Use Nano Cortex for guitar and drums") { s.chooseInput(nano) }
          .buttonStyle(.plain).foregroundStyle(Color.ember)
      }
      HStack {
        LabelCaps("Drums & guitar monitor")
        Spacer()
        if s.input?.id != s.output?.id, let d = s.input, d.outputs > 0 {
          Button("Use guitar interface") { s.chooseOutput(d) }.buttonStyle(.plain)
            .foregroundStyle(Color.ember)
        }
      }
      HStack {
        Select(name: "Playback device", value: s.output?.name ?? "Choose an output", items: outs.map(\.name)) {
          s.chooseOutput(outs[$0])
        }.disabled(outs.isEmpty)
        Select(name: "Playback channels", value: pairs.indices.contains(s.settings.pair)
               ? pairs[s.settings.pair] : "Output", items: pairs) { s.choosePair($0) }
          .disabled(pairs.count < 2).frame(width: 194)
      }
      Line()
      if s.input?.nano == true {
        LabelCaps("Nano Cortex")
        hint(s.fx == nil
          ? "Choose Dry Input 1 to play through the pedal and record the processed stereo guitar."
          : "Dry Input 1 triggers drums. Video uses the wet guitar on USB 3–4 by default. Use USB 1–2 for playback through the pedal without guitar effects.")
      } else if s.input?.builtIn == true {
        LabelCaps("Built-in microphone")
        hint("Use headphones so the drums can’t trigger themselves. Guitar monitoring is off for the built-in mic.")
      } else if !returns.isEmpty {
        LabelCaps("Separate FX return · Optional")
        Select(name: "Separate FX return", value: s.fx.flatMap { s.input?.returnName($0) } ?? "None · One guitar input",
               items: ["None · One guitar input"] + returns.map { s.input?.returnName($0) ?? $0.inputLabel }) { index in
          s.settings.fx = index == 0 ? nil : returns[index - 1]
        }
        hint(s.fx == nil
          ? "Leave this at None for one cable, even if it comes from a pedal. Only add a return if a second input carries the processed guitar."
          : "Input \(s.settings.channel + 1) triggers drums. FX monitors the return and Auto uses it for video with monitoring off. Avoid loopback or mix channels.")
      } else {
        hint("Choose the input where your guitar or pedal is plugged in. A single input is enough. Aim for a clear signal without clipping.")
      }
      LabelCaps("Hearing your guitar")
      hint(s.input?.builtIn == true ? "To hear the NAM amp, connect a guitar interface."
        : "Already hear your amp? Leave monitoring Off. With a guitar plugged straight in, select NAM and turn off direct monitoring. Use Input to hear the signal as it arrives.")
    }.disabled(s.routeLocked)
  }
  var amp: some View {
    VStack(alignment: .leading, spacing: 15) {
      HStack {
        Text(s.settings.amp.lite ? "Boosted 5153 · A2 Lite" : "Boosted 5153 · A2 Full").font(.headline)
        Spacer()
        Button(s.settings.monitor == 2 ? "Turn monitor off" : "Monitor with NAM") {
          s.monitorChoice = s.settings.monitor == 2 ? 0 : 2
        }.disabled(s.input == nil || s.input?.builtIn == true)
      }
      hint("Plug into an instrument or Hi-Z input. Turn off direct monitoring to avoid hearing two guitars. The drummer always listens before the amp.")
      HStack {
        Select(name: "Cabinet", value: AmpSettings.cabinets[s.settings.amp.cabinet],
               items: AmpSettings.cabinets) { s.settings.amp.cabinet = $0 }
        Toggle("A2 Lite", isOn: $s.settings.amp.lite).toggleStyle(.switch)
          .help("Use the smaller model on slower Macs. Stop the jam before switching.")
      }.disabled(s.routeLocked)
      Fader(name: "Input gain", value: $s.settings.amp.drive, limits: -18...24, unit: " dB", fixed: 3)
      Fader(name: "Presence", value: $s.settings.amp.presence, limits: -9...9, unit: " dB", fixed: 0)
      Fader(name: "Noise gate", value: $s.settings.amp.gate, limits: -80 ... -30, unit: " dB", fixed: -57)
      hint("Use A2 Lite if you hear dropouts. Lower the gate for longer sustain or set it to −80 dB to turn it off. Double-click a slider to reset it.")
    }
  }
  var advanced: some View {
    VStack(alignment: .leading, spacing: 16) {
      LabelCaps("Live buffer")
      Select(
        name: "Buffer size",
        value: s.settings.frames == 0 ? "Device default" : "\(s.settings.frames) samples",
        items: sizes.map { $0 == 0 ? "Device default" : "\($0) samples" }
      ) { s.settings.frames = sizes[$0] }.disabled(s.routeLocked)
      hint("Try 64 samples for less delay or 256 for dropouts. AutoDrum requests this size while jamming and restores it when you stop. Other audio apps may be affected.")
      Line()
      Toggle("Send drum MIDI", isOn: Binding(get: { s.midi }, set: { _ in s.toggleMIDI() }))
        .toggleStyle(.switch)
      hint("Select AutoDrum Drums on an instrument track in Logic. Notes use General MIDI channel 10. Turn Drum level down to hear only your external kit.")
      Line()
      LabelCaps("Recording")
      hint("Record saves the guitar input and drum tracks separately. For a mixed MP4, use Video and choose the guitar source beside MP4 guitar. This is independent of your live monitor level.")
    }
  }
}
struct HelpView: View {
  @ObservedObject var s: Studio
  func row(_ title: String, _ body: String) -> some View {
    VStack(alignment: .leading, spacing: 5) {
      Text(title).font(.headline)
      Text(body).foregroundStyle(Color.muted).fixedSize(horizontal: false, vertical: true)
        .lineSpacing(2)
    }
  }
  var body: some View {
    VStack(alignment: .leading, spacing: 16) {
      Heading(title: "Play your first riff", icon: "guitars")
      row(
        "1   Connect your guitar",
        s.input?.nano == true
          ? "Choose Dry Input 1 and leave Guitar monitor off for direct sound. Drums bypass effects on USB 1–2. Open Nano mix for tips on balancing the guitar."
          : "Select your interface and the input you plugged into. Choose the output feeding your headphones or speakers. Already hear your guitar? Leave monitor Off. Plugged straight in? Turn off direct monitoring and choose NAM."
      )
      row(
        "2   Let your guitar pick the drums   ·   A",
        "Start at low volume. Turn on Auto style and choose a range above the kit. Play a repeating riff, then try a gallop or open chords. Styles change on beat one. Press H to hold or resume."
      )
      row(
        "3   Lock in a groove   ·   Space",
        "Try Auto tempo, Lock tempo and Smart. The groove continues through rests. Adjust Threshold left for soft picks or right for noise. Use ÷2 or ×2 to correct the tempo, R to restart or Space to stop."
      )
      row(
        "4   Play to a click",
        "Select Fixed, set BPM or tap T, then Start Jam. Your first pick replaces the click with drums. Press R to restart the click."
      )
      row(
        "5   Choose your own styles",
        "Turn off Auto style for manual control. Use [ and ] to compare styles or set a verse and chorus under Auto sections. Smart responds to your picks. Band plays the written kicks. Press F to cue a fill."
      )
      row(
        "6   Record audio or video",
        "Record saves guitar, drums and MIDI. Video combines the app, camera, drums, guitar and optional voice. Start preview, then Record video. Press ⇧⌘M to mute voice and ⌘R to finish. Find takes in Music/AutoDrum."
      )
      HStack {
        Text("Forge uses CC0 hits from Big Rusty Drums by Karoryfer Samples.").font(.caption)
          .foregroundStyle(Color.muted)
        Spacer()
        Button("Done") { s.showHelp = false }.buttonStyle(Tile()).keyboardShortcut(.defaultAction)
      }
    }.padding(28).frame(width: 510).preferredColorScheme(.dark).tint(Color.ember)
  }
}
