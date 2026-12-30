import AVKit
import SwiftUI

struct RecordButtons: View {
  @ObservedObject var s: Studio
  @ObservedObject var video: VideoRecorder
  var body: some View {
    Group {
      if !video.busy {
        Button(action: s.record) {
          HStack(spacing: 8) {
            if s.recording {
              Image(systemName: "stop.fill").foregroundStyle(.red)
              let t = Int(s.meters.seconds)
              Text(String(format: "%02d:%02d", t / 60, t % 60)).monospacedDigit()
            } else {
              Circle().fill(Color(0xf65555)).frame(width: 10, height: 10)
              Text("Record")
            }
          }
        }.buttonStyle(Tile()).disabled(!s.playing || video.usesAudio)
          .opacity(s.playing && !video.usesAudio ? 1 : 0.50)
          .help("Save the selected guitar input as WAV, drum WAV and MIDI during a jam")
      }
      if video.phase == .recording && video.options.useVoice {
        Button(action: video.toggleVoice) {
          Label(video.voiceMuted ? "Muted" : "Mic",
                systemImage: video.voiceMuted ? "mic.slash.fill" : "mic.fill")
            .foregroundStyle(video.voiceMuted ? Color.ember : video.micLevel > 0.015 ? Color.signal : Color.paper)
        }.buttonStyle(Tile()).keyboardShortcut("m", modifiers: [.command, .shift])
          .help("Mute or resume voice in the clip (⇧⌘M). Guitar and drums keep recording.")
      }
      Button(action: video.open) {
        switch video.phase {
        case .recording:
          HStack(spacing: 8) {
            Image(systemName: "stop.fill").foregroundStyle(Color(0xff5b55))
            Text("Stop video")
            Text(String(format: "%02d:%02d", video.seconds / 60, video.seconds % 60))
              .monospacedDigit()
          }
        case .finishing: Label("Saving MP4…", systemImage: "film")
        default: Label("Video", systemImage: "video.fill")
        }
      }.buttonStyle(Tile(active: video.busy))
        .disabled(s.recording || video.phase == .finishing || s.mode == .preview || s.requesting)
        .help(video.phase == .recording ? "Finish the MP4 (⌘R)"
          : "Record the app, camera, guitar, drums and optional voice (⌘R)")
    }.fixedSize(horizontal: true, vertical: false)
  }
}

private struct MovieFader: View {
  let label: String
  @Binding var value: Double
  let level: Double
  let reset: Double
  let upper: Double
  var body: some View {
    let peak = level * Double(ClipOptions.gain(value))
    let fraction = min(1, max(0, (20 * log10(max(1e-6, peak)) + 56) / 56))
    VStack(spacing: 5) {
      Fader(name: label, value: $value, limits: -36...upper, unit: " dB", fixed: reset)
      GeometryReader { geo in
        ZStack(alignment: .leading) {
          Capsule().fill(Color(0x35373b))
          Capsule().fill(peak > 0.98 ? Color.red : peak > 0.7 ? Color.ember : Color.signal)
            .frame(width: fraction * geo.size.width)
        }
      }.frame(height: 4)
    }
  }
}

