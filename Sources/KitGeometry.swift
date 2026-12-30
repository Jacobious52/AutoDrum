import Foundation

// Draw the same kit in the main window and the video inset.
struct KitPart {
  static let styles = ["Metalcore", "Breakdown", "Thrash", "Blast beat", "Groove", "Kicks only"]
  let id: Int, name: String, asset: String
  let x: CGFloat, y: CGFloat, d: CGFloat
  init(_ id: Int, _ name: String, _ asset: String, _ x: CGFloat, _ y: CGFloat, _ d: CGFloat) {
    self.id = id
    self.name = name
    self.asset = asset
    self.x = x
    self.y = y
    self.d = d
  }
  static let all = [
    KitPart(0, "Kick", "Kick", 300, 108, 214),
    KitPart(7, "High tom", "Tom", 237, 196, 147),
    KitPart(8, "Mid tom", "Tom", 374, 198, 156),
    KitPart(9, "Floor tom", "Tom", 410, 351, 190),
    KitPart(1, "Snare", "Snare", 212, 348, 182),
    KitPart(4, "Ride", "Ride", 487, 109, 208),
    KitPart(5, "Crash", "Crash", 111, 112, 193),
    KitPart(6, "China", "China", 520, 266, 153),
    KitPart(2, "Hi-hat", "Hat", 91, 275, 155),
  ]
}
