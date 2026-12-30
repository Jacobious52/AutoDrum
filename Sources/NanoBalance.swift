import SwiftUI

struct NanoBalance: View {
  @ObservedObject var s: Studio
  var body: some View {
    VStack(alignment: .leading, spacing: 14) {
      Heading(title: "Nano mix", icon: "slider.horizontal.3")
      Text("Direct from the pedal").font(.headline)
      Text(
        "Leave Guitar monitor off for the lowest delay. Hold CAPTURE for 2 seconds until the rings blink. Match LEVEL to the lit position, turn it down, then press EXIT."
      )
      Text(
        "In Cortex Cloud, try lowering Capture Volume by 9 dB. This leaves the USB drums alone. The normal LEVEL knob changes both."
      )
      .foregroundStyle(Color.muted)
      Line()
      Text("Mix the wet guitar here").font(.headline)
      Text(
        "In Cortex Cloud, open Settings → Monitoring Options. Turn on Mute Guitar Output and leave Mute Guitar Input off to avoid hearing the guitar twice."
      )
      Text(
        "Wet brings inputs 3–4 back through the Mac during a jam, adding some delay. The drummer still listens to Dry Input 1. Restore the pedal’s output for direct playing."
      )
      .foregroundStyle(Color.muted)
      if s.busy && s.settings.monitor != 3 {
        Text("Stop playback to enable Wet.").foregroundStyle(Color.ember)
      }
      HStack {
        Button("Close") { s.showBalance = false }.keyboardShortcut(.cancelAction)
        Spacer()
        if s.settings.monitor == 3 {
          Button("Use direct monitoring") {
            s.monitorChoice = 0
            s.showBalance = false
          }
        } else {
          Button("Enable Wet") {
            s.settings.monitor = 3
            s.showBalance = false
          }.disabled(s.busy || s.requesting || !s.canMixWet)
        }
      }
    }.font(.system(size: 13)).lineSpacing(2)
      .fixedSize(horizontal: false, vertical: true)
      .padding(22).frame(width: 374).preferredColorScheme(.dark).tint(Color.ember)
  }
}
