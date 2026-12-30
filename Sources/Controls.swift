import SwiftUI

extension Color {
  init(_ code: Int) {
    self.init(
      .sRGB, red: Double((code >> 16) & 255) / 255, green: Double((code >> 8) & 255) / 255,
      blue: Double(code & 255) / 255, opacity: 1)
  }
  static let ember = Color(0xff743d), ink = Color(0x111214), panel = Color(0x1c1e21)
  static let slot = Color(0x121315), border = Color(0x35373b), muted = Color(0x9fa3aa)
  static let signal = Color(0x68dfb0), paper = Color(0xf3f2ef)
}
extension Font {
  static func digits(_ size: CGFloat = 12) -> Font {
    .system(size: size, weight: .medium, design: .monospaced)
  }
}
struct LabelCaps: View {
  var title: String
  var color: Color = .muted
  init(_ title: String, _ color: Color = .muted) {
    self.title = title
    self.color = color
  }
  var body: some View {
    Text(title.uppercased()).font(.system(size: 10.5, weight: .bold)).tracking(1.35)
      .foregroundStyle(color)
  }
}
struct Line: View {
  var body: some View { Rectangle().fill(Color.border).frame(height: 1) }
}
struct Tile: ButtonStyle {
  var main = false
  var active = false
  func makeBody(configuration: Configuration) -> some View {
    configuration.label.font(.system(size: 13, weight: .semibold))
      .foregroundColor(main ? Color(0x20160e) : active ? Color.ember : Color.paper)
      .padding(.horizontal, 14).frame(height: main ? 44 : 36)
      .background(
        RoundedRectangle(cornerRadius: 8).fill(
          main ? Color.ember : active ? Color(0x43291f) : Color(0x2c2e32))
      )
      .overlay(
        RoundedRectangle(cornerRadius: 8).stroke(main ? .white.opacity(0.15) : .white.opacity(0.09))
      )
      .opacity(configuration.isPressed ? 0.7 : 1)
      .contentShape(Rectangle())
  }
}
struct SmallButton: View {
  var icon: String, hint: String
  var action: () -> Void
  @LocalState var hover = false
  var body: some View {
    Button(action: action) {
      Image(systemName: icon).font(.system(size: 15, weight: .medium))
        .foregroundStyle(hover ? Color.paper : Color.muted)
        .frame(width: 28, height: 28).background(
          hover ? Color.white.opacity(0.08) : .clear, in: RoundedRectangle(cornerRadius: 6)
        )
        .contentShape(Rectangle())
    }.buttonStyle(.plain).help(hint).accessibilityLabel(hint).onHover { hover = $0 }
  }
}
struct Heading: View {
  var title: String
  var icon: String
  var body: some View {
    HStack(spacing: 9) {
      Image(systemName: icon).font(.system(size: 15, weight: .semibold)).foregroundStyle(
        Color.ember)
      Text(title).font(.system(size: 17, weight: .semibold))
    }.foregroundStyle(Color.paper)
  }
}
struct Select: View {
  var name: String, value: String, items: [String]
  var action: (Int) -> Void
  @Environment(\.isEnabled) var enabled
  @LocalState var hover = false
  var body: some View {
    Menu {
      ForEach(items.indices, id: \.self) { i in
        Button {
          action(i)
        } label: {
          if value == items[i] { Label(items[i], systemImage: "checkmark") } else { Text(items[i]) }
        }
      }
    } label: {
      HStack(spacing: 6) {
        Text(value).font(.system(size: 13, weight: .medium)).lineLimit(1).truncationMode(.middle)
        Spacer(minLength: 0)
        Image(systemName: "chevron.up.chevron.down").font(.system(size: 10, weight: .semibold))
          .foregroundStyle(Color.muted)
      }.padding(.horizontal, 12).frame(maxWidth: .infinity, minHeight: 36)
        .background(Color.slot, in: RoundedRectangle(cornerRadius: 7))
        .overlay(
          RoundedRectangle(cornerRadius: 7).stroke(hover && enabled ? Color.muted : Color.border)
        )
        .contentShape(Rectangle())
    }.menuStyle(.button).buttonStyle(.plain).menuIndicator(.hidden)
      .accessibilityLabel(name).help(name).onHover { hover = $0 }.opacity(enabled ? 1 : 0.74)
  }
}
struct Switcher: View {
  var names: [String]
  @Binding var index: Int
  @Environment(\.isEnabled) var enabled
  var body: some View {
    HStack(spacing: 2) {
      ForEach(names.indices, id: \.self) { i in
        Button {
          index = i
        } label: {
          Text(names[i]).font(.system(size: 12, weight: .semibold)).lineLimit(1)
            .foregroundStyle(i == index ? Color.paper : Color.muted)
            .frame(maxWidth: .infinity, minHeight: 28)
            .background(
              i == index ? Color(0x404247) : .clear, in: RoundedRectangle(cornerRadius: 5)
            )
            .contentShape(Rectangle())
        }.buttonStyle(.plain).accessibilityAddTraits(i == index ? .isSelected : [])
      }
    }.padding(3).background(Color.slot, in: RoundedRectangle(cornerRadius: 7))
      .overlay(RoundedRectangle(cornerRadius: 7).stroke(Color.border))
      .opacity(enabled ? 1 : 0.5)
  }
}
struct Fader: View {
  var name: String
  @Binding var value: Double
  var limits: ClosedRange<Double> = 0...100
  var unit = "%"
  var fixed: Double? = nil
  var boostedLevel = false
  @LocalState var hover = false
  @Environment(\.isEnabled) var enabled
  var body: some View {
    let lower = limits.lowerBound
    let upper = limits.upperBound
    let fraction = min(1, max(0, (value - lower) / (upper - lower)))
    // With square-law gain the old maximum (100%) sits halfway along a 0–400% fader.
    let t = boostedLevel ? sqrt(fraction) : fraction
    let boosting = boostedLevel && value > 100
    let gain = boosting ? String(format: "+%.1f dB   ", 20 * log10(value / 100)) : ""
    let readout = "\(gain)\(Int(value))\(unit)"
    VStack(spacing: 6) {
      HStack {
        Text(name).font(.system(size: 13, weight: .medium)).foregroundStyle(Color.paper)
        Spacer()
        Text(readout).font(.digits()).foregroundStyle(boosting ? Color.ember : Color.muted)
      }
      GeometryReader { geo in
        let w = max(2, geo.size.width - 12)
        ZStack(alignment: .leading) {
          Capsule().fill(Color(0x404247)).frame(height: 4)
          Capsule().fill(Color.ember).frame(width: 6 + t * w, height: 4)
          if boostedLevel {
            Rectangle().fill(Color.paper.opacity(0.8)).frame(width: 1, height: 10)
              .offset(x: 5.5 + w * 0.5)
          }
          Circle().fill(hover ? Color.white : Color.paper).frame(width: 12, height: 12)
            .shadow(color: .black.opacity(0.5), radius: 2, y: 1).offset(x: t * w)
        }.frame(height: 16).contentShape(Rectangle())
          .gesture(
            DragGesture(minimumDistance: 0).onChanged { event in
              let x = max(0, min(1, (event.location.x - 6) / w))
              let next = lower + (boostedLevel ? x * x : x) * (upper - lower)
              let step = boostedLevel && next > 100 ? 5.0 : 1.0
              value = (next / step).rounded() * step
            }
          )
          .simultaneousGesture(
            TapGesture(count: 2).onEnded { if let fixed { value = fixed } }
          )
      }.frame(height: 16)
    }.onHover { hover = $0 }.opacity(enabled ? 1 : 0.45)
      .accessibilityElement().accessibilityLabel(name).accessibilityValue(readout)
      .accessibilityAdjustableAction { dir in
        value = min(upper, max(lower, value + (dir == .increment ? 1 : -1)))
      }
  }
}
struct LevelMeter: View {
  var name: String, level: Double
  var threshold: Double? = nil
  var body: some View {
    let db = 20 * log10(max(0.000001, level))
    VStack(spacing: 8) {
      HStack {
        Text(name).font(.system(size: 12, weight: .medium)).foregroundStyle(Color.muted)
        Spacer()
        Text(db < -60 ? "−∞ dB" : String(format: "%.1f dB", db)).font(.digits(11))
          .foregroundStyle(level > 0.98 ? Color.red : Color.muted)
      }
      GeometryReader { geo in
        HStack(spacing: 2) {
          ForEach(0..<30, id: \.self) { i in
            let tint: Color = i < 23 ? .signal : i < 28 ? .ember : .red
            RoundedRectangle(cornerRadius: 1).fill(
              db > Double((i - 30) * 2) ? tint : Color(0x41444a))
          }
        }
        if let threshold {
          Rectangle().fill(Color.paper).frame(width: 1.5, height: 13)
            .offset(x: geo.size.width * (threshold + 60) / 60, y: -3)
        }
      }.frame(height: 7)
    }
  }
}
typealias LocalState<T> = SwiftUI.State<T>