private struct VideoSources: View {
  @ObservedObject var s: Studio
  @ObservedObject var video: VideoRecorder
  var body: some View {
    VStack(alignment: .leading, spacing: 13) {
      HStack {
        LabelCaps("Sources")
        Spacer()
        SmallButton(icon: "arrow.clockwise", hint: "Refresh cameras and microphones") {
          video.refreshDevices()
        }.disabled(video.usesAudio)
      }
      if video.options.layout.needsCamera {
        Select(name: "Camera", value: video.camera?.localizedName ?? "Choose camera",
               items: video.cameras.map(\.localizedName)) {
          video.options.cameraID = video.cameras[$0].uniqueID
        }.disabled(video.cameras.isEmpty)
      }
      Toggle(isOn: $video.options.useVoice) {
        Label("Include voice", systemImage: "mic.fill").font(.system(size: 13, weight: .semibold))
      }.toggleStyle(.switch).controlSize(.small)
      if video.options.useVoice {
        Select(name: "Voice microphone", value: video.mic?.localizedName ?? "Choose microphone",
               items: video.mics.map(\.localizedName)) {
          video.options.voiceID = video.mics[$0].uniqueID
        }.disabled(video.mics.isEmpty)
      }
      Line()
      HStack {
        LabelCaps("MP4 guitar")
        Spacer()
        Menu {
          ForEach(s.clipChoices, id: \.rawValue) { choice in
            Button { s.settings.clipSource = choice } label: {
              if s.settings.clipSource == choice { Label(s.sourceName(choice), systemImage: "checkmark") }
              else { Text(s.sourceName(choice)) }
            }
          }
        } label: {
          HStack(spacing: 4) {
            Text(s.sourceName(s.settings.clipSource)).lineLimit(1).minimumScaleFactor(0.84)
            Image(systemName: "chevron.down").font(.caption)
          }.foregroundStyle(Color.ember)
        }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden)
          .disabled(video.busy || s.input == nil)
          .help("Choose a guitar sound just for the MP4. Add an FX return in Audio settings.")
      }
      MovieFader(label: "Guitar · " + s.clipLabel, value: $video.guitarTrim,
                 level: s.meters.wet, reset: video.recordingAmp ? -6 : 0, upper: 18)
      MovieFader(label: "Drums", value: $video.options.drumsDB,
                 level: s.meters.drums, reset: -3, upper: 12)
      if video.options.useVoice {
        MovieFader(label: "Voice", value: $video.options.voiceDB,
                   level: video.micLevel, reset: 0, upper: 24)
      }
      Text(video.options.useVoice
        ? "Voice goes only to the clip. Headphones help keep the amp out of the mic."
        : "These trims affect the MP4 only. Your live guitar and drum levels stay the same.")
        .font(.system(size: 12)).foregroundStyle(Color.muted)
        .fixedSize(horizontal: false, vertical: true)
      Spacer(minLength: 0)
    }.padding(.horizontal, 21).padding(.top, 14).frame(width: 322).background(Color.panel)
  }
}

private struct MoviePlayer: NSViewRepresentable {
  let player: AVPlayer
  func makeNSView(context: Context) -> AVPlayerView {
    let viewer = AVPlayerView()
    viewer.controlsStyle = .floating
    viewer.showsFullScreenToggleButton = true
    viewer.player = player
    return viewer
  }
  func updateNSView(_ viewer: AVPlayerView, context: Context) {
    if viewer.player !== player { viewer.player = player }
  }
  static func dismantleNSView(_ viewer: AVPlayerView, coordinator: ()) {
    viewer.player?.pause()
    viewer.player = nil
  }
}

private struct MovieResult: View {
  let clip: SavedClip
  @ObservedObject var video: VideoRecorder
  @LocalState private var player: AVPlayer?
  var body: some View {
    VStack(spacing: 14) {
      if let player {
        MoviePlayer(player: player)
          .aspectRatio(16 / 9, contentMode: .fit)
          .clipShape(RoundedRectangle(cornerRadius: 12))
      }
      if !clip.notes.isEmpty {
        Text(clip.notes.joined(separator: " ")).font(.system(size: 12))
          .foregroundStyle(Color.ember).fixedSize(horizontal: false, vertical: true)
      }
      HStack(spacing: 10) {
        VStack(alignment: .leading, spacing: 4) {
          Text(clip.url.lastPathComponent).font(.headline)
          Text(String(format: "Music/AutoDrum   ·   %.1f s   ·   1080p stereo", clip.seconds))
            .font(.caption).foregroundStyle(Color.muted)
        }
        Spacer()
        Button("Show in Finder") { NSWorkspace.shared.activateFileViewerSelecting([clip.url]) }
          .buttonStyle(Tile())
        Button("New clip") { video.another() }.buttonStyle(Tile())
        ShareLink(item: clip.url) { Label("Share", systemImage: "square.and.arrow.up") }
          .buttonStyle(Tile(main: true))
      }
    }.padding(22)
      .onAppear { player = AVPlayer(url: clip.url) }
      .onDisappear { player?.pause(); player = nil }
  }
}

