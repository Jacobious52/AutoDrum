import AppKit
import ScreenCaptureKit

// Use only the app's own window ID from the current-process list. An
// independent filter follows it across displays and includes its sheets
// and popovers. The camera setup panel is deliberately a separate window.
final class WindowCapture: NSObject, SCStreamOutput, SCStreamDelegate {
  private var stream: SCStream?
  private let output: (CMSampleBuffer) -> Void
  private let failure: (Error) -> Void

  init(output: @escaping (CMSampleBuffer) -> Void, failure: @escaping (Error) -> Void) {
    self.output = output
    self.failure = failure
  }

  @MainActor
  func start(window: NSWindow, queue: DispatchQueue) async throws {
    guard #available(macOS 14.4, *) else {
      throw ClipError("App capture requires macOS 14.4 or later. Choose Kit inset or Camera only.")
    }
    let content = try await SCShareableContent.currentProcess
    try Task.checkCancellation()
    guard let own = content.windows.first(where: { $0.windowID == window.windowNumber }),
          !window.isMiniaturized else {
      throw ClipError("Show the AutoDrum window and try the preview again.")
    }
    let filter = SCContentFilter(desktopIndependentWindow: own)
    let config = SCStreamConfiguration()
    config.width = 1920
    config.height = 1280
    config.minimumFrameInterval = CMTime(value: 1, timescale: 30)
    config.pixelFormat = kCVPixelFormatType_32BGRA
    config.showsCursor = true
    if #available(macOS 15, *) { config.showMouseClicks = true }
    config.capturesAudio = false
    config.includeChildWindows = true
    config.ignoreShadowsSingleWindow = true
    config.ignoreGlobalClipSingleWindow = true
    config.scalesToFit = true
    config.preservesAspectRatio = true
    config.streamName = "AutoDrum"
    let stream = SCStream(filter: filter, configuration: config, delegate: self)
    try stream.addStreamOutput(self, type: .screen, sampleHandlerQueue: queue)
    self.stream = stream
    try await stream.startCapture()
    if Task.isCancelled { stop() }
    try Task.checkCancellation()
  }

  @MainActor
  func stop() {
    stream?.stopCapture(completionHandler: nil)
    stream = nil
  }

  func stream(_ stream: SCStream, didOutputSampleBuffer sample: CMSampleBuffer,
              of type: SCStreamOutputType) {
    guard type == .screen, sample.isValid, sample.imageBuffer != nil else { return }
    if let info = (CMSampleBufferGetSampleAttachmentsArray(sample, createIfNecessary: false)
          as? [[SCStreamFrameInfo: Any]])?.first,
        let raw = info[.status] as? Int, raw != SCFrameStatus.complete.rawValue { return }
    output(sample)
  }

  func stream(_ stream: SCStream, didStopWithError error: Error) { failure(error) }
}
