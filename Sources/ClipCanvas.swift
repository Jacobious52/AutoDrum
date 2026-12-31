import AVFoundation
import CoreImage
import CoreText
import ImageIO

// Reconstruct the drum hits at the camera exposure time. The preview and
// recorded movie share this drawing code, including instrument positions.
struct ClipStage {
  var time = 0.0, tempo = 0.0, progress = 0.0
  var style = 0, pedal = 1, bar = 0, status = 0
  var section = 0
  var feel = ADFeelRiff
  var lead = false
  var strikes = [Double](repeating: -.infinity, count: 11)

  func strength(_ id: Int, at t: Double) -> CGFloat {
    var hit = strikes[id]
    if id == 2 { hit = max(hit, strikes[3]) }
    if id == 4 { hit = max(hit, strikes[10]) }
    return CGFloat(max(0, min(1, (0.15 - (t - hit)) / 0.15)))
  }
}

struct StageHistory {
  private var counts: [UInt32]?
  private var state = ClipStage()
  private var frames: [ClipStage] = []

  mutating func add(_ block: inout ADClipBlock, at end: Double) {
    var change = false
    withUnsafeBytes(of: &block.hits) { raw in
      let values = raw.bindMemory(to: UInt32.self)
      if counts == nil { counts = Array(values) }
      for i in 0..<11 where counts?[i] != values[i] {
        state.strikes[i] = end
        counts?[i] = values[i]
        change = true
      }
    }
    if !change && !frames.isEmpty && end - state.time < 1.0 / 120
        && state.section == block.section && state.style == block.style
        && state.feel == block.feel && state.lead == (block.lead != 0) { return }
    state.time = end
    state.tempo = Double(block.tempo)
    state.progress = Double(block.progress)
    state.style = Int(block.style)
    state.section = Int(block.section)
    state.feel = Int(block.feel)
    state.pedal = Int(block.pedal)
    state.lead = block.lead != 0
    state.bar = Int(block.bar)
    state.status = Int(block.status)
    frames.append(state)
    while let first = frames.first, first.time < end - 1.5 { frames.removeFirst() }
  }
  func at(_ time: Double) -> ClipStage {
    frames.last { $0.time <= time } ?? frames.first ?? state
  }
}

final class ClipCanvas {
  static let bounds = CGRect(x: 0, y: 0, width: 1920, height: 1080)
  static let srgb = CGColorSpace(name: CGColorSpace.sRGB)!
  let context = CIContext(options: [.cacheIntermediates: false])
  private let kit: [(part: KitPart, image: CGImage)]
  private let ember = CGColor(srgbRed: 1, green: 0.455, blue: 0.24, alpha: 1)
  private let paper = CGColor(gray: 0.97, alpha: 1)
  private let grey = CGColor(gray: 0.72, alpha: 1)
  private let mint = CGColor(srgbRed: 0.41, green: 0.88, blue: 0.69, alpha: 1)
  private let dark = CGColor(srgbRed: 0.065, green: 0.069, blue: 0.077, alpha: 0.94)