struct VideoPanel: View {
  @ObservedObject var s: Studio
  @ObservedObject var video: VideoRecorder
  var layout: ClipOptions.Layout { video.options.layout }
  var live: Bool { video.phase == .preview || video.phase == .starting }
  var hint: String {
    if let issue = video.issue { return issue }
    if s.input == nil || s.output == nil { return "Choose a guitar input and a drum output in the main window." }
    if s.recording || s.mode == .preview { return "Stop the audio recording or kit preview to start a video." }
    if video.phase == .starting { return "Connecting your selected sources…" }
    if live { return "Play a few notes and check the mix. Use Stop video or ⌘R to save." }
    return s.playing ? "Preview keeps the current jam running." : "Start preview opens the inputs and starts a jam."
  }
  var body: some View {
    VStack(spacing: 0) {
      HStack(spacing: 12) {
        Heading(title: video.phase == .saved ? "Clip saved" : "Record video", icon: "video.fill")
        Spacer()
        if video.phase == .setup, let last = video.lastClip {
          Button("Watch last clip") { NSWorkspace.shared.open(last) }
            .buttonStyle(.plain).foregroundStyle(Color.ember)
        }
        LabelCaps("MP4   /   1080p   /   Stereo")
      }.padding(.leading, 88).padding(.trailing, 22).frame(height: 58).background(Color.panel)
      Line()
      if video.phase == .saved, let clip = video.saved {
        MovieResult(clip: clip, video: video)
      } else {
        HStack(spacing: 0) {
          VStack(alignment: .leading, spacing: 15) {
            preview
            Switcher(names: ClipOptions.Layout.allCases.map(\.rawValue), index: Binding(
              get: { ClipOptions.Layout.allCases.firstIndex(of: layout) ?? 0 },
              set: { video.options.layout = ClipOptions.Layout.allCases[$0] }))
            HStack(spacing: 22) {
              if layout == .window {
                Toggle("Large camera", isOn: $video.options.largeCamera)
                Toggle(video.options.largeCamera ? "App on left" : "Camera on left", isOn: $video.options.left)
              } else if layout == .kit {
                Toggle("Kit on left", isOn: $video.options.left)
              }
              if layout.needsCamera {
                Toggle("Mirror camera", isOn: $video.options.mirror)
              }
            }.controlSize(.small)
            Text(layout.needsWindow
              ? "Includes the full AutoDrum window, its panels and your pointer. Keep the window open."
              : "Only the selected camera and layout appear in your clip.")
              .font(.system(size: 12)).foregroundStyle(Color.muted)
              .fixedSize(horizontal: false, vertical: true)
            Spacer(minLength: 0)
          }.padding(.horizontal, 22).padding(.top, 19)
          Rectangle().fill(Color.border).frame(width: 1)
          VideoSources(s: s, video: video)
        }
        Line()
        HStack(spacing: 12) {
          Text(hint).font(.system(size: 12.5, weight: .medium))
            .foregroundStyle(video.issue == nil ? Color.muted : Color.ember).lineLimit(3)
          Spacer(minLength: 2)
          if let privacy = video.privacy {
            Button("Settings") {
              if let url = URL(string: "x-apple.systempreferences:com.apple.preference.security?Privacy_\(privacy)") {
                NSWorkspace.shared.open(url)
              }
            }.buttonStyle(Tile())
          }
          if live {
            Button("End preview") { video.stopPreview() }.buttonStyle(Tile())
            Button(action: video.record) {
              Label("Record video", systemImage: "record.circle.fill")
            }.buttonStyle(Tile(main: true)).disabled(!video.canRecord).opacity(video.canRecord ? 1 : 0.45)
          } else {
            Button("Cancel") { video.dismiss() }.buttonStyle(Tile())
            Button(action: video.preview) {
              Label("Start preview", systemImage: layout.needsCamera ? "video.fill" : "macwindow")
            }.buttonStyle(Tile(main: true)).disabled(s.recording || s.mode == .preview)
          }
        }.padding(.horizontal, 22).frame(height: 74).background(Color(0x191a1d))
      }
    }.frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top)
      .foregroundStyle(Color.paper).background(Color.ink).ignoresSafeArea()
      .preferredColorScheme(.dark).tint(Color.ember)
  }
  var preview: some View {
    ZStack {
      Color(0x0b0c0e)
      if let image = video.image {
        Image(decorative: image, scale: 1).resizable().scaledToFit()
      } else if live {
        ProgressView().controlSize(.small)
      } else {
        VStack(spacing: 12) {
          Image(systemName: layout == .window ? "macwindow.on.rectangle" :
                  layout == .app ? "macwindow" : "video")
            .font(.system(size: 39, weight: .light)).foregroundStyle(Color.ember)
          Text(layout.rawValue).font(.system(size: 17, weight: .semibold))
          Text("Start preview to check your frame and levels.")
            .font(.system(size: 13)).foregroundStyle(Color.muted)
        }
      }
    }.frame(width: 571, height: 321)
      .clipShape(RoundedRectangle(cornerRadius: 11))
      .overlay(RoundedRectangle(cornerRadius: 11).stroke(Color.border))
  }
}
