import AppKit
import SwiftUI

@main
@MainActor final class AutoDrumApp: NSObject, NSApplicationDelegate, NSWindowDelegate {
  var window: NSWindow!
  var studio: Studio!
  static func main() {
    let application = NSApplication.shared
    let delegate = AutoDrumApp()
    application.setActivationPolicy(.regular)
    application.delegate = delegate
    withExtendedLifetime(delegate) { application.run() }
  }
  func applicationDidFinishLaunching(_ notification: Notification) {
    let app = NSApplication.shared
    app.appearance = NSAppearance(named: .darkAqua)
    studio = Studio()
    let menu = NSMenu()
    let main = menu.addItem(withTitle: "AutoDrum", action: nil, keyEquivalent: "")
    let items = NSMenu(title: "AutoDrum")
    items.addItem(
      withTitle: "About AutoDrum",
      action: #selector(NSApplication.orderFrontStandardAboutPanel(_:)), keyEquivalent: "")
    items.addItem(.separator())
    items.addItem(withTitle: "Record Video…", action: #selector(video), keyEquivalent: "r")
      .target = self
    items.addItem(withTitle: "Audio Settings…", action: #selector(preferences), keyEquivalent: ",")
      .target = self
    items.addItem(withTitle: "Getting Started", action: #selector(help), keyEquivalent: "?")
      .target = self
    items.addItem(.separator())
    items.addItem(
      withTitle: "Hide AutoDrum", action: #selector(NSApplication.hide(_:)), keyEquivalent: "h")
    items.addItem(
      withTitle: "Quit AutoDrum", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q"
    )
    main.submenu = items
    let wm = NSMenu(title: "Window")
    wm.addItem(
      withTitle: "Minimize", action: #selector(NSWindow.performMiniaturize(_:)), keyEquivalent: "m")
    wm.addItem(withTitle: "Close", action: #selector(NSWindow.performClose(_:)), keyEquivalent: "w")
    menu.addItem(withTitle: "Window", action: nil, keyEquivalent: "").submenu = wm
    app.mainMenu = menu
    let size = NSScreen.main?.visibleFrame.size ?? NSSize(width: 1200, height: 800)
    let rect = NSRect(
      x: 0, y: 0, width: min(1160, size.width - 24), height: min(748, size.height - 12))
    window = NSWindow(
      contentRect: rect,
      styleMask: [.titled, .closable, .miniaturizable, .resizable, .fullSizeContentView],
      backing: .buffered, defer: false)
    window.title = "AutoDrum"
    window.titlebarAppearsTransparent = true
    window.titleVisibility = .hidden
    window.isMovableByWindowBackground = true
    window.isReleasedWhenClosed = false
    window.backgroundColor = NSColor(white: 0.1, alpha: 1)
    window.delegate = self
    let view = NSHostingView(rootView: WindowView(studio: studio))
    view.sizingOptions = []
    window.contentView = view
    studio.video.attach(studio, to: window)
    window.minSize = NSSize(width: 986, height: 704)
    window.center()
    window.makeKeyAndOrderFront(nil)
    app.activate(ignoringOtherApps: true)
  }
  @objc func preferences() { studio.showPreferences = true }
  @objc func video() { studio.video.open() }
  @objc func help() { studio.showHelp = true }
  func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { true }
  func applicationShouldTerminate(_ sender: NSApplication) -> NSApplication.TerminateReply {
    let saving = studio.video.prepareToQuit()
    studio.stop()
    return saving ? .terminateLater : .terminateNow
  }
  func windowWillClose(_ notification: Notification) {
    studio.video.dismiss()
    studio.stop()
  }
  func applicationWillTerminate(_ notification: Notification) { studio.stop() }
}