  init(resources: URL? = Bundle.main.resourceURL) {
    kit = KitPart.all.compactMap { part in
      guard let url = resources?.appendingPathComponent(part.asset + ".png"),
        let source = CGImageSourceCreateWithURL(url as CFURL, nil),
        let image = CGImageSourceCreateThumbnailAtIndex(source, 0, [
          kCGImageSourceCreateThumbnailFromImageAlways: true,
          kCGImageSourceShouldCacheImmediately: true,
          kCGImageSourceThumbnailMaxPixelSize: Int(part.d)
        ] as CFDictionary)
      else { return nil }
      return (part, image)
    }
  }
  func inset(_ state: ClipStage, at time: Double) -> CGImage? {
    let w = 480, h = 490
    guard let g = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: 0,
                            space: Self.srgb, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)
    else { return nil }
    let edge = CGPath(roundedRect: CGRect(x: 1, y: 1, width: w - 2, height: h - 2),
                      cornerWidth: 26, cornerHeight: 26, transform: nil)
    g.setFillColor(dark)
    g.setStrokeColor(CGColor(gray: 1, alpha: 0.22))
    g.setLineWidth(2)
    g.addPath(edge)
    g.drawPath(using: .fillStroke)
    @discardableResult
    func label(_ text: String, _ x: CGFloat, _ y: CGFloat, _ size: CGFloat,
               _ color: CGColor, bold: Bool = false, right: Bool = false) -> CGFloat {
      let font = CTFontCreateWithName((bold ? "HelveticaNeue-Bold" : "HelveticaNeue-Medium") as CFString, size, nil)
      let line = CTLineCreateWithAttributedString(NSAttributedString(string: text, attributes: [
        NSAttributedString.Key(kCTFontAttributeName as String): font,
        NSAttributedString.Key(kCTForegroundColorAttributeName as String): color,
      ]))
      let width = CGFloat(CTLineGetTypographicBounds(line, nil, nil, nil))
      g.textPosition = CGPoint(x: right ? x - width : x, y: y)
      CTLineDraw(line, g)
      return width
    }
    let title = label("Auto", 25, 444, 30, paper, bold: true)
    label("Drum", 25 + title, 444, 30, ember, bold: true)
    let style = DrumStyle.lookup(state.style)
    let touch = state.feel == ADFeelOpen ? "Open" : state.feel == ADFeelMuted ? "Muted" :
      state.feel == ADFeelSpace ? "Rest" : "Smart"
    let solo = state.lead && state.feel != ADFeelSpace
    let phrase = solo ? "Lead" : state.pedal == 1 ? touch : state.pedal == 0 ? "Follow"
      : state.pedal == 3 ? "Band" : "16ths"
    label(style.name + "  /  " + phrase, 26, 415, 22, solo ? mint : grey)
    if state.tempo > 0 {
      label(String(format: "%.0f", state.tempo), 398, 443, 34, paper, bold: true, right: true)
      label("BPM", 455, 444, 20, grey, bold: true, right: true)
    }
    let status = state.status == 6 ? "Count-in" : state.section == 2 ? "Chorus" :
      state.section == 1 ? "Verse" : state.bar > 0 ? "Bar \(state.bar)" :
      state.status == 1 ? "Listening" : state.status == 4 ? "Follow" : "Ready"
    label(status, 455, 415, 22, grey, right: true)
    g.saveGState()
    g.translateBy(x: 19.5, y: 63)
    g.scaleBy(x: 0.735, y: 0.735)
    for (p, img) in kit {
      let hit = state.strength(p.id, at: time)
      let d = p.d * (1 - hit * 0.035)
      let rect = CGRect(x: p.x - d / 2, y: 454 - p.y - d / 2, width: d, height: d)
      g.saveGState()
      g.setShadow(offset: CGSize(width: 0, height: -5), blur: 10, color: CGColor(gray: 0, alpha: 0.9))
      g.draw(img, in: rect)
      g.restoreGState()
      if hit > 0 {
        g.saveGState()
        let inset: CGFloat = p.id == 0 ? 15 : 6
        let r = rect.insetBy(dx: inset, dy: inset)
        g.setAlpha(hit)
        g.setShadow(offset: .zero, blur: 14, color: ember)
        g.setStrokeColor(ember)
        g.setLineWidth(6)
        let shape = p.id == 0
          ? CGPath(roundedRect: r, cornerWidth: 12, cornerHeight: 12, transform: nil)
          : CGPath(ellipseIn: r, transform: nil)
        g.addPath(shape)
        g.strokePath()
        g.restoreGState()
      }
    }
    g.restoreGState()
    let count = 4 * style.pulses
    let step = state.bar > 0 ? Int(state.progress * Double(count)) : -1
    let stride = 104 / CGFloat(style.pulses)
    for i in 0..<count {
      let x = 26 + CGFloat(i) * stride + CGFloat((i / style.pulses) * 6)
      let height: CGFloat = i % style.pulses == 0 ? 21 : 13
      let rect = CGRect(x: x, y: 37 - height / 2, width: stride - 6, height: height)
      let color = i == step ? ember : i < step ? ember.copy(alpha: 0.48)! :
        CGColor(gray: i % style.pulses == 0 ? 0.42 : 0.25, alpha: 1)
      g.setFillColor(color)
      g.addPath(CGPath(roundedRect: rect, cornerWidth: 3, cornerHeight: 3, transform: nil))
      g.fillPath()
    }
    return g.makeImage()
  }

  // Scale to fit the complete window, including its own sheet or popover.
  // Keep the sides of the guitar visible in landscape camera footage.
  private func place(_ image: CIImage, in rect: CGRect, fill: Bool = false,
                     flip: Bool = false) -> CIImage {
    let size = image.extent
    let x = rect.width / size.width, y = rect.height / size.height
    let scale = fill ? max(x, y) : min(x, y)
    let sx = flip ? -scale : scale
    let layer = image.transformed(by: CGAffineTransform(
      a: sx, b: 0, c: 0, d: scale, tx: rect.midX - sx * size.midX, ty: rect.midY - scale * size.midY))
    return fill ? layer.cropped(to: rect) : layer
  }

  func composite(camera: CIImage, options: ClipOptions, stage: ClipStage, time: Double,
                 window: CGImage?) -> CIImage {
    let box = Self.bounds
    if options.layout.needsWindow, let window {
      let app = CIImage(cgImage: window)
      let background = CIImage(color: CIColor(red: 0.038, green: 0.041, blue: 0.052)).cropped(to: box)
      if options.layout == .app {
        return place(app, in: box).composited(over: background).cropped(to: box)
      }
      if options.largeCamera {
        let full = place(camera, in: box, fill: true, flip: options.mirror)
        let corner = CGRect(x: options.left ? 36 : 994, y: 404, width: 890, height: 640)
        let overlay = place(app, in: corner)
        return overlay.transformed(by: CGAffineTransform(
          translationX: 0, y: corner.maxY - overlay.extent.maxY)
        ).composited(over: full).cropped(to: box)
      }
      // A large, unobscured app view for walkthroughs. The camera and
      // live drums occupy their own column, visible even with Mixer open.
      let width: CGFloat = 526
      let columnX: CGFloat = options.left ? 24 : box.width - 24 - width
      let appX: CGFloat = options.left ? columnX + width + 22 : 24
      let area = CGRect(x: appX, y: 24, width: box.width - 70 - width, height: box.height - 48)
      let kitHeight = width * 490 / 480
      let camHeight = min(432, width * camera.extent.height / camera.extent.width)
      let y = (box.height - kitHeight - 16 - camHeight) * 0.5
      let cam = CGRect(x: columnX, y: y + kitHeight + 16, width: width, height: camHeight)
      let drums = CGRect(x: columnX, y: y, width: width, height: kitHeight)
      var frame = place(app, in: area).composited(over: background)
      frame = place(camera, in: cam, flip: options.mirror).composited(over: frame)
      if let image = inset(stage, at: time) {
        frame = place(CIImage(cgImage: image), in: drums).composited(over: frame)
      }
      return frame.cropped(to: box)
    }
    var frame = place(camera, in: box, fill: true, flip: options.mirror)
    if options.layout == .kit, let image = inset(stage, at: time) {
      let rect = CGRect(x: options.left ? 40 : 1400, y: 550, width: 480, height: 490)
      frame = place(CIImage(cgImage: image), in: rect).composited(over: frame)
    }
    return frame.cropped(to: box)
  }

  func preview(_ image: CIImage) -> CGImage? {
    let small = image.transformed(by: CGAffineTransform(scaleX: 0.5, y: 0.5))
    return context.createCGImage(small, from: small.extent)
  }
}
