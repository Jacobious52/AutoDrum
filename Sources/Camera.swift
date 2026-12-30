import AVFoundation

// The session is configured and started on its own queue. Connect only
// the video port of the selected camera. Audio is opt-in and comes from
// a specific microphone, never the system default or the selected guitar interface.
final class Camera: NSObject, AVCaptureVideoDataOutputSampleBufferDelegate,
  AVCaptureAudioDataOutputSampleBufferDelegate
{
  static func requestAccess(for media: AVMediaType) async -> Bool {
    await AVCaptureDevice.requestAccess(for: media)
  }

  private let config = DispatchQueue(label: "AutoDrum.camera", qos: .userInitiated)
  private let session = AVCaptureSession()
  private let frames = AVCaptureVideoDataOutput()
  private let voice = AVCaptureAudioDataOutput()
  private let output: (CMSampleBuffer, Double, Bool) -> Void
  private let failure: (Error) -> Void
  private var observers: [NSObjectProtocol] = []

  init(output: @escaping (CMSampleBuffer, Double, Bool) -> Void, failure: @escaping (Error) -> Void) {
    self.output = output
    self.failure = failure
  }

  func start(camera: AVCaptureDevice?, mic: AVCaptureDevice?, queue: DispatchQueue) {
    config.async { [self] in
      do {
        try configure(camera: camera, mic: mic, queue: queue)
        for name in [AVCaptureSession.runtimeErrorNotification, AVCaptureSession.wasInterruptedNotification] {
          let token = NotificationCenter.default.addObserver(forName: name, object: session, queue: nil) {
            [weak self] note in
            let error = note.userInfo?[AVCaptureSessionErrorKey] as? Error
            self?.failure(error ?? ClipError("Camera or microphone interrupted. Check the selected devices."))
          }
          observers.append(token)
        }
        session.startRunning()
        if !session.isRunning { throw ClipError("The selected capture device could not start.") }
      } catch { failure(error) }
    }
  }

  private func configure(camera: AVCaptureDevice?, mic: AVCaptureDevice?, queue: DispatchQueue) throws {
    session.beginConfiguration()
    defer { session.commitConfiguration() }
    func connect(_ device: AVCaptureDevice, _ type: AVMediaType, _ output: AVCaptureOutput) throws {
      let input = try AVCaptureDeviceInput(device: device)
      let problem = ClipError("Could not open \(device.localizedName). Check that it is available.")
      guard let port = input.ports.first(where: { $0.mediaType == type }),
            session.canAddInput(input) else { throw problem }
      session.addInputWithNoConnections(input)
      guard session.canAddOutput(output) else { throw problem }
      session.addOutputWithNoConnections(output)
      let connection = AVCaptureConnection(inputPorts: [port], output: output)
      guard session.canAddConnection(connection) else { throw problem }
      session.addConnection(connection)
      if type == .video && connection.isVideoMirroringSupported {
        connection.automaticallyAdjustsVideoMirroring = false
        connection.isVideoMirrored = false
      }
    }
    if let camera {
      frames.alwaysDiscardsLateVideoFrames = true
      frames.videoSettings = [
        kCVPixelBufferPixelFormatTypeKey as String: kCVPixelFormatType_32BGRA
      ]
      frames.setSampleBufferDelegate(self, queue: queue)
      try connect(camera, .video, frames)
      for preset: AVCaptureSession.Preset in [.hd1920x1080, .hd1280x720, .high] {
        if session.canSetSessionPreset(preset) {
          session.sessionPreset = preset
          break
        }
      }
    }
    if let mic {
      voice.audioSettings = [
        AVFormatIDKey: kAudioFormatLinearPCM, AVNumberOfChannelsKey: 1, AVSampleRateKey: 48000,
        AVLinearPCMIsFloatKey: true, AVLinearPCMBitDepthKey: 32, AVLinearPCMIsBigEndianKey: false,
        AVLinearPCMIsNonInterleaved: false,
      ]
      voice.setSampleBufferDelegate(self, queue: queue)
      try connect(mic, .audio, voice)
    }
  }

  func captureOutput(_ sender: AVCaptureOutput, didOutput sample: CMSampleBuffer,
                     from connection: AVCaptureConnection) {
    guard sample.isValid, let clock = session.synchronizationClock else { return }
    let exposure = CMSyncConvertTime(sample.presentationTimeStamp, from: clock,
                                     to: CMClockGetHostTimeClock()).seconds
    guard exposure.isFinite else { return }
    output(sample, exposure, sender === voice)
  }

  func stop() {
    config.async { [self] in
      observers.forEach { NotificationCenter.default.removeObserver($0) }
      observers.removeAll()
      frames.setSampleBufferDelegate(nil, queue: nil)
      voice.setSampleBufferDelegate(nil, queue: nil)
      if session.isRunning { session.stopRunning() }
    }
  }
}
