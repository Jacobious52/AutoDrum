import SwiftUI

struct AudioOptions: View {
  @ObservedObject var s: Studio
  let sizes = [0, 64, 128, 256, 512]
  var body: some View {
    VStack(alignment: .leading, spacing: 18) {
      Heading(title: "Audio settings", icon: "gearshape")
      Text("Routing").font(.headline)
      VStack(alignment: .leading, spacing: 7) {
        Text("Guitar   ·   \(s.input?.name ?? "No input")   /   Input \(s.settings.channel+1)")
        Text(
          "Drums   ·   \(s.output?.name ?? "No output")   /   \(s.settings.pair*2+1)–\(s.settings.pair*2+2)"
        )
        Text("Use the menus in the left panel to change devices while stopped.").foregroundStyle(
          Color.muted)
      }
      if let nano = s.inputs.first(where: { $0.nano }) {
        Button("Use Nano Cortex for guitar and drums") {
          s.chooseInput(nano)
          s.chooseOutput(nano)
          s.showPreferences = false
        }.disabled(s.busy)
      }
      Line()
      Text("Live buffer").font(.headline)
      Select(
        name: "Buffer size",
        value: s.settings.frames == 0 ? "Device default" : "\(s.settings.frames) samples",
        items: sizes.map { $0 == 0 ? "Device default" : "\($0) samples" }
      ) { s.settings.frames = sizes[$0] }.disabled(s.busy)
      Text(
        s.busy
          ? "Stop playback to change this setting."
          : "Try 64 for less delay or 256 for dropouts. AutoDrum requests this size on both devices while jamming, then restores their previous sizes. Other audio apps may also be affected."
      )
      .foregroundStyle(Color.muted).fixedSize(horizontal: false, vertical: true)
      Line()
      Toggle("Send drum MIDI", isOn: Binding(get: { s.midi }, set: { _ in s.toggleMIDI() }))
        .toggleStyle(.switch)
      Text(
        "Select AutoDrum Drums on a software instrument track in Logic. Notes use General MIDI channel 10. Turn Drum level down if you only want the external kit."
      ).foregroundStyle(Color.muted).fixedSize(horizontal: false, vertical: true)
      HStack {
        Button("Refresh devices") { s.refresh() }
        Spacer()
        Button("Done") { s.showPreferences = false }.keyboardShortcut(.defaultAction)
      }
    }.padding(26).frame(width: 430).preferredColorScheme(.dark).tint(Color.ember)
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
        "Select Nano Cortex → Dry Input 1 and leave Guitar monitor off for direct sound. Drums bypass the effects on USB 1–2. Open Nano mix for help lowering only your wet guitar."
      )
      row(
        "2   Check the level",
        "Start with the volume low. Try Preview, then adjust Drum level and Punch. If quiet strokes are missed, move Threshold left. If noise fires kicks, move it right."
      )
      row(
        "3   Lock in a groove   ·   Space",
        "Try Half-time and Smart. Start Jam and play four to eight steady chugs. Lock tempo keeps time through rests. Let low notes ring for Lead, then palm mute to bring the kicks back. Press R to learn a new riff or Space to stop."
      )
      row(
        "4   Play to a click",
        "Select Fixed, set BPM or tap T, then Start Jam. Come in on any beat. The kit replaces the click on your first pick and keeps time. Press R to restart the metronome. Set its level in Mixer."
      )
      row(
        "5   Record audio or video",
        "Record saves guitar and drum WAVs plus MIDI. For one MP4, click Video, choose a camera and optional voice mic, then Start preview and Record video. The app, wet Nano guitar and drums go into the clip. Press ⇧⌘M to mute voice and ⌘R to finish. Find takes in Music/AutoDrum."
      )
      HStack {
        Text("Forge uses CC0 hits from Big Rusty Drums by Karoryfer Samples.").font(.caption)
          .foregroundStyle(Color.muted)
        Spacer()
        Button("Done") { s.showHelp = false }.keyboardShortcut(.defaultAction)
      }
    }.padding(28).frame(width: 510).preferredColorScheme(.dark).tint(Color.ember)
  }
}
