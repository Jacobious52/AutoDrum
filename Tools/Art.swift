import CoreGraphics
import Foundation
import ImageIO
import UniformTypeIdentifiers

// Static textures for the playable surfaces, rendered once at build time.
// Coordinates in points, origin at the upper left.
typealias F = CGFloat
let rgb = CGColorSpaceCreateDeviceRGB()
var g: CGContext!
var seed: UInt32 = 452589
func rnd() -> F {
  seed = 1_664_525 &* seed &+ 1_013_904_223
  return F(seed) / 4_294_967_296
}
func c(_ hex: Int, _ a: F = 1, _ light: F = 1) -> CGColor {
  CGColor(
    red: min(1, F((hex >> 16) & 255) / 255 * light),
    green: min(1, F((hex >> 8) & 255) / 255 * light), blue: min(1, F(hex & 255) / 255 * light),
    alpha: a)
}
func image(_ path: String, _ size: F, _ pixels: Int, _ draw: () -> Void) {
  g = CGContext(
    data: nil, width: pixels, height: pixels, bitsPerComponent: 8, bytesPerRow: pixels * 4,
    space: rgb, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
  let z = F(pixels) / size
  g.translateBy(x: 0, y: F(pixels))
  g.scaleBy(x: z, y: -z)
  draw()
  let u = URL(fileURLWithPath: path) as CFURL
  let dst = CGImageDestinationCreateWithURL(u, UTType.png.identifier as CFString, 1, nil)!
  CGImageDestinationAddImage(dst, g.makeImage()!, nil)
  CGImageDestinationFinalize(dst)
}
func disc(_ r: F, _ color: CGColor, _ x: F = 0, _ y: F = 0) {
  g.setFillColor(color)
  g.fillEllipse(in: CGRect(x: x - r, y: y - r, width: 2 * r, height: 2 * r))
}
func ring(_ r: F, _ color: CGColor, _ width: F = 1) {
  g.setStrokeColor(color)
  g.setLineWidth(width)
  g.strokeEllipse(in: CGRect(x: -r, y: -r, width: 2 * r, height: 2 * r))
}
func box(_ x: F, _ y: F, _ w: F, _ h: F, _ radius: F = 0) -> CGPath {
  CGPath(
    roundedRect: CGRect(x: x, y: y, width: w, height: h), cornerWidth: radius, cornerHeight: radius,
    transform: nil)
}
func fill(_ p: CGPath, _ color: CGColor) {
  g.addPath(p)
  g.setFillColor(color)
  g.fillPath()
}
func grad(_ path: CGPath, _ colors: [Int], _ x: F, _ y: F, _ dx: F, _ dy: F) {
  g.saveGState()
  g.addPath(path)
  g.clip()
  let gr = CGGradient(colorsSpace: rgb, colors: colors.map { c($0) } as CFArray, locations: nil)!
  g.drawLinearGradient(
    gr, start: CGPoint(x: x, y: y), end: CGPoint(x: x + dx, y: y + dy),
    options: [.drawsBeforeStartLocation, .drawsAfterEndLocation])
  g.restoreGState()
}
func radial(_ r: F, _ colors: [Int], _ x: F = 0, _ y: F = 0) {
  let gr = CGGradient(colorsSpace: rgb, colors: colors.map { c($0) } as CFArray, locations: nil)!
  g.drawRadialGradient(
    gr, startCenter: CGPoint(x: x, y: y), startRadius: 0, endCenter: .zero, endRadius: r,
    options: [])
}
func local(_ x: F, _ y: F, _ a: F = 0, _ block: () -> Void) {
  g.saveGState()
  g.translateBy(x: x, y: y)
  g.rotate(by: a)
  block()
  g.restoreGState()
}
let steel = [0x18191a, 0x848585, 0xfaf9ef, 0x52565a, 0x181919, 0xacada7, 0x21262a]
func metal(_ radius: F, _ color: Int, _ phase: F = 0, _ amp: F = 1) {
  // Brushed reflections across a spun metal surface.
  disc(radius, c(color))
  for i in 0..<720 {
    let a = F(i) * F.pi / 360
    let phi = a + phase
    var light: F = 0.81 + amp * (0.27 * sin(phi * 2) + 0.18 * sin(phi * 4) + 0.065 * sin(phi * 9))
    light += amp * 0.36 * pow(abs(cos(phi * 2 + 0.6)), 12)
    light += amp * 0.21 * pow(abs(sin(phi * 3 - 0.7)), 22)
    g.setFillColor(c(color, 1, light))
    g.move(to: .zero)
    g.addLine(to: CGPoint(x: cos(a) * radius, y: sin(a) * radius))
    g.addLine(to: CGPoint(x: cos(a + 0.014) * radius, y: sin(a + 0.014) * radius))
    g.fillPath()
  }
}
func bolt(_ x: F, _ y: F, _ r: F) {
  local(x, y) {
    disc(r + 0.8, c(0x111112))
    radial(r, [0xe6e0d5, 0x62676c, 0x1e2327, 0xbcbfbc], -r * 0.26, -r * 0.3)
    fill(box(-r * 0.35, -r * 0.35, r * 0.7, r * 0.7, 0.35), c(0x1d1d1d))
  }
}
func head(_ snare: Bool) {
  disc(92, c(0x0a0a0b), 0, 3)
  metal(91, 0x8b8c8e, 1.4, 1.55)
  ring(90, c(0x111315), 1.5)
  metal(87, 0x484b4d, 0.5, 1.25)
  ring(86, c(0xfff6d4, 0.36))
  ring(82, c(0x0a0c0e), 1.7)
  radial(
    80,
    snare
      ? [0xeee9db, 0xdedbd0, 0xcccac4, 0xb4b5b3, 0x737474]
      : [0x595b5d, 0x474a50, 0x393b40, 0x2c2e33, 0x17191e], -23, -33)
  for _ in 0..<34000 {
    let d = sqrt(rnd()) * 78
    let a = rnd() * 6.283
    disc(
      0.15 + rnd() * 0.51, c(rnd() > 0.5 ? 0xffffff : 0x090708, rnd() * 0.085), d * cos(a),
      d * sin(a))
  }
  ring(76, c(0, 0.27), 0.7)
  ring(73.6, c(0xffffff, 0.13), 0.85)
  ring(68, c(0x131415, 0.18), snare ? 0.75 : 2.2)
  if !snare {
    ring(65, c(0xe4e7e9, 0.08))
    ring(61, c(0, 0.17), 3.2)
  }
  for i in 0..<(snare ? 10 : 8) {
    local(0, 0, F(i) * 2 * F.pi / (snare ? 10 : 8)) {
      grad(box(-6, -95, 12, 13, 3), steel, -6, 0, 12, 0)
      bolt(0, -88.5, 3.65)
    }
  }
  local(0, -54) {
    for i in -1...1 {
      local(F(i) * 5, 0, 0.38) {
        fill(box(-1.6, -5, 3.2, 10, 0.6), c(snare ? 0x131313 : 0xffffff, 0.56))
      }
    }
  }
}
func cymbal(_ kind: Int) {
  let gold = [0xc79354, 0xb58d5c, 0xa28357, 0xba8650][kind]
  disc(94, c(0x271908), 0, 2)
  metal(93.5, gold, F(kind) * 0.65 + 1.3, 0.96)
  for i in 40...226 {
    let r = F(i) * 0.41
    ring(r, c(i % 2 == 0 ? 0x3a2109 : 0xffefbe, 0.05 + rnd() * 0.23), 0.27 + rnd() * 0.28)
  }
  for _ in 0..<3800 {
    let d = sqrt(rnd()) * 90
    let a = rnd() * 6.283
    disc(
      0.25 + rnd() * 1.08, c(rnd() > 0.5 ? 0xffebac : 0x241100, rnd() * 0.085), d * cos(a),
      d * sin(a))
  }
  ring(93, c(0xffde97, 0.72), 0.8)
  ring(92, c(0x30200e, 0.32))
  if kind == 3 {
    ring(80, c(0x392111, 0.34), 3)
    ring(77, c(0xffdf92, 0.45), 2)
    for i in 0..<9 {
      local(0, 0, F(i) * 2 * F.pi / 9) {
        disc(7.9, c(0xf4cb8c), 0, -62)
        disc(7.3, c(0x151413), 0, -62.7)
      }
    }
  }
  if kind == 2 { ring(88, c(0x302112, 0.65), 1.7) }
  let bell: F = kind == 1 ? 24 : 19
  ring(bell, c(0x231406, 0.45), 3)
  metal(bell, gold, 0.14)
  radial(bell * 0.81, [0xf8d09c, 0xb68c58, 0x73502b], -5, -6)
  disc(9, c(0x110f0c, 0.84))
  ring(8, c(0x393329))
  bolt(0, 0, 5.4)
  local(0, 0, -0.55) { grad(box(-7, -1.7, 14, 3.4, 1), steel, 0, -2, 0, 4) }
}
func kick() {
  // Curved shell between two wood hoops, with low-mounted pedal.
  grad(
    box(-85, -85, 170, 147, 15), [0x07080a, 0x2d3034, 0x4c4f55, 0x333538, 0x15161a, 0x0c0d11], -85,
    0, 170, 0)
  for y: F in [-82, 46] {
    grad(box(-89, y, 178, 12, 3), [0x1f1b1c, 0x534741, 0x211919, 0x0b0a0b], -89, y, 178, 0)
    grad(box(-89, y + 2, 178, 2, 1), steel, -89, y, 178, 0)
    grad(box(-86, y + 8, 172, 1.5), [0x753521, 0xf77944, 0x8c3920], -86, y, 172, 0)
  }
  for x: F in [-80, -45, 45, 80] {
    for y: F in [-74, 12] {
      grad(box(x - 1.8, y, 3.6, 37, 1), steel, x - 2, 0, 4, 0)
      grad(box(x - 5, y + (y < 0 ? 15 : 0), 10, 24, 3), steel, x - 5, 0, 10, 0)
      bolt(x, y + (y < 0 ? 34 : 4), 2.7)
    }
  }
  for i in -1...1 {
    local(F(i) * 11, -14, 0.4) { fill(box(-3.5, -14, 7, 28, 1), c(0xf4efe8, 0.88)) }
  }
  for x: F in [-11, 11] {
    grad(box(x - 1.5, 40, 3, 46), steel, x - 1.5, 0, 3, 0)
    grad(box(x - 6, 37, 12, 12, 2), steel, x - 6, 0, 12, 0)
  }
  grad(box(-28, 73, 56, 11, 3), steel, 0, 73, 0, 11)
}
for (i, name) in ["Crash", "Ride", "Hat", "China", "Tom", "Snare", "Kick"].enumerated() {
  image("Resources/" + name + ".png", 200, 540) {
    local(100, 100) {
      if i < 4 { cymbal(i) } else if i < 6 { head(i == 5) } else { kick() }
    }
  }
}
for size in [16, 32, 128, 256, 512] {
  for scale in [1, 2] {
    image(
      ".build/Drum.iconset/icon_\(size)x\(size)" + (scale == 2 ? "@2x" : "") + ".png", 200,
      size * scale
    ) {
      grad(box(9, 9, 182, 182, 42), [0x494b51, 0x24252a, 0x101114], 0, 9, 0, 182)
      local(100, 100) {
        ring(68, c(0x111115), 6)
        ring(65, c(0xff7139), 6)
        ring(57, c(0xa7a7a6, 0.41), 1)
        for i in -1...1 {
          local(F(i) * 25, 0, 0.38) {
            grad(box(-8, -32, 16, 64, 2), [0xffaf74, 0xff6022], 0, -32, 0, 64)
          }
        }
      }
    }
  }
}
