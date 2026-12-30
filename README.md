# AutoDrum

**Live metal drums for guitar on macOS.** Plug into an audio interface and play a riff. The kick follows palm mutes, eases back for leads and comes back when you chug. Lock the pulse to keep the snare and cymbals going through rests.

**[Download AutoDrum 1.6 for Mac](https://github.com/Jacobious52/AutoDrum/releases/download/v1.6/AutoDrum-1.6-macOS-universal.dmg)** · [ZIP](https://github.com/Jacobious52/AutoDrum/releases/download/v1.6/AutoDrum-1.6-macOS-universal.zip) · [11-second demo](https://github.com/Jacobious52/AutoDrum/releases/download/v1.6/AutoDrum-1.6-demo.mp4) · [Dry vs. 5153](https://github.com/Jacobious52/AutoDrum/releases/download/v1.6/AutoDrum-1.6-dry-then-5153.m4a) · [Setup guide](GUIDE.md)

One download for **Apple silicon and Intel**, macOS 14 or newer. Includes the Forge drum kit, a boosted 5153 high-gain NAM A2 capture and three mic blends of a 4×12 cabinet. The installed app works offline without a DAW, plugin or account.

![AutoDrum following a riff with a USB audio interface, NAM monitoring and the Forge kit at 94 BPM](docs/AutoDrum.png)

## Install

1. Open the DMG, drag **AutoDrum** to **Applications**, eject the disk image and launch the app from Applications. If you downloaded the ZIP, unzip it and move the app to Applications.
2. The app is ad-hoc signed and **has not been notarized by Apple**. If macOS blocks the first launch, review [Apple’s guidance](https://support.apple.com/en-us/102445). For a download you trust, try opening it once, then look in **System Settings → Privacy & Security → Open Anyway**. You can also [build from source](#build-from-source).
3. Keep your listening volume low and click **Preview** to try the drums. Stop Preview before starting a live jam. macOS asks for microphone access when you use an audio interface.

## First jam

Select your device and the channel your guitar is plugged into under **Guitar**. Choose the device and channels feeding your headphones or speakers under **Drum output**. The app can use the same interface for both.

| Your setup | Guitar monitor | What to do |
| --- | --- | --- |
| Guitar plugged straight into an interface | **NAM** | Use the instrument or Hi-Z input. Turn off hardware direct monitoring. Open **Amp settings** for gain, presence, noise gate and cabinet. |
| Pedal, amp or interface you can already hear | **Off** | Leave hardware monitoring on. One guitar input is enough. |
| One cable from an effects unit you want to hear through the Mac | **Input** | Choose the channel carrying your tone and turn off hardware monitoring. |
| Dry guitar and a separate effects return | **Off** or **FX** | Choose the dry input for the drummer. In **Setup → Routing**, select the separate mono or stereo return. |
| Nano Cortex | **Off** | Select **Dry Input 1**. Drums bypass the effects on USB 1–2. Video defaults to the wet guitar on 3–4. See [Nano mix](GUIDE.md#balancing-drums-against-the-nano). |

Choose **Groove**, **Half-time** and **Smart**, then press **Start Jam**. Play four to eight steady chugs. Once the tempo locks, let a low note ring and switch back to chugging. **R** relearns the groove. **Space** stops the jam.

Prefer a click? Select **Fixed** and **Click until first pick**. The drums take over when you play.

## Play and record

- Switch between six styles and choose **Smart**, **Follow** for each detected pick, or **16ths** for steady double pedal. Adjust punch, intensity, fills, timing and the kit mixer.
- **Record** saves the selected guitar input before NAM, stereo drums and drum MIDI. Send MIDI to an external instrument if you prefer.
- **Video** or **⌘R** combines the app window, settings, webcam, guitar, drums and optional voice into one 1080p MP4. Choose **MP4 guitar** for input, NAM or a configured return. **⇧⌘M** mutes or resumes voice. Full-window capture requires macOS 14.4 or newer.
- Takes stay in `~/Music/AutoDrum` until you share them. The demo runs a continuous drop-D guitar take through the bundled amp. A waveform fills the webcam slot.

See [interface routing](GUIDE.md#first-jam), [amp settings](GUIDE.md#nam-amp), [troubleshooting](GUIDE.md#playing-and-tuning), [video](GUIDE.md#record-a-video) and [audio recording](GUIDE.md#record-audio-and-midi).

## Build from source

Use a current Swift toolchain and Apple Command Line Tools on macOS. The first build downloads checksum-pinned [NeuralAmpModelerCore](https://github.com/sdatkinson/NeuralAmpModelerCore) and Eigen archives. The downloads are cached under `.build/deps`. Subsequent builds and tests can run offline.

```sh
git clone https://github.com/Jacobious52/AutoDrum.git
cd AutoDrum
make -j4
make check
make run
```

`make check` tests the amp, routing, detector, groove and recording taps without opening audio devices. The [development guide](GUIDE.md#development) covers universal packaging, MP4 timing tests and optional guitar fixtures. See [test results and limitations](TESTING.md). Very short lead notes can resemble mutes, and a return to chugging can take one stroke to recognize.

## Credits

- The [Boosted EVH 5153 capture by @pippress](Resources/Amp-Credits.txt) runs on [NAM Core](https://github.com/sdatkinson/NeuralAmpModelerCore/blob/98e6836298529c130241c3a54fc990a2c841f3ec/LICENSE). The cabinet uses three [Jester Dyne speaker impulse responses](Resources/Cabinet-Credits.txt). Dependency notices ship inside the app.
- Forge uses hits from [Big Rusty Drums by Karoryfer Samples](https://github.com/sfzinstruments/karoryfer.big-rusty-drums). See the [kit credits and CC0 dedication](Resources/Kit-Credits.txt).
- The [test manifest](Tools/di_sources.txt) lists the guitar sources, including [unfa’s CC0 drop-D guitar jam](https://freesound.org/people/unfa/sounds/182803/) in the demo.
