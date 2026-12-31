import SwiftUI

struct Piece: Identifiable {
  let id: Int, name: String, image: NSImage
  let x: CGFloat, y: CGFloat, d: CGFloat
  init(_ id: Int, _ name: String, _ asset: String, _ x: CGFloat, _ y: CGFloat, _ d: CGFloat) {
    self.id = id
    self.name = name
    self.image =
      Bundle.main.url(forResource: asset, withExtension: "png").flatMap { NSImage(contentsOf: $0) }
      ?? NSImage(size: NSSize(width: 200, height: 200))
    self.x = x
    self.y = y
    self.d = d
  }
  static let all = KitPart.all.map { Piece($0.id, $0.name, $0.asset, $0.x, $0.y, $0.d) }
}
struct DrumSurface: View {
  let part: Piece
  var intensity: Double
  var strike: (Int) -> Void
  @LocalState private var hover = false
  var body: some View {
    Button {
      if NSEvent.modifierFlags.contains(.option) && part.id == 2 {
        strike(3)
      } else if NSEvent.modifierFlags.contains(.option) && part.id == 4 {
        strike(10)
      } else {
        strike(part.id)
      }
    } label: {
      ZStack {
        Image(nsImage: part.image).resizable().scaledToFit()
          .brightness(intensity * 0.19 + (hover ? 0.06 : 0))
          .shadow(color: .black.opacity(0.84), radius: 9, x: 1, y: 9)
          .shadow(color: Color.ember.opacity(intensity), radius: 10)
          .scaleEffect(1 - intensity * 0.035)
        if part.id == 0 {
          RoundedRectangle(cornerRadius: 12).stroke(Color.ember.opacity(intensity), lineWidth: 3)
            .padding(15)
        } else {
          Circle().stroke(Color.ember.opacity(intensity), lineWidth: 3).padding(6)
        }
        if hover {
          Text(part.name).font(.system(size: 12, weight: .bold)).foregroundStyle(.white)
            .padding(.horizontal, 10).padding(.vertical, 5).background(
              .black.opacity(0.8), in: Capsule())
        }
      }.contentShape(Circle())
    }.buttonStyle(.plain).onHover { hover = $0 }
      .accessibilityLabel(part.name)
      .help(
        part.id == 2
          ? "Option-click for an open hi-hat"
          : part.id == 4 ? "Option-click for the bell" : part.name)
  }
}
struct KitView: View {
  @ObservedObject var studio: Studio
  func intensity(_ id: Int) -> Double {
    let f = studio.meters.flashes
    return id == 2 ? max(f[2], f[3]) : id == 4 ? max(f[4], f[10]) : f[id]
  }
  var body: some View {
    GeometryReader { geo in
      let s = min(geo.size.width / 600, geo.size.height / 454)
      ZStack {
        Canvas { ctx, _ in
          ctx.scaleBy(x: s, y: s)
          for (x, y) in [
            (111.0, 112.0), (487.0, 109.0), (520.0, 266.0), (91.0, 275.0), (410.0, 351.0),
            (212.0, 348.0),
          ] {
            for i in 0..<3 {
              let a = Double(i) * 2 * Double.pi / 3 + 0.48
              let to = CGPoint(x: x + cos(a) * 94, y: y + sin(a) * 94)
              var path = Path()
              path.move(to: CGPoint(x: x, y: y))
              path.addLine(to: to)
              ctx.stroke(path, with: .color(.black), lineWidth: 8)
              ctx.stroke(path, with: .color(Color(0x696b6f)), lineWidth: 4)
              ctx.stroke(path, with: .color(Color(0x27292d)), lineWidth: 2)
              ctx.fill(
                Path(ellipseIn: CGRect(x: to.x - 4, y: to.y - 4, width: 8, height: 8)),
                with: .color(.black))
            }
          }
          for x: CGFloat in [293, 314] {
            let rect = CGRect(x: x - 8, y: 165, width: 16, height: 106)
            let p = Path(roundedRect: rect, cornerRadius: 6)
            ctx.fill(p, with: .color(Color(0x414246)))
            ctx.stroke(p, with: .color(Color(0x111214)), lineWidth: 3)
            for y in stride(from: 188, to: 262, by: 7) {
              ctx.fill(
                Path(CGRect(x: x - 6, y: CGFloat(y), width: 12, height: 3)),
                with: .color(.black.opacity(0.66)))
            }
          }
        }.allowsHitTesting(false)
        ForEach(Piece.all) { p in
          DrumSurface(part: p, intensity: intensity(p.id), strike: studio.strike)
            .frame(width: p.d * s, height: p.d * s).position(x: p.x * s, y: p.y * s)
        }
      }.frame(width: 600 * s, height: 454 * s).position(
        x: geo.size.width / 2, y: geo.size.height / 2)
    }
  }
}
struct BeatBar: View {
  @ObservedObject var studio: Studio
  var body: some View {
    let m = studio.meters
    let style = studio.audibleStyle
    let current = m.beat < 0 ? -1 : Int((m.progress * Double(style.pulses * 4)).rounded())
    HStack(spacing: 16) {
      LabelCaps(style.meter)
      HStack(spacing: 8) {
        ForEach(0..<4, id: \.self) { beat in
          if studio.countIn {
            Text("\(beat + 1)").font(.digits(14).bold())
              .foregroundStyle(beat == m.beat ? Color.ink : Color.muted)
              .frame(maxWidth: .infinity).frame(height: 25)
              .background(
                beat == m.beat ? Color.ember : Color(0x303135),
                in: RoundedRectangle(cornerRadius: 5))
          } else {
            HStack(spacing: 3) {
              ForEach(0..<style.pulses, id: \.self) { sub in
                let step = beat * style.pulses + sub
                RoundedRectangle(cornerRadius: 2)
                  .fill(
                    step == current
                      ? Color.ember
                      : step < current
                        ? Color.ember.opacity(0.36) : sub == 0 ? Color(0x55575e) : Color(0x34363a)
                  )
                  .frame(height: sub == 0 ? 14 : 9)
              }
            }
          }
        }
      }
      Text(m.bar == 0 ? "BAR  –" : String(format: "BAR %02d", m.bar)).font(.digits())
        .foregroundStyle(Color.muted)
    }.padding(.horizontal, 22).frame(height: 48)
  }
}
