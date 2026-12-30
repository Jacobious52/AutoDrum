import CoreAudio
import Foundation

@main struct RoutingTests {
  static func device(_ id: UInt32, _ name: String, _ inputs: UInt32, _ outputs: UInt32,
                     _ transport: UInt32 = kAudioDeviceTransportTypeUSB) -> Device {
    var raw = ADDevice()
    raw.id = id
    raw.inputs = inputs
    raw.outputs = outputs
    raw.rate = 48000
    raw.transport = transport
    withUnsafeMutableBytes(of: &raw.name) { $0.copyBytes(from: name.utf8) }
    withUnsafeMutableBytes(of: &raw.uid) { $0.copyBytes(from: "device-\(id)".utf8) }
    return Device(raw)
  }
  static func main() throws {
    let usb = device(1, "USB Audio", 2, 2)
    let multi = device(2, "Interface", 8, 5, kAudioDeviceTransportTypeThunderbolt)
    let monitor = device(3, "Monitors", 0, 2, kAudioDeviceTransportTypeBuiltIn)
    let mic = device(4, "Built-in", 1, 0, kAudioDeviceTransportTypeBuiltIn)
    let nano = device(5, "nAnO cOrTeX", 4, 4)
    let webcam = device(6, "USB Webcam Microphone", 1, 0)
    let mono = device(7, "Solo", 1, 1)
    let inputOnly = device(8, "Guitar cable", 1, 0)
    var named = usb
    named.inputLabels = ["Instrument", "Input 2"]
    named.outputLabels = ["Speakers", "Headphones"]
    precondition(named.inputNames == ["Input 1 · Instrument", "Input 2"])
    precondition(named.outputNames[0].contains("Speakers"))
    let all = [monitor, mic, webcam, usb, multi, nano, mono, inputOnly]
    var s = Settings()
    s.reconcile([monitor, mic, webcam], preferred: 3)
    precondition(s.inputUID.isEmpty && s.outputUID == monitor.uid)
    s.reconcile([monitor, mic, webcam, usb], preferred: 3)
    precondition(s.inputUID == usb.uid && s.outputUID == usb.uid && s.monitor == 0)
    precondition(s.fxBus(usb) == nil && s.params(usb).clipGuitar == 1)
    s.monitor = 2
    precondition(s.params(usb).clipGuitar == 2)
    s.clipSource = .input
    precondition(s.params(usb).monitor == 2 && s.params(usb).clipGuitar == 1)
    s.monitor = 0
    s.clipSource = .amp
    precondition(s.params(usb).clipGuitar == 2 && s.params(usb).monitor == 0)
    s.fx = Bus(first: 1, stereo: false)
    s.clipSource = .automatic
    precondition(s.params(usb).clipGuitar == 3 && s.fxBus(usb)?.numbers == "2")
    s.monitor = 3
    s.selectChannel(1, input: usb)
    precondition(s.fx == nil && s.monitor == 0 && s.resolvedSource(usb) == .input)
    s.selectInput(multi)
    s.selectChannel(4, input: multi)
    s.fx = Bus(first: 1, stereo: true)
    s.monitor = 3
    s.pair = 1
    precondition(s.outputBus(multi)?.numbers == "3–4")
    precondition(s.fxBus(multi)?.numbers == "2–3")
    precondition(multi.outputBuses.last == Bus(first: 4, stereo: false))
    precondition(multi.returns(excluding: 4).allSatisfy {
      $0.first != 4 && (!$0.stereo || $0.first != 3)
    })
    s.selectOutput(monitor)
    s.reconcile(all, preferred: 3)
    precondition(s.inputUID == multi.uid && s.outputUID == monitor.uid && s.monitor == 3)
    s.selectInput(mono)
    precondition(s.outputBus(mono) == Bus(first: 0, stereo: false))
    precondition(mono.returns(excluding: 0).isEmpty)
    s.selectInput(mic)
    s.monitor = 2
    s.clipSource = .amp
    s.reconcile(all, preferred: 3)
    precondition(s.params(mic).monitor == 0 && s.params(mic).clipGuitar == 1)
    s.reconcile([webcam, inputOnly, monitor], preferred: 3)
    precondition(s.inputUID == inputOnly.uid && s.outputUID == monitor.uid)
    s.reconcile([nano, usb], preferred: 1)
    precondition(s.inputUID == nano.uid && s.outputUID == nano.uid)
    precondition(nano.outputBuses == [Bus(first: 0, stereo: true)])
    precondition(s.fxBus(nano) == Bus(first: 2, stereo: true) && s.params(nano).clipGuitar == 3)
    s.monitor = 3
    s.selectChannel(1, input: nano)
    precondition(s.monitor == 0 && s.fxBus(nano) == nil && s.params(nano).clipGuitar == 1)
    s.selectChannel(0, input: nano)
    s.drums = 384
    s.bpm = 136
    s.monitor = 3
    // A previous installation has none of the new optional preferences.
    var old = try JSONSerialization.jsonObject(with: JSONEncoder().encode(s)) as! [String: Any]
    for key in ["savedAmp", "savedSource", "returnFirst", "returnStereo"] { old.removeValue(forKey: key) }
    var legacy = try JSONDecoder().decode(Settings.self, from: JSONSerialization.data(withJSONObject: old))
    legacy.reconcile(all, preferred: 3)
    precondition(legacy.drums == 384 && legacy.bpm == 136 && legacy.monitor == 3)
    precondition(legacy.params(nano).clipGuitar == 3 && legacy.amp == AmpSettings())
    legacy.reconcile([usb, monitor], preferred: 3)
    precondition(legacy.inputUID == usb.uid && legacy.outputUID == usb.uid && legacy.monitor == 0)
    precondition(legacy.params(usb).clipGuitar == 1 && legacy.fxBus(usb) == nil)
    legacy.reconcile([monitor, mic], preferred: 3)
    precondition(legacy.outputUID == monitor.uid)
    legacy.reconcile([monitor, mic, usb], preferred: 3)
    precondition(legacy.inputUID == usb.uid && legacy.outputUID == usb.uid)
    legacy.reconcile([monitor, mic], preferred: 3)
    legacy.selectOutput(monitor)
    legacy.reconcile([monitor, mic, usb], preferred: 3)
    precondition(legacy.outputUID == monitor.uid)
    print("Routing passed for mono, stereo, separate FX, split I/O, hot-plug, built-in mic, Nano and legacy settings.")
  }
}
